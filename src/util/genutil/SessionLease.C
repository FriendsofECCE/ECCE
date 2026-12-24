///////////////////////////////////////////////////////////////////////////////
// SOURCE FILENAME: SessionLease.C   (see include/util/SessionLease.H)
///////////////////////////////////////////////////////////////////////////////
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "util/PosixCompat.H"
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include <set>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#endif

#include "util/Ecce.H"
#include "util/SessionLease.H"

using std::string;
using std::vector;

namespace {

string resolvedSelf()
{
  char buf[PATH_MAX];
#if defined(__linux__)
  ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
  if (n <= 0) return "";
  buf[n] = '\0';
  return buf;
#elif defined(__APPLE__)
  uint32_t size = sizeof(buf);
  if (_NSGetExecutablePath(buf, &size) != 0) return "";
  char real[PATH_MAX];
  return realpath(buf, real) ? string(real) : string();
#else
  return "";
#endif
}

string realOf(const string& path)
{
  char real[PATH_MAX];
  return realpath(path.c_str(), real) ? string(real) : string();
}

// $ECCE_HOME/bin holds it, or $ECCE_HOME/bin/<name> resolves to it.
bool isEcceProgram(const string& exe, string& name)
{
  const char* home = getenv("ECCE_HOME");
  if (!home || !*home || exe.empty()) return false;
  name = exe.substr(exe.rfind('/') + 1);
  string bindir = realOf(string(home) + "/bin");
  if (!bindir.empty() && exe.compare(0, bindir.size() + 1, bindir + "/") == 0)
    return true;
  return realOf(string(home) + "/bin/" + name) == exe;
}

void mkdirs(const string& path)
{
  for (size_t i = 1; i <= path.size(); i++)
    if (i == path.size() || path[i] == '/')
      mkdir(path.substr(0, i).c_str(), 0700);
}

bool sameFile(int fd, const string& path)
{
  struct stat a, b;
  return fstat(fd, &a) == 0 && stat(path.c_str(), &b) == 0 &&
         a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

}  // namespace

namespace SessionLease {

bool useLease()
{
  const char* m = getenv("ECCE_SESSION_LIVENESS");
  return !(m && strcmp(m, "proc") == 0);
}

bool useProc()
{
#if defined(__linux__)
  const char* m = getenv("ECCE_SESSION_LIVENESS");
  return !(m && strcmp(m, "lease") == 0);
#else
  return false;
#endif
}

void acquire()
{
  static bool done = false;
  if (done) return;
  done = true;
  const char* home = getenv("ECCE_REALUSERHOME");
  string key = Ecce::sessionKey();
  string name;
  if (!home || !*home || key.empty() || !isEcceProgram(resolvedSelf(), name))
    return;
  string dir = string(home) + "/.ECCE/leases/" + key;
  string path = dir + "/" + name + "." + std::to_string((long)getpid());
  // A reader that finds the file before it is locked takes it for stale
  // and removes it; then the lock is on a file nobody can see, so check
  // that the path still names it, and start again if not. The descriptor
  // stays open for the life of the process; exec closes it.
  for (int attempt = 0; attempt < 20; attempt++) {
    mkdirs(dir);
    // A reader also removes an empty directory, between mkdirs and open.
    int fd = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (fd >= 0) {
      if (flock(fd, LOCK_EX | LOCK_NB) == 0 && sameFile(fd, path)) return;
      close(fd);
    }
    usleep(10000);
  }
}

vector<Holder> live(const string& statedir, const string& key)
{
  vector<Holder> found;
  string base = statedir + "/leases";
  string prefix = Ecce::sessionKeyFor("0000000000000000");
  prefix.erase(prefix.size() - 16);       // <host>_
  vector<string> keys;
  if (!key.empty()) {
    keys.push_back(key);
  } else if (DIR* d = opendir(base.c_str())) {
    while (struct dirent* e = readdir(d)) {
      string k = e->d_name;
      if (k.compare(0, prefix.size(), prefix) == 0 &&
          k.size() == prefix.size() + 16)
        keys.push_back(k);
    }
    closedir(d);
  }
  for (size_t i = 0; i < keys.size(); i++) {
    string dir = base + "/" + keys[i];
    DIR* d = opendir(dir.c_str());
    if (!d) continue;
    while (struct dirent* e = readdir(d)) {
      string file = e->d_name;
      size_t dot = file.rfind('.');
      if (file[0] == '.' || dot == string::npos || dot == 0) continue;
      string path = dir + "/" + file;
      int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
      if (fd < 0) continue;
      if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
        if (errno == EWOULDBLOCK) {
          Holder h;
          h.key = keys[i];
          h.name = file.substr(0, dot);
          h.pid = atol(file.c_str() + dot + 1);
          found.push_back(h);
        }
      } else {
        unlink(path.c_str());               // stale: its holder has gone
      }
      close(fd);
    }
    closedir(d);
    rmdir(dir.c_str());                     // only succeeds when empty
  }
  return found;
}

}  // namespace SessionLease

