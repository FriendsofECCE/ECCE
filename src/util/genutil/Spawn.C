#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

#include "util/Ecce.H"
#include "util/Spawn.H"

using std::string;
using std::vector;


string Spawn::tool(const string& name)
{
  string p = Ecce::ecceBinCommand(name);
  if (p.size() > 1 && p[0] == '"' && p[p.size() - 1] == '"')
    p = p.substr(1, p.size() - 2);
  return p;
}


string Spawn::shellWord(const string& text)
{
#ifdef _WIN32
  return Ecce::winArg(text);
#else
  string w;
  for (char c : text) w += c == '\'' ? string("'\\''") : string(1, c);
  return "'" + w + "'";
#endif
}


vector<string> Spawn::script(const string& path)
{
  vector<string> argv;
#ifdef _WIN32
  // scriptCommand gives [interpreter] "path", each perhaps quoted.
  const string line = Ecce::scriptCommand(path);
  size_t i = 0;
  while (i < line.size()) {
    if (line[i] == ' ') { i++; continue; }
    const char stop = line[i] == '"' ? '"' : ' ';
    if (stop == '"') i++;
    size_t e = line.find(stop, i);
    if (e == string::npos) e = line.size();
    argv.push_back(line.substr(i, e - i));
    i = e + 1;
  }
#else
  argv.push_back(path);
#endif
  return argv;
}


#ifdef _WIN32

namespace {

string lastError(const string& program)
{
  char buf[512] = "";
  FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, 0,
                 GetLastError(), 0, buf, sizeof buf, 0);
  string s = buf;
  while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
  return program + ": " + s;
}

string environmentBlock(const vector<std::pair<string, string> >& add)
{
  struct NoCase {
    bool operator()(const string& a, const string& b) const
    { return _stricmp(a.c_str(), b.c_str()) < 0; }
  };
  std::map<string, string, NoCase> all;
  if (char *e = GetEnvironmentStringsA()) {
    for (const char *p = e; *p; p += strlen(p) + 1) {
      const string s = p;
      const size_t eq = s.find('=', 1);       // "=C:=C:\dir" is a name, too
      if (eq != string::npos) all[s.substr(0, eq)] = s.substr(eq + 1);
    }
    FreeEnvironmentStringsA(e);
  }
  for (size_t i = 0; i < add.size(); i++) all[add[i].first] = add[i].second;
  string block;
  for (auto& v : all) block += v.first + "=" + v.second + '\0';
  return block + '\0';
}

HANDLE inheritable(DWORD which)
{
  HANDLE own = GetStdHandle(which), copy = INVALID_HANDLE_VALUE;
  if (own == NULL || own == INVALID_HANDLE_VALUE ||
      !DuplicateHandle(GetCurrentProcess(), own, GetCurrentProcess(), &copy, 0,
                       TRUE, DUPLICATE_SAME_ACCESS))
    return INVALID_HANDLE_VALUE;
  return copy;
}

HANDLE openFile(const string& name, bool write)
{
  SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
  return CreateFileA(name.c_str(), write ? GENERIC_WRITE : GENERIC_READ,
                     FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                     write ? CREATE_ALWAYS : OPEN_EXISTING, 0, NULL);
}

// A pipe of which only the child's end can be inherited.
bool makePipe(HANDLE& mine, HANDLE& theirs, bool childReads)
{
  SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
  HANDLE rd, wr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) return false;
  mine = childReads ? wr : rd;
  theirs = childReads ? rd : wr;
  SetHandleInformation(mine, HANDLE_FLAG_INHERIT, 0);
  return true;
}

void readAll(HANDLE h, string *to)
{
  char buf[4096];
  DWORD got = 0;
  while (ReadFile(h, buf, sizeof buf, &got, NULL) && got > 0)
    to->append(buf, got);
  CloseHandle(h);
}

