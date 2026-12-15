// Fixed SSH control command for opt-in server-side submissions.
// Protocol: four-byte network-order length followed by one JSON request,
// one AuthCache credential frame, then JSON progress/prompt/result frames.

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <csignal>
#include <string>
#include <sys/stat.h>
#include <poll.h>
#include <vector>
#ifndef _WIN32
#include <fcntl.h>
#include <pwd.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "comm/Launch.H"
#include "comm/LaunchBatch.H"
#include "comm/RCommand.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/TaskJob.H"
#include "tdat/AuthCache.H"
#include "tdat/DefaultDavAuth.H"
#include "tdat/MachineProfile.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "util/Ecce.H"
#include "util/EcceMap.H"
#include "util/EcceURL.H"
#include "util/MiniJson.H"

using std::string;

#ifndef _WIN32
void jobstore_supervisor(RCommand* initialConnection, const string& jobId,
    const string& configFileName, const string& logFileName, int startupFd,
    bool restartFirst);
#endif

namespace {

const uint32_t MAX_FRAME = 2 * 1024 * 1024;
uint32_t promptSequence = 0;

bool readExact(std::istream& in, char *data, size_t size)
{
  in.read(data, (std::streamsize)size);
  return in.good() && (size_t)in.gcount() == size;
}

bool readFrame(string& value)
{
  unsigned char h[4];
  if (!readExact(std::cin, (char*)h, sizeof h)) return false;
  const uint32_t size = ((uint32_t)h[0] << 24) | ((uint32_t)h[1] << 16) |
                        ((uint32_t)h[2] << 8) | (uint32_t)h[3];
  if (size > MAX_FRAME) return false;
  value.resize(size);
  return size == 0 || readExact(std::cin, &value[0], size);
}

bool writeFrame(const string& value)
{
  if (value.size() > MAX_FRAME) return false;
  const uint32_t size = (uint32_t)value.size();
  const char h[4] = {(char)(size >> 24), (char)(size >> 16),
                     (char)(size >> 8), (char)size};
  std::cout.write(h, sizeof h);
  if (size) std::cout.write(value.data(), size);
  std::cout.flush();
  return std::cout.good();
}

string jsonString(const string& value)
{
  string out = "\"";
  for (size_t i = 0; i < value.size(); ++i) {
    const unsigned char c = (unsigned char)value[i];
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char hex[7];
          std::snprintf(hex, sizeof hex, "\\u%04x", c);
          out += hex;
        } else out += (char)c;
    }
  }
  out += '"';
  return out;
}

bool event(const string& json)
{
  return writeFrame(json);
}

bool answerFrame(uint32_t sequence, MiniJson& answer)
{
  string frame, error;
  if (!readFrame(frame) || !MiniJson::parse(frame, answer, error) ||
      answer.type() != MiniJson::Object ||
      answer.get("type").str() != "answer" ||
      answer.get("sequence").str() != std::to_string(sequence))
    return false;
  return true;
}

bool promptClient(const string& kind, const string& prompt, bool echo,
                  string& answer)
{
  const uint32_t seq = ++promptSequence;
  string json = "{\"type\":\"prompt\",\"kind\":" + jsonString(kind) +
    ",\"sequence\":" + std::to_string(seq) +
    ",\"echo\":" + string(echo ? "true" : "false") +
    ",\"prompt\":" + jsonString(prompt) + "}";
  if (!event(json)) return false;

  MiniJson reply;
  if (!answerFrame(seq, reply) || reply.get("accepted").type() != MiniJson::Bool ||
      !reply.get("accepted").boolean())
    return false;
  if (!reply.get("answer").isString()) return false;
  answer = reply.get("answer").str();
  return true;
}

bool authPrompt(const string& prompt, const string& host, const string& user,
                bool echo, string& answer)
{
  string context = prompt + " [" + user + "@" + host + "]";
  return promptClient("authentication", context, echo, answer);
}

bool launchPrompt(const string& prompt, bool echo, string& answer)
{
  return promptClient("input", prompt, echo, answer);
}

bool askToContinue(const string& prompt)
{
  string answer;
  if (!promptClient("confirm", prompt, true, answer)) return false;
  return answer == "yes" || answer == "y" || answer == "true";
}

