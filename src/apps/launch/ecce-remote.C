/*
 * ecce-remote put [--force] [--to FOLDER] <calculation> <file> ...
 * ecce-remote run [--force] [--timeout SECONDS] <calculation> -- <command> [arg ...]
 *
 * Puts local files into a calculation's run directory on its compute
 * machine, or runs a command there (in the run directory, by `sh -c`; the
 * arguments are joined with spaces, so quote them for the remote shell).
 * Uses the login Reconnect uses, so a password is asked for in the Organizer.
 * Everything stays inside the run directory; a file is never replaced and a
 * running job is never touched without --force. Each request is written to
 * the calculation's run log.
 *
 * run prints the command's output on stdout, its error output on stderr and
 * exits with its exit code (124: the time limit, default 60 s, stopped it).
 * Output beyond 256 KiB is cut; a note on stderr says so. Exit codes of
 * ecce-remote itself, when no command ran: 2 no running ECCE session,
 * 3 Organizer busy with a batch, 4 no answer in time, 5 the Organizer ended,
 * 64 usage, 65 refused (the reason is on stderr). put: 0 all put, 65 refused.
 */
#include <sys/stat.h>
#include <unistd.h>

#include <chrono>
#include <climits>
#include <thread>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "tdat/AuthCache.H"
#include "util/Ecce.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"
#include "util/JMSSubscriber.H"
#include "util/LocalData.H"
#include "util/MqttLink.H"
#include "util/SessionLease.H"

using std::string;
using std::vector;