void writeAll(HANDLE h, const string *text)
{
  size_t done = 0;
  while (done < text->size()) {
    DWORD n = 0;
    if (!WriteFile(h, text->data() + done, (DWORD)(text->size() - done), &n, NULL) ||
        n == 0)
      break;
    done += n;
  }
  CloseHandle(h);
}

Spawn::Result launch(const vector<string>& argv, const Spawn::Options& o, bool wait)
{
  Spawn::Result r;
  if (argv.empty() || argv[0].empty()) { r.problem = "no program given"; return r; }
  string line;
  for (size_t i = 0; i < argv.size(); i++)
    line += (i ? " " : "") + Ecce::winArg(argv[i]);

  const HANDLE none = INVALID_HANDLE_VALUE;
  HANDLE in = none, out = none, err = none, toChild = none, fromOut = none, fromErr = none;
  if (!o.inputFile.empty()) in = openFile(o.inputFile, false);
  else if (wait && !o.input.empty()) makePipe(toChild, in, true);
  else if (wait && !o.noInput) in = inheritable(STD_INPUT_HANDLE);
  bool bad = !o.inputFile.empty() && in == none;
  if (in == none && !bad) in = openFile("NUL", false);

  if (!o.outputFile.empty()) { out = openFile(o.outputFile, true); bad = bad || out == none; }
  else if (o.out == Spawn::CAPTURE && wait) makePipe(fromOut, out, false);
  else if (o.out != Spawn::DISCARD) out = inheritable(STD_OUTPUT_HANDLE);
  if (out == none && !bad) out = openFile("NUL", true);

  if (o.err == Spawn::WITH_OUTPUT)
    DuplicateHandle(GetCurrentProcess(), out, GetCurrentProcess(), &err, 0, TRUE,
                    DUPLICATE_SAME_ACCESS);
  else if (o.err == Spawn::CAPTURE && wait) makePipe(fromErr, err, false);
  else if (o.err != Spawn::DISCARD) err = inheritable(STD_ERROR_HANDLE);
  if (err == none) err = openFile("NUL", true);

  PROCESS_INFORMATION pi;
  HANDLE job = NULL;
  if (bad) {
    r.problem = lastError(o.inputFile.empty() ? o.outputFile : o.inputFile);
  } else {
    // Only these three are inherited, not a pipe another thread just made.
    HANDLE list[3] = { in, out, err };
    SIZE_T sz = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &sz);
    vector<char> attr(sz);
    LPPROC_THREAD_ATTRIBUTE_LIST al = (LPPROC_THREAD_ATTRIBUTE_LIST)&attr[0];
    bool ok = InitializeProcThreadAttributeList(al, 1, 0, &sz);
    if (ok) {
      STARTUPINFOEXA si;
      memset(&si, 0, sizeof si);
      si.StartupInfo.cb = sizeof si;
      si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
      si.StartupInfo.hStdInput = in;
      si.StartupInfo.hStdOutput = out;
      si.StartupInfo.hStdError = err;
      si.lpAttributeList = al;
      string env;
      if (!o.env.empty()) env = environmentBlock(o.env);
      const bool limited = wait && o.timeout > 0;
      ok = UpdateProcThreadAttribute(al, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                     list, sizeof list, NULL, NULL) &&
           CreateProcessA(NULL, &line[0], 0, 0, TRUE,
                          CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT |
                          (limited ? CREATE_SUSPENDED : 0),
                          env.empty() ? NULL : &env[0],
                          o.dir.empty() ? NULL : o.dir.c_str(),
                          &si.StartupInfo, &pi);
      if (!ok) r.problem = lastError(argv[0]);
      DeleteProcThreadAttributeList(al);
      if (ok && limited) {
        // A time-out ends what the program itself started as well.
        job = CreateJobObjectA(NULL, NULL);
        if (job) AssignProcessToJobObject(job, pi.hProcess);
        ResumeThread(pi.hThread);
      }
    }
    r.started = ok;
  }
  if (in != none) CloseHandle(in);
  if (out != none) CloseHandle(out);
  if (err != none) CloseHandle(err);
  if (!r.started) {
    if (toChild != none) CloseHandle(toChild);
    if (fromOut != none) CloseHandle(fromOut);
    if (fromErr != none) CloseHandle(fromErr);
    return r;
  }
  CloseHandle(pi.hThread);
  if (!wait) { CloseHandle(pi.hProcess); r.status = 0; return r; }

  vector<std::thread> work;
  if (toChild != none) work.push_back(std::thread(writeAll, toChild, &o.input));
  if (fromOut != none) work.push_back(std::thread(readAll, fromOut, &r.out));
  if (fromErr != none) work.push_back(std::thread(readAll, fromErr, &r.err));
  if (WaitForSingleObject(pi.hProcess, o.timeout > 0 ? (DWORD)(o.timeout * 1000)
                                                     : INFINITE) == WAIT_TIMEOUT) {
    r.timedOut = true;
    if (!job || !TerminateJobObject(job, 1)) TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, INFINITE);
  }
  for (auto& t : work) t.join();
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hProcess);
  if (job) CloseHandle(job);
  r.status = r.timedOut ? -1 : (int)code;
  if (r.timedOut) r.problem = argv[0] + ": stopped, it took too long";
  return r;
}

}  // namespace