bool validRequestId(const string& id)
{
  if (id.size() != 36) return false;
  for (size_t i = 0; i < id.size(); ++i) {
    const char c = id[i];
    if (i == 8 || i == 13 || i == 18 || i == 23) {
      if (c != '-') return false;
    } else if (!((c >= '0' && c <= '9') ||
                 (c >= 'a' && c <= 'f') ||
                 (c >= 'A' && c <= 'F'))) return false;
  }
  return true;
}

#ifndef _WIN32
bool privateDirectory(const string& path, bool privateMode)
{
  if (mkdir(path.c_str(), 0700) != 0 && errno != EEXIST) return false;
  struct stat st;
  if (lstat(path.c_str(), &st) != 0 || !S_ISDIR(st.st_mode) ||
      st.st_uid != geteuid()) return false;
  if (privateMode && (st.st_mode & 077) != 0) {
    if (chmod(path.c_str(), 0700) != 0 || lstat(path.c_str(), &st) != 0)
      return false;
  }
  return !privateMode || (st.st_mode & 077) == 0;
}

bool createPrivateRequestDirectory(const string& path)
{
  if (mkdir(path.c_str(), 0700) != 0) return false;
  struct stat st;
  return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode) &&
         st.st_uid == geteuid() && (st.st_mode & 077) == 0;
}

string stateRecord(const string& requestId, const string& calcUrl,
                   const string& phase, const string& schedulerId="",
                   long workerPid=0, const string& configFile="",
                   const string& stage="", const string& failure="")
{
  string record = "{\"version\":1,\"owner_uid\":" +
    std::to_string((unsigned long)geteuid()) +
    ",\"request_id\":" + jsonString(requestId) +
    ",\"calculation_url\":" + jsonString(calcUrl) +
    ",\"phase\":" + jsonString(phase) +
    ",\"scheduler_id\":" + jsonString(schedulerId) +
    ",\"worker_pid\":" + std::to_string(workerPid);
  if (!configFile.empty())
    record += ",\"config_file\":" + jsonString(configFile);
  if (!stage.empty())
    record += ",\"stage\":" + jsonString(stage);
  if (!failure.empty())
    record += ",\"failure\":" + jsonString(failure.substr(0, 4096));
  record += "}\n";
  return record;
}