namespace {

bool isJob(const string& name)
{
  return name == "eccejobstore" || name == "eccejobmaster";
}

// This user's processes running an ECCE program whose ECCE_REALUSERHOME
// (else HOME) is realhome, from /proc.
void procPrograms(const string& realhome, vector<SessionLease::Holder>& found)
{
#if defined(__linux__)
  DIR* proc = opendir("/proc");
  if (!proc) return;
  uid_t uid = getuid();
  while (struct dirent* e = readdir(proc)) {
    if (!isdigit((unsigned char)e->d_name[0])) continue;
    string dir = string("/proc/") + e->d_name;
    struct stat st;
    if (stat(dir.c_str(), &st) != 0 || st.st_uid != uid) continue;
    char buf[PATH_MAX];
    ssize_t n = readlink((dir + "/exe").c_str(), buf, sizeof(buf) - 1);
    if (n <= 0) continue;
    buf[n] = '\0';
    string exe = buf;
    static const string deleted = " (deleted)";     // rebuilt while running
    if (exe.size() > deleted.size() &&
        exe.compare(exe.size() - deleted.size(), deleted.size(), deleted) == 0)
      exe.erase(exe.size() - deleted.size());
    string name;
    if (!isEcceProgram(exe, name)) continue;
    std::ifstream env((dir + "/environ").c_str());
    string var, realHome, home, id;
    while (std::getline(env, var, '\0')) {
      if (var.compare(0, 18, "ECCE_REALUSERHOME=") == 0) realHome = var.substr(18);
      else if (var.compare(0, 5, "HOME=") == 0) home = var.substr(5);
      else if (var.compare(0, 16, "ECCE_SESSION_ID=") == 0) id = var.substr(16);
    }
    if ((realHome.empty() ? home : realHome) != realhome) continue;
    SessionLease::Holder h;
    h.key = Ecce::sessionKeyFor(id);
    h.name = name;
    h.pid = atol(e->d_name);
    found.push_back(h);
  }
  closedir(proc);
#else
  (void)realhome; (void)found;
#endif
}

}  // namespace

namespace SessionLease {

static vector<Holder> collect(bool sameSessionToo)
{
  vector<Holder> all, others;
  string realhome = Ecce::realUserHome();
  string own = Ecce::sessionKey();
  if (useLease()) all = live(realhome + "/.ECCE");
  if (useProc()) procPrograms(realhome, all);
  std::set<long> seen;
  for (size_t i = 0; i < all.size(); i++) {
    const Holder& h = all[i];
    if (h.pid == (long)getpid() || !seen.insert(h.pid).second) continue;
    if (!sameSessionToo && !own.empty() && h.key == own && !isJob(h.name)) continue;
    others.push_back(h);
  }
  return others;
}

vector<Holder> othersUsingServices() { return collect(false); }

// Every other program of this state directory, whatever its session: the
// ssh masters are the state directory's, not a session's (#631).
vector<Holder> otherPrograms() { return collect(true); }

// Keep in step with gui_running in packaging/windows/ecce-broker-win.
static bool isWindowProgram(const string& name)
{
  static const std::set<string> names = {
    "organizer", "builder", "calced", "launcher", "machregister",
    "machbrowser", "pertable", "vizthumbnail", "mdprepare", "gmxprepare",
    "mdoptimize", "mdenergy", "mddynamics", "solvate", "metadyn"};
  return names.count(name) != 0;
}

bool windowsOpen()
{
#ifdef _WIN32
  // No leases here. Another user's process cannot be opened, so it never
  // counts; the folder keeps other programs of the same name out.
  char self[MAX_PATH];
  DWORD len = GetModuleFileNameA(NULL, self, sizeof self);
  if (len == 0 || len >= sizeof self) return false;
  const string me = self;
  const string dir = me.substr(0, me.find_last_of("\\/") + 1);
  DWORD mySession = 0;
  ProcessIdToSessionId(GetCurrentProcessId(), &mySession);
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return false;
  bool open = false;
  PROCESSENTRY32 e;
  e.dwSize = sizeof e;
  for (BOOL more = Process32First(snap, &e); more && !open; more = Process32Next(snap, &e)) {
    DWORD session = 0;
    if (!ProcessIdToSessionId(e.th32ProcessID, &session) || session != mySession) continue;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID);
    if (!p) continue;
    char path[MAX_PATH];
    DWORD n = sizeof path;
    if (QueryFullProcessImageNameA(p, 0, path, &n)) {
      const string exe(path, n);
      if (exe.size() > dir.size() + 4 &&
          _strnicmp(exe.c_str(), dir.c_str(), dir.size()) == 0) {
        string name = exe.substr(dir.size(), exe.size() - dir.size() - 4);
        for (size_t i = 0; i < name.size(); i++)
          name[i] = (char)tolower((unsigned char)name[i]);
        open = isWindowProgram(name);
      }
    }
    CloseHandle(p);
  }
  CloseHandle(snap);
  return open;
#else
  const vector<Holder> all = otherPrograms();
  for (size_t i = 0; i < all.size(); i++)
    if (isWindowProgram(all[i].name)) return true;
  return false;
#endif
}

}  // namespace SessionLease

namespace SessionLease {

ProgramWatch::ProgramWatch(const std::string& key, const std::string& name)
  : p_key(key), p_name(name), p_pid(0), p_lastCheck(0) {}

void ProgramWatch::arm()
{
  if (p_pid || p_key.empty()) return;
  vector<Holder> h = live(string(Ecce::realUserHome()) + "/.ECCE", p_key);
  for (size_t i = 0; i < h.size(); i++)
    if (h[i].name == p_name) { p_pid = h[i].pid; return; }
}

bool ProgramWatch::gone()
{
  if (!p_pid) return false;
  long now = (long)time(0);
  if (now == p_lastCheck) return false;   // a directory scan a second is enough
  p_lastCheck = now;
  vector<Holder> h = live(string(Ecce::realUserHome()) + "/.ECCE", p_key);
  for (size_t i = 0; i < h.size(); i++)
    if (h[i].pid == p_pid) return false;
  return true;
}

}  // namespace SessionLease