#else

namespace {

// A program started by another thread must never get a pipe's end from the
// moment between pipe() and the flag: reading would then end with that program.
#ifndef __linux__
std::mutex s_starting;     // no pipe2: no program starts in that moment
#endif

// Both ends close on exec and lie above the standard streams: a dup2 of a
// descriptor onto itself would keep the flag and close it in the child.
bool makePipe(int fd[2])
{
#ifdef __linux__
  if (pipe2(fd, O_CLOEXEC) != 0) return false;
#else
  std::lock_guard<std::mutex> lock(s_starting);
  if (pipe(fd) != 0) return false;
#endif
  for (int i = 0; i < 2; i++) {
    const int up = fcntl(fd[i], F_DUPFD_CLOEXEC, 3);
    close(fd[i]);
    fd[i] = up;
  }
  if (fd[0] >= 0 && fd[1] >= 0) return true;
  for (int i = 0; i < 2; i++) if (fd[i] >= 0) close(fd[i]);
  return false;
}

void shut(int& fd)
{
  if (fd >= 0) close(fd);
  fd = -1;
}

int exitStatus(int st)
{
  return WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
}

struct Child {
  pid_t pid;
  int in, out, err;      // this program's ends of the pipes, or -1
  Child() : pid(-1), in(-1), out(-1), err(-1) {}
};

// posix_spawn, not fork: the windows are multithreaded, and a fork copies the
// page tables of a large program for each call.
int spawnChild(const vector<string>& argv, const Spawn::Options& o, bool wait,
               const sigset_t& mask, Child& c)
{
  vector<char*> av;
  for (const string& a : argv) av.push_back(const_cast<char*>(a.c_str()));
  av.push_back(0);
  vector<string> env;
  for (char **e = environ; e && *e; e++) {
    bool replaced = false;
    for (auto& v : o.env)
      replaced = replaced || strncmp(*e, (v.first + "=").c_str(), v.first.size() + 1) == 0;
    if (!replaced) env.push_back(*e);
  }
  for (auto& v : o.env) env.push_back(v.first + "=" + v.second);
  vector<char*> ev;
  for (string& e : env) ev.push_back(&e[0]);
  ev.push_back(0);

  int in[2] = {-1, -1}, out[2] = {-1, -1}, err[2] = {-1, -1};
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  int rc = 0;
  if (!o.inputFile.empty())
    rc = posix_spawn_file_actions_addopen(&fa, 0, o.inputFile.c_str(), O_RDONLY, 0);
  else if (wait && !o.input.empty()) {
    if (makePipe(in)) rc = posix_spawn_file_actions_adddup2(&fa, in[0], 0);
    else rc = errno;
  } else if (!wait || o.noInput)
    rc = posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
  if (rc == 0) {
    if (!o.outputFile.empty())
      rc = posix_spawn_file_actions_addopen(&fa, 1, o.outputFile.c_str(),
                                            O_WRONLY | O_CREAT | O_TRUNC, 0666);
    else if (o.out == Spawn::CAPTURE && wait) {
      if (makePipe(out)) rc = posix_spawn_file_actions_adddup2(&fa, out[1], 1);
      else rc = errno;
    } else if (o.out == Spawn::DISCARD)
      rc = posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
  }
  if (rc == 0) {
    if (o.err == Spawn::WITH_OUTPUT)
      rc = posix_spawn_file_actions_adddup2(&fa, 1, 2);
    else if (o.err == Spawn::CAPTURE && wait) {
      if (makePipe(err)) rc = posix_spawn_file_actions_adddup2(&fa, err[1], 2);
      else rc = errno;
    } else if (o.err == Spawn::DISCARD)
      rc = posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
  }
  // Last: the file names above are relative to this program's directory.
  if (rc == 0 && !o.dir.empty())
    rc = posix_spawn_file_actions_addchdir_np(&fa, o.dir.c_str());

  posix_spawnattr_t at;
  posix_spawnattr_init(&at);
  posix_spawnattr_setsigmask(&at, &mask);
  short flags = POSIX_SPAWN_SETSIGMASK;
  // A group of its own: a time-out ends all of it, and Ctrl-C in the terminal
  // ECCE was started from does not reach a program that is to live on.
  if (!wait || o.timeout > 0) {
    flags |= POSIX_SPAWN_SETPGROUP;
    posix_spawnattr_setpgroup(&at, 0);
  }
  posix_spawnattr_setflags(&at, flags);
  if (rc == 0) {
#ifndef __linux__
    std::lock_guard<std::mutex> lock(s_starting);
#endif
    rc = posix_spawnp(&c.pid, av[0], &fa, &at, &av[0], &ev[0]);
  }
  posix_spawnattr_destroy(&at);
  posix_spawn_file_actions_destroy(&fa);
  shut(in[0]); shut(out[1]); shut(err[1]);
  if (rc != 0) { shut(in[1]); shut(out[0]); shut(err[0]); return rc; }
  c.in = in[1]; c.out = out[0]; c.err = err[0];
  return 0;
}

typedef std::chrono::steady_clock Clock;

// Feeds and reads all pipes together, so a program that fills one while we
// wait on another cannot block.  False when the time is up.
bool converse(Child& c, const string& input, Spawn::Result& r, bool limited,
              Clock::time_point end)
{
  size_t done = 0;
  if (c.in >= 0) fcntl(c.in, F_SETFL, fcntl(c.in, F_GETFL) | O_NONBLOCK);
  while (c.in >= 0 || c.out >= 0 || c.err >= 0) {
    struct pollfd p[3] = {{c.in, POLLOUT, 0}, {c.out, POLLIN, 0}, {c.err, POLLIN, 0}};
    int ms = -1;
    if (limited) {
      const long left = (long)std::chrono::duration_cast<std::chrono::milliseconds>(
          end - Clock::now()).count();
      if (left <= 0) return false;
      ms = (int)std::min(left, 60000L);
    }
    if (poll(p, 3, ms) < 0) {
      if (errno == EINTR) continue;
      return true;
    }
    if (c.in >= 0 && p[0].revents) {
      const ssize_t n = write(c.in, input.data() + done, input.size() - done);
      if (n > 0) done += n;
      if (done == input.size() || (n < 0 && errno != EAGAIN && errno != EINTR)) shut(c.in);
    }
    for (int i = 1; i < 3; i++) {
      int& fd = i == 1 ? c.out : c.err;
      if (fd < 0 || !p[i].revents) continue;
      char buf[8192];
      const ssize_t n = read(fd, buf, sizeof buf);
      if (n > 0) (i == 1 ? r.out : r.err).append(buf, n);
      else if (n == 0 || errno != EINTR) shut(fd);
    }
  }
  return true;
}

// True once pid has ended, with its wait status; false when the time is up.
bool ended(pid_t pid, int& st, bool limited, Clock::time_point end)
{
  for (;;) {
    const pid_t w = waitpid(pid, &st, limited ? WNOHANG : 0);
    if (w == pid) return true;
    if (w < 0 && errno != EINTR) { st = -1; return true; }
    if (limited && w == 0) {
      if (Clock::now() >= end) return false;
      usleep(5000);
    }
  }
}

}  // namespace