bool writeAll(int fd, const string& text)
{
  size_t done = 0;
  while (done < text.size()) {
    ssize_t n = write(fd, text.data() + done, text.size() - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    done += (size_t)n;
  }
  return true;
}

string spoolDirectory()
{
  struct passwd *pw = getpwuid(geteuid());
  if (!pw || !pw->pw_dir || !*pw->pw_dir) return "";
  const string eccedir = string(pw->pw_dir) + "/.ECCE";
  if (!privateDirectory(eccedir, false)) return "";
  const string spool = eccedir + "/remote-jobs";
  if (!privateDirectory(spool, true)) return "";
  return spool;
}

bool atomicState(const string& path, const string& body, bool create)
{
  string pattern = path + ".tmpXXXXXX";
  vector<char> temp(pattern.begin(), pattern.end());
  temp.push_back('\0');
  int fd = mkstemp(&temp[0]);
  if (fd < 0) return false;
  bool ok = fchmod(fd, 0600) == 0 && writeAll(fd, body) && fsync(fd) == 0;
  if (close(fd) != 0) ok = false;
  if (ok) {
    if (create) ok = link(&temp[0], path.c_str()) == 0;
    else ok = rename(&temp[0], path.c_str()) == 0;
  }
  unlink(&temp[0]);
  if (!ok) return false;
  const string::size_type slash = path.rfind('/');
  const string dir = slash == string::npos ? "." : path.substr(0, slash);
  int dfd = open(dir.c_str(), O_RDONLY | O_DIRECTORY);
  if (dfd >= 0) { fsync(dfd); close(dfd); }
  return true;
}

class SubmissionLock {
public:
  SubmissionLock() : m_fd(-1) {}
  ~SubmissionLock() { if (m_fd >= 0) close(m_fd); }

  bool acquire(const string& path)
  {
    m_fd = open(path.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
    if (m_fd < 0) return false;
    struct stat st;
    if (fstat(m_fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != geteuid() || fchmod(m_fd, 0600) != 0)
      return false;

    struct flock lock;
    std::memset(&lock, 0, sizeof lock);
    lock.l_type = F_WRLCK;
    lock.l_whence = SEEK_SET;
    while (fcntl(m_fd, F_SETLK, &lock) != 0) {
      if (errno != EWOULDBLOCK && errno != EAGAIN && errno != EINTR)
        return false;
      struct pollfd input = {STDIN_FILENO, POLLIN | POLLHUP, 0};
      const int ready = poll(&input, 1, 250);
      if (ready > 0 && (input.revents & (POLLHUP | POLLERR | POLLNVAL)))
        return false;
      if (ready > 0 && (input.revents & POLLIN)) return false;
      if (ready < 0 && errno != EINTR) return false;
    }
    return true;
  }

private:
  int m_fd;
};

bool existingCalculationRequest(const string& directory,
                                const string& calcUrl,
                                string& phase, string& schedulerId,
                                long& workerPid, string& requestId,
                                string& configFile)
{
  DIR *dir = opendir(directory.c_str());
  if (!dir) return false;
  bool found = false;
  bool activeRequest = false;
  for (dirent *entry = readdir(dir); entry; entry = readdir(dir)) {
    const string name(entry->d_name);
    if (name.size() < 6 || name.compare(name.size() - 5, 5, ".json") != 0)
      continue;
    const string path = directory + "/" + name;
    int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW);
    if (fd < 0) continue;
    struct stat st;
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_uid != geteuid() || st.st_size < 0 || st.st_size > 65536) {
      close(fd);
      continue;
    }
    string text((size_t)st.st_size, '\0');
    size_t got = 0;
    while (got < text.size()) {
      ssize_t n = read(fd, &text[got], text.size() - got);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) break;
      got += (size_t)n;
    }
    close(fd);
    if (got != text.size()) continue;
    MiniJson record;
    string error;
    if (!MiniJson::parse(text, record, error) ||
        record.get("version").str() != "1" ||
        record.get("owner_uid").str() !=
          std::to_string((unsigned long)geteuid()) ||
        record.get("calculation_url").str() != calcUrl)
      continue;
    const string candidatePhase = record.get("phase").str();
    const string candidateId = record.get("scheduler_id").str();
    const bool candidateActive = candidatePhase == "accepted" ||
      candidatePhase == "preparing" || candidatePhase == "submitting" ||
      candidatePhase == "uncertain" || candidatePhase == "starting" ||
      candidatePhase == "waiting-for-client";
    if (candidateActive || (!activeRequest &&
        (!found || candidatePhase == "monitoring" ||
         candidatePhase == "scheduler-id-recorded"))) {
      phase = candidatePhase;
      schedulerId = candidateId;
      requestId = record.get("request_id").str();
      configFile = record.get("config_file").str();
      workerPid = 0;
      const MiniJson pid = record.get("worker_pid");
      if (pid.type() == MiniJson::Number)
        workerPid = strtol(pid.str().c_str(), 0, 10);
      found = candidatePhase != "failed";
      if (candidateActive) activeRequest = true;
    }
  }
  closedir(dir);
  return found;
}
#endif

void result(const string& state, const string& id, const string& detail="",
            int stateCode=-1, const string& warning="")
{
  string json = "{\"type\":\"result\",\"state\":" + jsonString(state) +
        ",\"request_id\":" + jsonString(id) +
        ",\"detail\":" + jsonString(detail);
  if (stateCode >= 0) json += ",\"state_code\":" + std::to_string(stateCode);
  if (!warning.empty()) json += ",\"warning\":" + jsonString(warning);
  json += "}";
  event(json);
}