namespace {

const char *const kNoAnswer =
    "no answer from the Organizer; it may have been carried out — check before repeating";
const char *const kOrganizerEnded =
    "the Organizer ended before answering; the request may have been carried out — check before repeating";
const int kAckSeconds = 8;          // an Organizer answers at once
const int kBatchSeconds = 5 * 60;   // each cancel is a login round trip

string gReplyId;
bool gAck = false, gDone = false, gBusy = false;
vector<string> gLines;

void replyCB(JMSMessage& msg)
{
  if (msg.getProperty("reply_id") != gReplyId) return;
  string kind = msg.getProperty("kind");
  if (kind == "ack") { gAck = true; return; }
  int n = msg.getIntProperty("n");
  for (int i = 0; i < n; i++) gLines.push_back(msg.getProperty("line" + std::to_string(i)));
  gAck = true;
  if (kind == "busy") gBusy = true;
  gDone = true;
}

int notRunning()
{
  std::cerr << "ECCE is not running: start ECCE first" << std::endl;
  return 2;
}

// The session this account runs: the id in the environment, else the newest
// one (what ecce-<app> wrappers join). "" if none has a broker file.
string sessionKey()
{
  string key = Ecce::sessionKey();
  if (key.empty()) {
    std::ifstream pointer(Ecce::sessionPointerFile());
    string id;
    if (pointer && std::getline(pointer, id) && Ecce::validSessionId(id)) {
      key = Ecce::sessionKeyFor(id);
      setenv("ECCE_SESSION_ID", id.c_str(), 1);
    }
  }
  struct stat st;
  if (key.empty() ||
      stat((string(Ecce::realUserPrefPath()) + "broker_" + key).c_str(), &st) != 0)
    return "";
  return key;
}

// A path inside the data folder is the calculation's URL there.
bool toUrl(const string& arg, string& url, string& why)
{
  return LocalData::toUrl(arg, url, why);
}


int b64val(char c)
{
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

string b64decode(const string& in)
{
  string out;
  unsigned v = 0;
  int bits = 0;
  for (size_t i = 0; i < in.size(); i++) {
    int d = b64val(in[i]);
    if (d < 0) continue;
    v = (v << 6) | d;
    bits += 6;
    if (bits >= 8) { bits -= 8; out += (char)((v >> bits) & 0xff); }
  }
  return out;
}

string absolute(const string& p)
{
  if (!p.empty() && p[0] == '/') return p;
  char cwd[PATH_MAX];
  if (!getcwd(cwd, sizeof cwd)) return p;
  return string(cwd) + "/" + p;
}

}  // namespace

int main(int argc, char **argv)
{
  Ecce::commandEnvironment();

  const char *usage =
      "usage: ecce-remote put [--force] [--to FOLDER] <calculation> <file> ...\n"
      "       ecce-remote run [--force] [--timeout SECONDS] <calculation> -- <command> [arg ...]";
  if (argc < 2 || (string(argv[1]) != "put" && string(argv[1]) != "run")) {
    std::cerr << usage << std::endl;
    return 64;
  }
  const string mode = argv[1];
  bool force = false;
  int seconds = 60;
  string to, calc, command;
  vector<string> files;
  for (int i = 2; i < argc; i++) {
    string a = argv[i];
    if (a == "--force") force = true;
    else if (a == "--to" && mode == "put" && i + 1 < argc) to = argv[++i];
    else if (a == "--timeout" && mode == "run" && i + 1 < argc) {
      seconds = atoi(argv[++i]);
      if (seconds <= 0) { std::cerr << usage << std::endl; return 64; }
    } else if (a == "--" && mode == "run" && !calc.empty()) {
      for (int k = i + 1; k < argc; k++) command += (k > i + 1 ? " " : "") + string(argv[k]);
      break;
    } else if (calc.empty()) calc = a;
    else if (mode == "put") files.push_back(absolute(a));
    else { std::cerr << usage << std::endl; return 64; }
  }
  if (calc.empty() || (mode == "put" && files.empty()) ||
      (mode == "run" && command.empty())) {
    std::cerr << usage << std::endl;
    return 64;
  }

  const string sessKey = sessionKey();
  if (sessKey.empty()) return notRunning();
  string url, why;
  if (!toUrl(calc, url, why)) {
    std::cerr << "ecce-remote: " << calc << ": " << why << std::endl;
    return 65;
  }

  MqttLink::setCredentialProvider(AuthCache::brokerCredential);
  JMSSubscriber sub("EcceRemote");
  if (!sub.messagingEnabled() || !sub.subscribe("ecce_remote_reply", replyCB) ||
      !sub.startSubscriber())
    return notRunning();

  using clock = std::chrono::steady_clock;
  auto end = clock::now() + std::chrono::seconds(kAckSeconds);
  while (!MqttLink::instance().connected() && clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  if (!MqttLink::instance().connected()) return notRunning();

  gReplyId = std::to_string(getpid()) + "-" + std::to_string(time(0));
  SessionLease::ProgramWatch organizer(sessKey, "organizer");
  organizer.arm();
  JMSPublisher pub("EcceRemote");
  JMSMessage *msg = pub.newMessage();
  msg->addProperty("reply_id", gReplyId);
  msg->addProperty("url", url);
  msg->addProperty("mode", mode);
  msg->addProperty("force", force ? "1" : "0");
  msg->addProperty("to", to);
  msg->addProperty("command", command);
  msg->addIntProperty("seconds", seconds);
  msg->addIntProperty("n", (int)files.size());
  for (size_t i = 0; i < files.size(); i++)
    msg->addProperty("file" + std::to_string(i), files[i]);
  bool sent = pub.publish("ecce_remote_request", *msg);
  delete msg;
  if (!sent) return notRunning();

  // A login may ask for a password; the command's own limit comes on top.
  const int limit = kBatchSeconds + (mode == "run" ? seconds : 0) + 60 * (int)files.size();
  end = clock::now() + std::chrono::seconds(kAckSeconds);
  bool organizerEnded = false, timedOut = false, limitSet = false;
  while (!gDone) {
    if (clock::now() >= end) { timedOut = true; break; }
    sub.processMessage();
    if (gDone) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    if (gAck && !gDone && organizer.gone()) { organizerEnded = true; break; }
    if (gAck && !gDone && !limitSet) {
      limitSet = true;
      end = clock::now() + std::chrono::seconds(limit);
    }
  }
  if (organizerEnded) {
    std::cerr << "ecce-remote: " << kOrganizerEnded << std::endl;
    return 5;
  }
  if (timedOut) {
    if (!gAck) return notRunning();
    std::cerr << "ecce-remote: " << kNoAnswer << std::endl;
    return 4;
  }
  if (gBusy) {
    std::cerr << "ecce-remote: ECCE is submitting a Launch Selected batch; "
                 "try again when it has finished" << std::endl;
    return 3;
  }

  int result = 0, exitCode = 0;
  string out, err;
  bool ran = false;
  for (size_t i = 0; i < gLines.size(); i++) {
    size_t a = gLines[i].find('\t');
    size_t b = a == string::npos ? a : gLines[i].find('\t', a + 1);
    if (b == string::npos) { std::cerr << gLines[i] << std::endl; result = 65; continue; }
    string name = gLines[i].substr(0, a), ok = gLines[i].substr(a + 1, b - a - 1),
           text = gLines[i].substr(b + 1);
    if (ok == "out") out = b64decode(text);
    else if (ok == "err") err = b64decode(text);
    else if (ok == "timeout") continue;
    else if (mode == "run" && ok == "ok") { ran = true; exitCode = atoi(text.c_str()); }
    else if (ok == "ok") std::cout << name << ": put (" << text << " bytes)" << std::endl;
    else { std::cerr << "ecce-remote: " << name << ": not done: " << text << std::endl; result = 65; }
  }
  if (mode == "run" && ran) {
    std::cout.write(out.data(), out.size());
    std::cout.flush();
    std::cerr.write(err.data(), err.size());
    std::cerr.flush();
    return exitCode;
  }
  return result;
}