#endif


Spawn::Result Spawn::run(const vector<string>& argv, const Options& o)
{
#ifdef _WIN32
  return launch(argv, o, true);
#else
  Result r;
  if (argv.empty() || argv[0].empty()) { r.problem = "no program given"; return r; }

  // SIGCHLD stays blocked while waiting, as in system(): a process-wide
  // handler must not take the status first.  SIGPIPE: a program that does
  // not read its input must not end this one.
  sigset_t block, old, pending;
  sigemptyset(&block);
  sigaddset(&block, SIGCHLD);
  sigaddset(&block, SIGPIPE);
  pthread_sigmask(SIG_BLOCK, &block, &old);
  sigpending(&pending);
  const bool hadPipe = sigismember(&pending, SIGPIPE);

  Child c;
  const int rc = spawnChild(argv, o, true, old, c);
  if (rc != 0) {
    r.problem = argv[0] + ": " + strerror(rc);
  } else {
    r.started = true;
    const bool limited = o.timeout > 0;
    const Clock::time_point end = Clock::now() +
        std::chrono::milliseconds((long long)(o.timeout * 1000));
    int st = 0;
    if (!converse(c, o.input, r, limited, end) || !ended(c.pid, st, limited, end)) {
      r.timedOut = true;
      r.problem = argv[0] + ": stopped, it took too long";
      kill(-c.pid, SIGTERM);
      const bool gone = ended(c.pid, st, true, Clock::now() + std::chrono::seconds(2));
      kill(-c.pid, SIGKILL);
      if (!gone) ended(c.pid, st, false, end);
    }
    shut(c.in); shut(c.out); shut(c.err);
    r.status = r.timedOut || st == -1 ? -1 : exitStatus(st);
    if (!r.timedOut && st != -1 && WIFSIGNALED(st)) r.termSignal = WTERMSIG(st);
  }

  if (!hadPipe) {
    sigpending(&pending);
    if (sigismember(&pending, SIGPIPE)) {
      sigset_t one;
      int sig;
      sigemptyset(&one);
      sigaddset(&one, SIGPIPE);
      sigwait(&one, &sig);
    }
  }
  pthread_sigmask(SIG_SETMASK, &old, 0);
  return r;
#endif
}


bool Spawn::start(const vector<string>& argv, const Options& o, string *problem)
{
#ifdef _WIN32
  Result r = launch(argv, o, false);
  if (problem) *problem = r.problem;
  return r.started;
#else
  if (problem) problem->clear();
  if (argv.empty() || argv[0].empty()) {
    if (problem) *problem = "no program given";
    return false;
  }
  sigset_t all, old;
  sigfillset(&all);
  pthread_sigmask(SIG_BLOCK, &all, &old);
  Child c;
  const int rc = spawnChild(argv, o, false, old, c);
  if (rc == 0) {
    // Takes the exit status when it ends, so no zombie is left.  The thread
    // has every signal blocked, so handlers stay with the threads that had them.
    const pid_t pid = c.pid;
    try {
      std::thread([pid]() {
        int st;
        while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
      }).detach();
    } catch (...) {}       // a zombie is better than no program
  }
  pthread_sigmask(SIG_SETMASK, &old, 0);
  if (rc != 0 && problem) *problem = argv[0] + ": " + strerror(rc);
  return rc == 0;
#endif
}