#ifndef _WIN32
int resumeMonitor(TaskJob* task, const string& spool, const string& calcUrl,
                  const string& controlRequestId, const string& phase,
                  const string& schedulerId, long workerPid,
                  const string& savedRequestId, const string& savedConfig,
                  const ResourceDescriptor::RUNSTATE state)
{
  if (savedRequestId.empty() || schedulerId.empty() ||
      task->jobdata().jobid != schedulerId ||
      state < ResourceDescriptor::STATE_SUBMITTED) {
    result("not-found", controlRequestId,
           "no recoverable server-owned monitor exists for this calculation");
    return 1;
  }

  // A lost submit confirmation can be recovered after a very short job has
  // already completed. Return its durable scheduler ID without restarting
  // a monitor for a terminal calculation.
  if (state >= ResourceDescriptor::STATE_COMPLETED) {
    result("scheduler-id-recorded", controlRequestId, schedulerId,
           (int)state);
    return 0;
  }

  if ((phase == "monitoring" || phase == "starting") && workerPid > 0 &&
      (kill((pid_t)workerPid, 0) == 0 || errno == EPERM)) {
    result("scheduler-id-recorded", controlRequestId, schedulerId,
           (int)state);
    return 0;
  }

  if (phase != "monitoring" && phase != "starting" &&
      phase != "scheduler-id-recorded" && phase != "waiting-for-client") {
    result("not-found", controlRequestId,
           "the saved request is not in a recoverable monitor phase");
    return 1;
  }

  const string workerDirectory = spool + "/" + savedRequestId;
  const string configFile = workerDirectory + "/eccejobstore.conf";
  struct stat st;
  if (!validRequestId(savedRequestId) || savedConfig != configFile ||
      lstat(configFile.c_str(), &st) != 0 || !S_ISREG(st.st_mode) ||
      st.st_uid != geteuid()) {
    result("not-found", controlRequestId,
           "the saved monitor configuration is unavailable");
    return 1;
  }

  if (!event("{\"type\":\"progress\",\"text\":" +
             jsonString("Reconnecting the server monitor") + "}"))
    return 1;

  int readyPipe[2] = {-1, -1};
  int gatePipe[2] = {-1, -1};
  if (pipe(readyPipe) != 0 || pipe(gatePipe) != 0) {
    if (readyPipe[0] >= 0) close(readyPipe[0]);
    if (readyPipe[1] >= 0) close(readyPipe[1]);
    if (gatePipe[0] >= 0) close(gatePipe[0]);
    if (gatePipe[1] >= 0) close(gatePipe[1]);
    result("failed", controlRequestId,
           "unable to create the monitor recovery channel");
    return 1;
  }

  const string workerLog = workerDirectory + "/eccejobmaster.log";
  const pid_t supervisor = fork();
  if (supervisor < 0) {
    close(readyPipe[0]); close(readyPipe[1]);
    close(gatePipe[0]); close(gatePipe[1]);
    result("failed", controlRequestId,
           "unable to start the server monitor supervisor");
    return 1;
  }
  if (supervisor == 0) {
    close(readyPipe[0]);
    close(gatePipe[1]);
    char gate = 0;
    ssize_t count;
    do { count = read(gatePipe[0], &gate, 1); }
    while (count < 0 && errno == EINTR);
    close(gatePipe[0]);
    if (count != 1 || gate != 'G') _exit(1);
    jobstore_supervisor(0, schedulerId, configFile, workerLog,
                        readyPipe[1], true);
    _exit(0);
  }

  close(readyPipe[1]);
  close(gatePipe[0]);
  const string statePath = spool + "/" + savedRequestId + ".json";
  const string starting = stateRecord(savedRequestId, calcUrl, "starting",
      schedulerId, (long)supervisor, configFile);
  if (!atomicState(statePath, starting, false)) {
    const char cancel = 'N';
    (void)write(gatePipe[1], &cancel, 1);
    close(gatePipe[1]); close(readyPipe[0]);
    int status = 0;
    while (waitpid(supervisor, &status, 0) < 0 && errno == EINTR) {}
    result("failed", controlRequestId,
           "unable to persist monitor recovery state");
    return 1;
  }
  const char go = 'G';
  const bool started = write(gatePipe[1], &go, 1) == 1;
  close(gatePipe[1]);
  if (!started) {
    close(readyPipe[0]);
    int status = 0;
    while (waitpid(supervisor, &status, 0) < 0 && errno == EINTR) {}
    result("failed", controlRequestId,
           "unable to release the monitor supervisor");
    return 1;
  }

  char ready = 0;
  ssize_t count;
  do { count = read(readyPipe[0], &ready, 1); }
  while (count < 0 && errno == EINTR);
  close(readyPipe[0]);
  if (count != 1 || ready != 'R') {
    atomicState(statePath, stateRecord(savedRequestId, calcUrl,
        "waiting-for-client", schedulerId, 0, configFile), false);
    task->setState(ResourceDescriptor::STATE_WAITING);
    result("failed", controlRequestId,
      "compute authentication did not complete; the submitted job remains "
      "saved and can be reconnected without resubmission");
    int status = 0;
    while (waitpid(supervisor, &status, 0) < 0 && errno == EINTR) {}
    return 1;
  }

  const string monitoring = stateRecord(savedRequestId, calcUrl, "monitoring",
      schedulerId, (long)supervisor, configFile);
  const bool saved = atomicState(statePath, monitoring, false);
  result("scheduler-id-recorded", controlRequestId, schedulerId,
         (int)task->getState(), saved ? "" :
         "monitor resumed, but the updated supervisor record could not be saved");
  return 0;
}
#endif

int run()
{
#ifndef _WIN32
  // stdout is the framed client/server control protocol.  Bug-report mode
  // enables RCommand tracing, whose diagnostic text also goes to stdout;
  // an inherited setting would corrupt the frames once Launch opens the
  // compute-side remote shell.
  unsetenv("ECCE_RCOM_LOGMODE");
#endif
  Ecce::initialize();
#ifndef _WIN32
  umask(077);
  // A dropped SSH client closes the protocol output. Convert writes into a
  // normal stream failure so Launch can stop before the next operation.
  signal(SIGPIPE, SIG_IGN);
#endif
  event("{\"type\":\"hello\",\"version\":2}");
  string descriptor, profileFrame, credentials, parseError;
  MiniJson request;
  if (!readFrame(descriptor) ||
      !MiniJson::parse(descriptor, request, parseError) ||
      request.type() != MiniJson::Object) {
    result("rejected", "", "invalid request frame");
    return 2;
  }

  const string version = request.get("version").str();
  const bool version1 = version == "1" &&
      request.get("version").type() == MiniJson::Number;
  const bool version2 = version == "2" &&
      request.get("version").type() == MiniJson::Number;
  const bool resumeRequest = request.get("action").str() == "resume";
  const bool hasProfile = version2 &&
      request.get("machine_profile").type() == MiniJson::Bool &&
      request.get("machine_profile").boolean();
  if ((!version1 && !version2) || !request.get("request_id").isString() ||
      !request.get("calculation_url").isString() ||
      (version1 && ((resumeRequest && request.members().size() != 4) ||
                    (!resumeRequest && request.members().size() != 3))) ||
      (version2 && (!hasProfile || request.members().size() != 4 ||
                    resumeRequest))) {
    result("rejected", "", "invalid request frame");
    return 2;
  }

  MachineProfile machineProfile;
  if (hasProfile) {
    string profileError;
    if (!readFrame(profileFrame) ||
        !machineProfile.decode(profileFrame, profileError)) {
      result("rejected", "", "invalid machine profile");
      return 2;
    }
  }

  const string requestId = request.get("request_id").str();
  const string calcUrl = request.get("calculation_url").str();
  if (!validRequestId(requestId)) {
    result("rejected", "", "invalid request id");
    return 2;
  }

  EcceURL url(calcUrl);
  if (url.getProtocol() != "http" && url.getProtocol() != "https") {
    result("rejected", requestId, "calculation must be on an ECCE data server");
    return 2;
  }
  EDSIServerCentral servers;
  if (!servers.remoteSubmitEnabled(url)) {
    result("rejected", requestId, "remote submission is disabled for this data server");
    return 2;
  }

  const bool credentialsValid = readFrame(credentials) &&
      credentials.size() <= MAX_FRAME &&
      AuthCache::getCache().pipeInData(credentials, vector<string>(1, calcUrl));
  std::fill(credentials.begin(), credentials.end(), '\0');
  if (!credentialsValid) {
    result("rejected", requestId, "credential frame was invalid");
    return 2;
  }

#ifdef _WIN32
  result("rejected", requestId, "server-side submission requires a Unix data server");
  return 2;
#else
  const string spool = spoolDirectory();
  if (spool.empty()) {
    result("rejected", requestId, "cannot create private request storage");
    return 2;
  }
  const string statePath = spool + "/" + requestId + ".json";
  if (!event("{\"type\":\"progress\",\"text\":" +
             jsonString("Waiting to reserve a submission slot") + "}"))
    return 1;
  SubmissionLock submissionLock;
  if (!submissionLock.acquire(spool + "/submission.lock")) {
    result("failed", requestId,
           "could not reserve a submission slot or client disconnected");
    return 1;
  }
  RCommand::authPromptHook = authPrompt;
  Launch::inputPrompt = launchPrompt;
  Launch::serverOwnedMonitoring = true;
  Launch::serverWorkerPid = 0;

  // The control process imports the client's WebDAV credential above.
  // Register the same cache-backed handler used by eccejobstore so EDSI can
  // answer the data server's 401 challenge with that credential.
  DefaultDavAuth authhandler;
  EDSIFactory::addAuthEventListener(&authhandler);

  Resource *resource = EDSIFactory::getResource(url);
  TaskJob *task = dynamic_cast<TaskJob*>(resource);
  if (!task) {
    const bool recorded = atomicState(statePath,
        stateRecord(requestId, calcUrl, "failed"), true);
    delete resource;
    result(recorded ? "failed" : "conflict", requestId,
      recorded ? "calculation is missing or not accessible" :
        "request id already exists or state storage failed");
    return 2;
  }

  const Jobdata currentJob = task->jobdata();
  const ResourceDescriptor::RUNSTATE currentState = task->getState();
  string previousPhase, previousId, previousRequestId, previousConfig;
  long previousWorkerPid = 0;
  const bool havePrevious = existingCalculationRequest(spool, calcUrl,
      previousPhase, previousId, previousWorkerPid, previousRequestId,
      previousConfig);
#ifndef _WIN32
  if (resumeRequest) {
    if (havePrevious && !previousRequestId.empty()) {
      const string savedProfile = spool + "/" + previousRequestId +
                                  "/machine-profile";
      struct stat profileStat;
      if (lstat(savedProfile.c_str(), &profileStat) == 0 &&
          S_ISDIR(profileStat.st_mode) && profileStat.st_uid == geteuid()) {
        Ecce::setMachineProfileDirectory(savedProfile);
        RefMachine::finalize();
        QueueManager::finalize();
      }
    }
    const int status = havePrevious ?
      resumeMonitor(task, spool, calcUrl, requestId, previousPhase, previousId,
          previousWorkerPid, previousRequestId, previousConfig, currentState) :
      (result("not-found", requestId,
          "no server-owned monitor record exists for this calculation"), 1);
    delete resource;
    return status;
  }
#endif
  if (havePrevious && previousPhase != "failed") {
    if ((previousPhase == "scheduler-id-recorded" ||
         previousPhase == "monitoring") &&
        !previousId.empty() && currentJob.jobid == previousId &&
        currentState >= ResourceDescriptor::STATE_SUBMITTED) {
      string warning;
      if (previousWorkerPid <= 0 ||
          (kill((pid_t)previousWorkerPid, 0) != 0 && errno != EPERM))
        warning = "the job is already submitted, but its monitor supervisor "
                  "is not running; reconnect the calculation without resubmitting";
      result("scheduler-id-recorded", requestId, previousId,
             (int)currentState, warning);
      delete resource;
      return 0;
    }
    if (previousPhase == "preparing" || previousPhase == "submitting" ||
        previousPhase == "uncertain" || previousPhase == "accepted" ||
        previousPhase == "starting" ||
        previousPhase == "waiting-for-client") {
      result("uncertain", requestId,
        "an earlier request for this calculation may have submitted; "
        "check the scheduler before retrying");
      delete resource;
      return 1;
    }
  }

  if (!currentJob.jobid.empty() &&
      currentState >= ResourceDescriptor::STATE_SUBMITTED) {
    const string saved = stateRecord(requestId, calcUrl,
        "scheduler-id-recorded", currentJob.jobid);
    if (!atomicState(statePath, saved, true)) {
      result("conflict", requestId,
             "request id already exists or state storage failed");
      delete resource;
      return 2;
    }
    result("scheduler-id-recorded", requestId, currentJob.jobid,
           (int)currentState,
           "calculation already had a scheduler ID; this request did not "
           "start a new monitor");
    delete resource;
    return 0;
  }

  const string initial = stateRecord(requestId, calcUrl, "accepted");
  if (!atomicState(statePath, initial, true)) {
    result("conflict", requestId, "request id already exists or state storage failed");
    delete resource;
    return 2;
  }
  const string workerDirectory = spool + "/" + requestId;
  if (!createPrivateRequestDirectory(workerDirectory)) {
    atomicState(statePath, stateRecord(requestId, calcUrl, "failed"), false);
    result("failed", requestId, "cannot create private worker state");
    delete resource;
    return 2;
  }
  if (hasProfile) {
    if (machineProfile.machineName != task->launchdata().machine) {
      atomicState(statePath, stateRecord(requestId, calcUrl, "failed"), false);
      result("rejected", requestId,
             "machine profile does not match the calculation's selected machine");
      delete resource;
      return 2;
    }
    string profileError;
    const string profileDirectory = workerDirectory + "/machine-profile";
    if (!machineProfile.writeTo(profileDirectory, profileError)) {
      atomicState(statePath, stateRecord(requestId, calcUrl, "failed"), false);
      result("failed", requestId,
             profileError.empty() ? "cannot save the selected machine profile" :
                                    profileError);
      delete resource;
      return 2;
    }
    Ecce::setMachineProfileDirectory(profileDirectory);
    RefMachine::finalize();
    QueueManager::finalize();
  }
  Launch::serverWorkerDirectory = workerDirectory;

  EcceMap options;
  LaunchBatch::buildArgs(task, options);
  string phase = "preparing";
  string stage = "constructing launch plan";
  string why;
  bool ok = false;
  {
    Launch launch(task, options, true);
    while (!launch.done()) {
      const string description = launch.description();
      stage = description;
      if (!event("{\"type\":\"progress\",\"text\":" +
                 jsonString(description) + "}")) {
        why = "client control session ended before submission completed";
        break;
      }
      if (description.find("Running submit script") == 0) {
        phase = "submitting";
        if (!atomicState(statePath,
              stateRecord(requestId, calcUrl, "submitting", "", 0, "",
                          stage), false)) {
          phase = "failed";
          why = "unable to persist submission state; job was not submitted";
          break;
        }
      } else if (phase == "preparing") {
        if (!atomicState(statePath,
              stateRecord(requestId, calcUrl, "preparing", "", 0, "",
                          stage), false)) {
          phase = "failed";
          why = "unable to persist request state; job was not submitted";
          break;
        }
      }
      if (!launch.nextOperation()) {
        why = launch.message();
        break;
      }
      if (!launch.launchWarning().empty()) {
        const string warning = launch.launchWarning();
        launch.clearLaunchWarning();
        if (!askToContinue(warning)) { why = "launch cancelled"; break; }
      }
    }
    ok = launch.done();
    if (!ok && why.empty()) why = launch.message();
  }

  const string schedulerId = task->jobdata().jobid;
  if (!schedulerId.empty() && (ok || schedulerId != currentJob.jobid)) {
    phase = Launch::serverWorkerPid > 0 ? "monitoring" :
                                         "scheduler-id-recorded";
    const string saved = stateRecord(requestId, calcUrl, phase, schedulerId,
        Launch::serverWorkerPid, workerDirectory + "/eccejobstore.conf");
    if (!atomicState(statePath, saved, false)) {
      phase = "uncertain";
      why = "scheduler id could not be recorded durably";
    } else {
      result("scheduler-id-recorded", requestId, schedulerId,
             (int)task->getState(),
             ok ? "" : why);
    }
  } else if (ok) {
    phase = "uncertain";
    why = "submission finished without a recorded scheduler id";
  }
  if (phase != "scheduler-id-recorded" && phase != "monitoring") {
    if (phase == "submitting") phase = "uncertain";
    else if (phase == "preparing") phase = "failed";
    atomicState(statePath, stateRecord(requestId, calcUrl, phase, "", 0, "",
                                       stage, why), false);
    result(phase, requestId, why);
  }
  delete resource;
  return phase == "scheduler-id-recorded" || phase == "monitoring" ? 0 : 1;
#endif
}

}  // namespace

int main()
{
  return run();
}
