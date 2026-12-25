#include "comm/OpenSshTransport.H"
#include "comm/RemoteSteps.H"
#include "comm/SecretStore.H"
#ifndef _WIN32
#include <pwd.h>
#endif

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <set>
#include <atomic>
#include <mutex>
#include <thread>

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include "comm/DirectTransport.H"
#include "util/PipeCloexec.H"

namespace {

std::string shQuote(const std::string& s)
{
  std::string q = "'";
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\'') q += "'\\''";
    else q += s[i];
  }
  return q + "'";
}

// A path for the target's sh; a leading ~ still expands.
std::string shPath(const std::string& p)
{
  if (p == "~") return "\"$HOME\"";
  if (p.compare(0, 2, "~/") == 0) return "\"$HOME\"/" + shQuote(p.substr(2));
  return shQuote(p);
}

bool validName(const std::string& n)
{
  if (n.empty() || isdigit((unsigned char)n[0])) return false;
  for (size_t i = 0; i < n.size(); i++)
    if (!isalnum((unsigned char)n[i]) && n[i] != '_') return false;
  return true;
}

std::vector<std::string> splitLines(const std::string& t)
{
  std::vector<std::string> v;
  size_t pos = 0;
  while (pos < t.size()) {
    size_t nl = t.find('\n', pos);
    if (nl == std::string::npos) nl = t.size();
    // Windows' ssh.exe ends its lines with CRLF: a kept '\r' made
    // "controlmaster false" read as sharing, so every host took OpenSSH (#1384).
    size_t end = nl;
    while (end > pos && t[end-1] == '\r') end--;
    if (end > pos) v.push_back(t.substr(pos, end - pos));
    pos = nl + 1;
  }
  return v;
}

std::string baseName(std::string p)
{
  while (p.size() > 1 && p[p.size()-1] == '/') p.erase(p.size()-1);
  size_t slash = p.rfind('/');
  return slash == std::string::npos ? p : p.substr(slash + 1);
}

std::string joinPath(const std::string& dir, const std::string& name)
{
  if (dir.empty() || dir[dir.size()-1] == '/') return dir + name;
  return dir + "/" + name;
}

std::string lower(std::string s)
{
  for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]);
  return s;
}

// The script command, as in SshTransport: stdin carries the script, which
// reads it from fd 3 so that nothing it runs can consume it.
const char* const kScriptExec = "sh -c 'exec 3<&0 </dev/null; . /dev/fd/3'";

// The script is the first line of stdin, escaped for printf %b; whatever
// follows on stdin is left to the script (file data, the monitor protocol).
// The login shell parses this line, so it sticks to quotes csh and sh share.
const char* const kDataExec =
  "sh -c 'IFS= read -r l; eval \"$(printf %b \"$l\")\"'";

std::string oneLine(const std::string& script)
{
  std::string e;
  for (size_t i = 0; i < script.size(); i++) {
    if (script[i] == '\\') e += "\\\\";
    else if (script[i] == '\n') e += "\\n";
    else e += script[i];
  }
  return e + "\n";
}

int keepaliveSec()
{
  const char* e = getenv("ECCE_SSH_KEEPALIVE");
  if (!e || !*e) return 30;
  int v = atoi(e);
  return v < 0 ? 0 : v;
}

struct OpenSshStream : RemoteStream {
  OpenSshStream() : pid(-1), appFd(-1) {}
  long pid;
  int appFd;
};

}  // namespace

OpenSshTransport::OpenSshTransport(const std::string& host, int port,
                                   const std::string& user)
  : p_host(host), p_user(user), p_program("ssh"), p_port(port), p_jumpPort(0),
    p_connectTimeout(15), p_askTimeout(120), p_connected(false),
    p_cancelled(false), p_refused(false), p_unreachable(false), p_prompted(false), p_usedIdx(0)
{
  const char* t = getenv("ECCE_SSH_ASK_TIMEOUT");
  if (t && atoi(t) > 0) p_askTimeout = atoi(t);
}

OpenSshTransport::~OpenSshTransport() {}

void OpenSshTransport::setJumpHost(const std::string& host, int port,
                                   const std::string& user)
{
  p_jumpHost = host;
  p_jumpPort = port;
  p_jumpUser = user;
}

// ---- backend selection ----

OpenSshTransport::Backend OpenSshTransport::requestedBackend()
{
  const char* e = getenv("ECCE_SSH_BACKEND");
  if (e && !strcmp(e, "libssh")) return BACKEND_LIBSSH;
  if (e && !strcmp(e, "openssh")) return BACKEND_OPENSSH;
  return BACKEND_AUTO;
}

bool OpenSshTransport::sharesConnection(const std::string& out)
{
  bool shares = false;
  for (const std::string& line : splitLines(out)) {
    size_t sp = line.find(' ');
    if (sp == std::string::npos) continue;
    std::string key = lower(line.substr(0, sp));
    std::string val = lower(line.substr(sp + 1));
    // ssh -G prints "controlmaster false" for the default and for "no".
    if (key == "controlmaster" && val != "false" && val != "no") shares = true;
    if (key == "controlpath" && val != "none") shares = true;
  }
  return shares;
}

bool OpenSshTransport::proxiesConnection(const std::string& out)
{
  for (const std::string& line : splitLines(out)) {
    size_t sp = line.find(' ');
    if (sp == std::string::npos) continue;
    std::string key = lower(line.substr(0, sp));
    std::string val = lower(line.substr(sp + 1));
    // "proxyusefdpass" is a different key and is always printed.
    if ((key == "proxyjump" || key == "proxycommand") && val != "none" &&
        !val.empty())
      return true;
  }
  return false;
}

namespace {
struct SshG { bool shares, proxied; };

SshG sshG(const std::string& host, const std::string& user,
          const std::string& configFile)
{
  static std::mutex mu;
  static std::map<std::string, SshG> cache;
  const std::string key = configFile + "\n" + user + "\n" + host;
  std::lock_guard<std::mutex> lock(mu);
  std::map<std::string, SshG>::iterator it = cache.find(key);
  if (it != cache.end()) return it->second;

  std::vector<std::string> args;
  args.push_back("ssh");
  args.push_back("-G");
  if (!configFile.empty()) { args.push_back("-F"); args.push_back(configFile); }
  if (!user.empty()) { args.push_back("-l"); args.push_back(user); }
  args.push_back("--");
  args.push_back(host);
  TransportResult r = DirectTransport::runProcess(args, "", -1, -1, 15);
  SshG g;
  g.shares = r.status == 0 && OpenSshTransport::sharesConnection(r.out);
  g.proxied = r.status == 0 && OpenSshTransport::proxiesConnection(r.out);
  cache[key] = g;
  return g;
}
}  // namespace

bool OpenSshTransport::configSharesConnection(const std::string& host,
                                              const std::string& user,
                                              const std::string& configFile)
{
  return sshG(host, user, configFile).shares;
}

bool OpenSshTransport::configProxiesConnection(const std::string& host,
                                               const std::string& user,
                                               const std::string& configFile)
{
  return sshG(host, user, configFile).proxied;
}

namespace {
bool nestedRequested(const std::string& jumpHost)
{
  const char* e = getenv("ECCE_SSH_FRONTEND");
  return !jumpHost.empty() && e && !strcmp(e, "nested");
}

bool sshOnPath()
{
  const char* p = getenv("PATH");
  std::string path = p ? p : "";
  size_t pos = 0;
  while (pos <= path.size()) {
    size_t c = path.find(':', pos);
    if (c == std::string::npos) c = path.size();
    std::string d = path.substr(pos, c - pos);
    if (access(((d.empty() ? "." : d) + "/ssh").c_str(), X_OK) == 0) return true;
    pos = c + 1;
  }
  return false;
}

// ssh binds <path>.<16 random chars> before renaming, and a unix socket
// path holds 104 bytes on macOS; room is kept for an overflow suffix "-NN".
const size_t kSocketLimit = 104, kSocketExtra = 17, kNameLen = 16 + 3;

void logOnce(const std::string& why)
{
  static std::mutex mu;
  static std::string last;
  std::lock_guard<std::mutex> lock(mu);
  if (why == last) return;
  last = why;
  fprintf(stderr, "ecce: ssh control directory not used: %s\n", why.c_str());
}

std::string hex16(unsigned long long h)
{
  char b[17];
  snprintf(b, sizeof b, "%016llx", h);
  return b;
}
}  // namespace

namespace {
std::mutex gNoFwdMu;
std::set<std::string> gNoFwd;
}  // namespace

bool OpenSshTransport::forwardingRefused(const std::string& host,
                                         const std::string& jumpHost)
{
  if (jumpHost.empty()) return false;
  std::lock_guard<std::mutex> lock(gNoFwdMu);
  return gNoFwd.count(host + "\n" + jumpHost) > 0;
}

// A front end that refuses TCP forwarding cannot serve ssh -J; the host then
// goes to libssh (nested) for the rest of the process.
void OpenSshTransport::noteForwardingRefused(const TransportResult& r)
{
  if (!ownsFromDir() || p_jumpHost.empty() || r.timedOut || r.status != 255)
    return;
  const std::string low = lower(r.err);
  const bool stdio = low.find("stdio forwarding failed") != std::string::npos;
  if (!stdio && (low.find("administratively prohibited") == std::string::npos ||
                 masterAlive()))
    return;
  std::lock_guard<std::mutex> lock(gNoFwdMu);
  if (gNoFwd.insert(p_host + "\n" + p_jumpHost).second)
    fprintf(stderr, "ecce: %s refuses forwarding for ssh -J to %s; "
            "using the built-in ssh client for it\n",
            p_jumpHost.c_str(), p_host.c_str());
}

#ifndef _WIN32
// The directory's name is ours (ecce_ssh_control_setup) but a reaper may
// have removed it after `ecce` set it up; libssh instead would cost a login
// per process. Made again only inside a private parent, with the files the
// reaper reads, so it is still swept with the state directory's last program.
static bool remakeControlDir(const std::string& dir)
{
  const std::string::size_type slash = dir.rfind('/');
  if (slash == std::string::npos || slash == 0) return false;
  const std::string root = dir.substr(0, slash);
  if (mkdir(root.c_str(), 0700) != 0 && errno != EEXIST) return false;
  struct stat rb;
  if (lstat(root.c_str(), &rb) != 0 || !S_ISDIR(rb.st_mode) ||
      rb.st_uid != geteuid() || (rb.st_mode & 077) != 0)
    return false;
  if (mkdir(dir.c_str(), 0700) != 0) return errno == EEXIST;
  if (chmod(dir.c_str(), 0700) != 0) return false;
  const char* home = getenv("ECCE_HOME");
  const char* state = getenv("ECCE_REALUSERHOME");
  if (!state || !*state) state = getenv("HOME");
  const struct { const char* name; std::string text; } files[] = {
    {"/.born", ""}, {"/.claim", ""},
    {"/.home", std::string(home ? home : "") + "\n"},
    {"/.state", std::string(state ? state : "") + "\n"}};
  for (const auto& f : files) {
    FILE* fp = fopen((dir + f.name).c_str(), "wx");
    if (!fp) continue;
    fputs(f.text.c_str(), fp);
    fclose(fp);
  }
  return true;
}
#endif

std::string OpenSshTransport::ownedControlDir()
{
#ifdef _WIN32
  return "";
#else
  const char* e = getenv("ECCE_SSH_CONTROL_DIR");
  if (!e || !*e) return "";
  std::string dir = e;
  while (dir.size() > 1 && dir[dir.size()-1] == '/') dir.erase(dir.size()-1);
  struct stat sb;
  if (lstat(dir.c_str(), &sb) != 0 && errno == ENOENT && remakeControlDir(dir))
    lstat(dir.c_str(), &sb);
  if (lstat(dir.c_str(), &sb) != 0 || !S_ISDIR(sb.st_mode) ||
      sb.st_uid != geteuid() || (sb.st_mode & 0777) != 0700) {
    logOnce(dir + " is not a directory of ours with mode 0700");
    return "";
  }
  if (dir.size() + 1 + kNameLen + kSocketExtra >= kSocketLimit) {
    logOnce(dir + " is too long for a control socket");
    return "";
  }
  return dir;
#endif
}

OpenSshTransport::Backend OpenSshTransport::backendFor(const std::string& host,
                                                       const std::string& user,
                                                       const std::string& configFile,
                                                       const std::string& jumpHost)
{
  Backend b = requestedBackend();
  if (b != BACKEND_AUTO) return b;
  // ECCE owns the master for every host; -J cannot serve a front end that
  // only allows nested ssh.
  if (!nestedRequested(jumpHost) && !ownedControlDir().empty() && sshOnPath() &&
      !forwardingRefused(host, jumpHost))
    return BACKEND_OPENSSH;
  // libssh cannot prompt on a proxy's own login, and a shared connection
  // is something only the ssh command can use.
  return configSharesConnection(host, user, configFile) ||
         configProxiesConnection(host, user, configFile) ? BACKEND_OPENSSH
                                                         : BACKEND_LIBSSH;
}

namespace {
const char* const kHostKeyText[] = {
  "host key verification failed", "remote host identification has changed", 0 };
const char* const kLoginText[] = {
  "permission denied", "no more authentication methods",
  "too many authentication failures", 0 };
// A master that has no room for another session (sshd MaxSessions).
const char* const kUnreachableText[] = {
  "timed out", "connection refused", "no route to host",
  "network is unreachable", "could not resolve",
  "name or service not known",
  "temporary failure in name resolution", 0 };
const char* const kSessionRefusedText[] = {
  "administratively prohibited", "session open refused",
  "session request failed", 0 };

bool mentions(const std::string& low, const char* const* list)
{
  for (int i = 0; list[i]; i++)
    if (low.find(list[i]) != std::string::npos) return true;
  return false;
}
}  // namespace

bool OpenSshTransport::hostDidNotAnswer(const std::string& error)
{
  return mentions(lower(error), kUnreachableText);
}

std::string OpenSshTransport::explainFailure(const std::string& host,
                                             const std::string& err,
                                             bool sharedConnection)
{
  const char* const* hostKey = kHostKeyText;
  const char* const* login = kLoginText;
  static const char* const connection[] = {
    "could not resolve hostname", "connection refused", "connection timed out",
    "no route to host", "connection closed by", "connection reset by",
    "network is unreachable", "kex_exchange_identification",
    "mux_client_request_session", "broken pipe", "ssh: connect to host",
    "timed out during banner exchange", "operation timed out",
    "control socket", "connection to ", 0 };

  const std::string low = lower(err);
  for (int i = 0; hostKey[i]; i++)
    if (low.find(hostKey[i]) != std::string::npos)
      return "The host key of " + host + " is not known or has changed. Run "
             "\"ssh " + host + "\" once in a terminal to check and accept it, "
             "then try again.";
  for (int i = 0; login[i]; i++)
    if (low.find(login[i]) != std::string::npos) {
      if (sharedConnection)
        return "No shared ssh connection to " + host + " is open. Run \"ssh " +
               host + "\" once in a terminal (that opens it), then try again.";
      return "ssh to " + host + " needs an interactive login; log in once "
             "with 'ssh " + host + "' (your connection sharing / two-factor), "
             "then try again.";
    }
  for (int i = 0; connection[i]; i++) {
    size_t at = low.find(connection[i]);
    if (at == std::string::npos) continue;
    size_t b = low.rfind('\n', at);
    b = b == std::string::npos ? 0 : b + 1;
    size_t e = err.find('\n', at);
    std::string line = err.substr(b, e == std::string::npos ? std::string::npos : e - b);
    while (!line.empty() && (line[line.size()-1] == '\r')) line.erase(line.size()-1);
    return "ssh connection to " + host + " failed: " + line;
  }
  return "";
}

// ---- commands ----

// Here and below "--" ends the options: a host name is never read as one.
std::vector<std::string> OpenSshTransport::sshArgs(const std::string& remoteCmd) const
{
  std::vector<std::string> a;
  a.push_back(p_program);
  a.push_back("-T");
  a.push_back("-x");
  const std::string opts[] = {
    "BatchMode=yes", "LogLevel=ERROR", "ClearAllForwardings=yes",
    "ConnectTimeout=" + std::to_string(p_connectTimeout) };
  for (size_t i = 0; i < sizeof opts / sizeof opts[0]; i++) {
    a.push_back("-o");
    a.push_back(opts[i]);
  }
  // A link that goes silent ends the command instead of hanging it.
  if (int ka = keepaliveSec()) {
    a.push_back("-o"); a.push_back("ServerAliveInterval=" + std::to_string(ka));
    a.push_back("-o"); a.push_back("ServerAliveCountMax=3");
  }
  std::vector<std::string> t = targetArgs();
  a.insert(a.end(), t.begin(), t.end());
  a.push_back("--");
  a.push_back(p_host);
  a.push_back(remoteCmd);
  return a;
}

std::vector<std::string> OpenSshTransport::targetArgs() const
{
  std::vector<std::string> a;
  if (!p_configFile.empty()) { a.push_back("-F"); a.push_back(p_configFile); }
  if (p_port > 0) { a.push_back("-p"); a.push_back(std::to_string(p_port)); }
  if (!p_user.empty()) { a.push_back("-l"); a.push_back(p_user); }
  if (!p_jumpHost.empty()) {
    std::string j = p_jumpUser.empty() ? p_jumpHost : p_jumpUser + "@" + p_jumpHost;
    if (p_jumpPort > 0) j += ":" + std::to_string(p_jumpPort);
    a.push_back("-J");
    a.push_back(j);
  }
  std::vector<std::string> c = controlArgs();
  a.insert(a.end(), c.begin(), c.end());
  return a;
}

std::vector<std::string> OpenSshTransport::controlArgs() const
{
  std::vector<std::string> a;
  if (ownsFromDir()) {
    const char* pe = getenv("ECCE_SSH_CONTROL_PERSIST");
    std::string persist = pe && *pe ? pe : "8h";
    for (size_t i = 0; i < persist.size(); i++)
      if (!isalnum((unsigned char)persist[i])) persist = "8h";
    a.push_back("-o"); a.push_back("ControlMaster=auto");
    p_usedIdx = overflowIndex();
    a.push_back("-o"); a.push_back("ControlPath=" + socketFor(p_usedIdx));
    a.push_back("-o"); a.push_back("ControlPersist=" + persist);
  } else if (legacyOwnsControl()) {
    // Short, so that %C (a hash) keeps the socket under the 108-byte limit.
    const char* h = getenv("ECCE_REALUSERHOME");
    if (!h || !*h) h = getenv("HOME");
    const std::string dir = std::string(h ? h : "/tmp") + "/.ECCE/cm";
    mkdir((std::string(h ? h : "/tmp") + "/.ECCE").c_str(), 0700);
    mkdir(dir.c_str(), 0700);
    a.push_back("-o"); a.push_back("ControlMaster=auto");
    a.push_back("-o"); a.push_back("ControlPath=" + dir + "/%C");
    a.push_back("-o"); a.push_back("ControlPersist=10m");
  }
  return a;
}

// A proxied host with no sharing of its own gets ECCE's, so that the proxy
// is logged in to once and not for every command.
bool OpenSshTransport::ownsControl() const
{
  return ownsFromDir() || legacyOwnsControl();
}

bool OpenSshTransport::legacyOwnsControl() const
{
#ifdef _WIN32
  // Win32-OpenSSH has no control sockets: with ControlMaster every command
  // fails ("getsockname failed: Not a socket", #1384).
  return false;
#else
  return p_jumpHost.empty() &&
         configProxiesConnection(p_host, p_user, p_configFile) &&
         !configSharesConnection(p_host, p_user, p_configFile);
#endif
}

// The user's own sharing wins over ours.
bool OpenSshTransport::ownsFromDir() const
{
  return !nestedRequested(p_jumpHost) && !ownedControlDir().empty() &&
         !configSharesConnection(p_host, p_user, p_configFile);
}

namespace {
const int kMaxOverflow = 8;

#ifndef O_NOFOLLOW
#define O_NOFOLLOW 0
#endif

// Small state files next to the sockets; the directory is ours alone
// (ownedControlDir), and O_NOFOLLOW keeps a planted link from redirecting them.
std::string readSmall(const std::string& path)
{
  int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return "";
  char b[64];
  ssize_t n = read(fd, b, sizeof b - 1);
  close(fd);
  return n > 0 ? std::string(b, n) : "";
}

// A password is longer than readSmall's buffer.
std::string readSecret(const std::string& path)
{
  int fd = open(path.c_str(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0) return "";
  char b[4096];
  ssize_t n = read(fd, b, sizeof b - 1);
  close(fd);
  std::string s = n > 0 ? std::string(b, n) : "";
  while (!s.empty() && (s[s.size()-1] == '\n' || s[s.size()-1] == '\r')) s.erase(s.size()-1);
  return s;
}

// A stored password is kept only on tmpfs: the fallback directory under the
// home may be NFS.
bool onTmpfs(const std::string& dir)
{
  const char* x = getenv("XDG_RUNTIME_DIR");
  std::string root = x ? x : "";
#ifdef __APPLE__
  if (root.empty()) { const char* t = getenv("TMPDIR"); root = t ? t : ""; }
#endif
  while (root.size() > 1 && root[root.size()-1] == '/') root.erase(root.size()-1);
  return !root.empty() && dir.compare(0, root.size() + 1, root + "/") == 0;
}

void writeSmall(const std::string& path, const std::string& text)
{
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC,
                0600);
  if (fd < 0) return;
  size_t done = 0;
  while (done < text.size()) {
    ssize_t w = write(fd, text.data() + done, text.size() - done);
    if (w > 0) done += w;
    else if (!(w < 0 && errno == EINTR)) break;
  }
  close(fd);
}

// One lock per host: the login prompt and the overflow index are the
// session's, not a process's.  CLOEXEC, so that the master a login leaves
// behind does not keep the lock.
struct HostLock {
  int fd;
  explicit HostLock(const std::string& path) : fd(open(path.c_str(),
      O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600)) {
    if (fd >= 0)
      while (flock(fd, LOCK_EX) != 0 && errno == EINTR) {}
  }
  ~HostLock() { if (fd >= 0) close(fd); }
};
}  // namespace

std::string OpenSshTransport::socketFor(int index) const
{
  char lh[256] = "";
  gethostname(lh, sizeof lh - 1);
  // Everything that makes two connections different, so that one socket
  // never serves another host, user or route.
  std::string id = std::string(lh) + "\n" + p_user + "\n" + p_host + "\n" +
                   std::to_string(p_port) + "\n" + p_jumpHost + "\n" +
                   std::to_string(p_jumpPort) + "\n" + p_jumpUser + "\n" +
                   p_configFile;
  unsigned long long h = 1469598103934665603ULL;   // FNV-1a
  for (size_t i = 0; i < id.size(); i++) {
    h ^= (unsigned char)id[i];
    h *= 1099511628211ULL;
  }
  std::string name = hex16(h);
  if (index > 0) name += "-" + std::to_string(index);
  return ownedControlDir() + "/" + name;
}

int OpenSshTransport::overflowIndex() const
{
  if (ownedControlDir().empty()) return 0;
  int i = atoi(readSmall(socketFor(0) + ".idx").c_str());
  return i < 0 ? 0 : i > kMaxOverflow ? kMaxOverflow : i;
}

std::string OpenSshTransport::controlSocketPath() const
{
  return ownsFromDir() ? socketFor(overflowIndex()) : "";
}

// MaxSessions: one master carries about ten sessions, and every monitor
// holds one for the whole job.
bool OpenSshTransport::nextOverflowMaster(const TransportResult& r)
{
  if (!ownsFromDir() || r.timedOut || r.status != 255) return false;
  if (!mentions(lower(r.err), kSessionRefusedText)) return false;
  const std::string base = socketFor(0);
  {
    // A process that met the same refusal may have moved on already: join it.
    // After the last index the first comes again: its master may have died
    // (a dropped network) or have room by now, and a dead one is opened
    // again with the shared login, never by the libssh fallback.
    HostLock lk(base + ".lock");
    int cur = overflowIndex();
    if (cur == p_usedIdx)
      writeSmall(base + ".idx", std::to_string((cur + 1) % (kMaxOverflow + 1)) + "\n");
  }
  // A master another process opened is joined; otherwise open one.
  return masterAlive() || (!p_askpass.empty() && !promptsSuppressed() && openMaster());
}

bool OpenSshTransport::sharedConnection() const
{
  return ownsControl() || configSharesConnection(p_host, p_user, p_configFile);
}

// ---- opening the shared connection ----

namespace {
// One login at a time, held while ssh asks; gMasterMu guards only the two
// lists below, as the window's thread takes it (forgetMasterAttempts).
// Order: gMasterTurn first.
std::mutex gMasterTurn;
std::mutex gMasterMu;
// Hosts that do not use ECCE's master directory: a refused or cancelled
// attempt, and when, so that a monitor that reconnects every few seconds does
// not put up a dialog every time.  ECCE's own masters use <hash>.outcome.
std::map<std::string, time_t> gMasterFailed;
std::set<std::string> gMasterCancelled;   // of those, the ones the user cancelled
const int kRetryAfterSec = 120;
thread_local int tNoPrompt = 0;
}  // namespace

OpenSshTransport::NoPrompt::NoPrompt(bool on) : p_on(on) { if (p_on) ++tNoPrompt; }
OpenSshTransport::NoPrompt::~NoPrompt() { if (p_on) --tNoPrompt; }
bool OpenSshTransport::promptsSuppressed() { return tNoPrompt > 0; }

void OpenSshTransport::forgetMasterAttempts()
{
  std::lock_guard<std::mutex> lock(gMasterMu);
  gMasterFailed.clear();
  gMasterCancelled.clear();
  //  The session's shared memory of a cancelled or unanswered login too: a
  //  Reconnect the user asks for must be able to ask for the password, not
  //  fail for the rest of the retry window.
  const std::string dir = ownedControlDir();
  if (dir.empty()) return;
  if (DIR* d = opendir(dir.c_str())) {
    while (struct dirent* e = readdir(d)) {
      const std::string n = e->d_name;
      if (n.size() > 8 && n.compare(n.size() - 8, 8, ".outcome") == 0)
        unlink((dir + "/" + n).c_str());
    }
    closedir(d);
  }
}

void OpenSshTransport::stopOwnedMasters()
{
#ifndef _WIN32
  if (!ownsFromDir()) return;
  const std::string base = socketFor(0);
  HostLock lock(base + ".lock");
  for (int i = 0; i <= kMaxOverflow; ++i) {
    const std::string socket = socketFor(i);
    struct stat st;
    if (lstat(socket.c_str(), &st) != 0 || !S_ISSOCK(st.st_mode)) continue;
    std::vector<std::string> a = {p_program, "-O", "stop", "-S", socket};
    if (p_port > 0) { a.push_back("-p"); a.push_back(std::to_string(p_port)); }
    if (!p_user.empty()) { a.push_back("-l"); a.push_back(p_user); }
    a.push_back("--");
    a.push_back(p_host);
    DirectTransport::runProcess(a, "", -1, -1, 5);
    unlink((socket + ".pw").c_str());
  }
#endif
}

bool OpenSshTransport::masterAlive() const
{
  std::vector<std::string> a;
  a.push_back(p_program);
  a.push_back("-O");
  a.push_back("check");
  std::vector<std::string> t = targetArgs();
  a.insert(a.end(), t.begin(), t.end());
  a.push_back("--");
  a.push_back(p_host);
  return DirectTransport::runProcess(a, "", -1, -1, 15).status == 0;
}

bool OpenSshTransport::wantsMaster(const TransportResult& r) const
{
  if (p_askpass.empty() || promptsSuppressed() || r.status != 255 || r.timedOut)
    return false;
  const std::string low = lower(r.err);
  // The probe got as far as a login: the host answers now, whatever a recent
  // "unreachable" outcome says.
  p_probeAnswered = mentions(low, kLoginText);
  if (mentions(low, kLoginText) || mentions(low, kHostKeyText))
    return sharedConnection();
  // A refused login on a proxy's hop says nothing at LogLevel=ERROR; 255
  // with no master up is then all there is.  With one up, 255 is the
  // script's own status and must not run it again.
  return ownsControl() && !masterAlive();
}

// "permission denied (" is ssh's own line, with the methods it tried; without
// the bracket it can be a message of the login shell.  A master that refused a
// session says nothing by itself: ssh then logs in on its own and runs the
// script.
bool OpenSshTransport::neverSent(const TransportResult& r)
{
  static const char* const text[] = {
    "permission denied (", "no more authentication methods",
    "too many authentication failures", "stdio forwarding failed",
    "ssh: connect to host", "could not resolve hostname", 0 };
  const std::string low = lower(r.err);
  return r.status == 255 && !r.timedOut && r.out.empty() &&
         (mentions(low, text) || mentions(low, kHostKeyText));
}

bool OpenSshTransport::openMaster()
{
  // Recorded before blocking: an outcome written after this was reached while
  // this caller waited, and answers for it too.
  const time_t waitedAt = time(0);
  std::lock_guard<std::mutex> turn(gMasterTurn);
  const bool owned = ownsFromDir();
  std::string base, outcomeFile;
  std::unique_ptr<HostLock> flk;
  if (owned) {
    base = socketFor(0);
    outcomeFile = base + ".outcome";
    flk.reset(new HostLock(base + ".lock"));
  }
  // Another session may have opened it while this one waited its turn.
  if (masterAlive()) return true;
  p_cancelled = p_refused = p_unreachable = p_prompted = false;
  p_forgetCached = false;
  p_accepted.clear();
  std::string key;
  if (owned) {
    // The holder before us asked and was not answered or refused: asking
    // again straight away would be a second dialog for the same login.
    // An unreachable host asked nothing, so a later caller may try again.
    long t = 0;
    char w[16] = "";
    if (sscanf(readSmall(outcomeFile).c_str(), "%ld %15s", &t, w) == 2 &&
        strcmp(w, "ok") != 0 &&
        (strcmp(w, "unreachable") == 0
           ? (t >= waitedAt && !p_probeAnswered)
           : (t >= waitedAt || time(0) - t < kRetryAfterSec))) {
      p_cancelled = !strcmp(w, "cancelled") || !strcmp(w, "timeout");
      p_unreachable = !strcmp(w, "unreachable");
      p_refused = !p_cancelled && !p_unreachable;
      return false;
    }
  } else {
    key = p_configFile + "\n" + p_user + "\n" + p_host + "\n" + p_jumpHost;
    std::lock_guard<std::mutex> lock(gMasterMu);
    std::map<std::string, time_t>::iterator f = gMasterFailed.find(key);
    if (f != gMasterFailed.end() && time(0) - f->second < kRetryAfterSec) {
      p_cancelled = gMasterCancelled.count(key) > 0;
      return false;
    }
  }

  // The password to offer: the caller's, else the one the last login here
  // used (kept beside the master, see onTmpfs).
  // Not on a route through another host: ssh asks the jump host first, and a
  // password for the target must never go to a different host's prompt.
  const bool viaOtherHost = !p_jumpHost.empty() ||
      configProxiesConnection(p_host, p_user, p_configFile);
  std::string pw = viaOtherHost ? std::string() : p_password;
  std::string pwFile;
  bool pwKept = false;
  if (owned && !viaOtherHost) {
    pwFile = base + ".pw";
    pwKept = onTmpfs(ownedControlDir());
    if (pw.empty() && pwKept) pw = readSecret(pwFile);
  }
  // Then the system's store, if the user asked to remember this login.
  SecretStore::Login who;
  who.host = p_host;
  who.user = p_user;
  if (who.user.empty()) {
    struct passwd* pe = getpwuid(getuid());
    if (pe) who.user = pe->pw_name;
  }
  who.port = p_port > 0 ? p_port : 22;
  who.jump = p_jumpHost;
  const bool storeUsable = owned && !viaOtherHost && SecretStore::available();
  if (pw.empty() && storeUsable) SecretStore::lookup(who, pw);

  // ssh asks again after a refusal; askpass records a cancel in this file
  // (its directory is ours alone) so that one cancel is one dialog.  An
  // owned master's state directory lives in the control directory (tmpfs).
  const char* tmpdir = getenv("TMPDIR");
  std::string stateDir = (owned ? ownedControlDir() + "/.ask"
                          : std::string(tmpdir && *tmpdir ? tmpdir : "/tmp") +
                            "/ecce-askpass") + ".XXXXXX";
  std::vector<char> tmpl(stateDir.begin(), stateDir.end());
  tmpl.push_back('\0');
  const bool haveState = mkdtemp(&tmpl[0]) != 0;
  if (haveState) stateDir = &tmpl[0];

  // A known password reaches askpass through a FIFO in the state directory
  // (0700): not argv, environment or a file, and ssh closes inherited fds.
  std::string fifo;
  std::thread writer;
  std::atomic<bool> giveUp(false);
  if (owned && haveState && !pw.empty()) {
    fifo = stateDir + "/password";
    if (mkfifo(fifo.c_str(), 0600) == 0) {
      const std::string pwl = pw + "\n";
      writer = std::thread([fifo, pwl, &giveUp]() {
        int fd = open(fifo.c_str(), O_WRONLY | O_CLOEXEC);  // waits for askpass
        if (fd < 0) return;
        if (!giveUp) {
          size_t done = 0;
          while (done < pwl.size()) {
            ssize_t w = write(fd, pwl.data() + done, pwl.size() - done);
            if (w > 0) done += w;
            else if (!(w < 0 && errno == EINTR)) break;
          }
        }
        close(fd);
      });
    } else fifo.clear();
  }

  // The user's own ssh configuration decides ControlMaster and
  // ControlPersist unless ECCE owns the master; -f leaves the master behind
  // once the login is done.
  std::vector<std::string> a;
  a.push_back("env");
  a.push_back("SSH_ASKPASS=" + p_askpass);
  if (haveState) a.push_back("ECCE_ASKPASS_STATE=" + stateDir + "/cancelled");
  if (!fifo.empty()) a.push_back("ECCE_ASKPASS_PWFIFO=" + fifo);
  if (haveState) a.push_back("ECCE_ASKPASS_ANSWER=" + stateDir + "/answer");
  if (storeUsable) a.push_back("ECCE_ASKPASS_REMEMBER=1");
  a.push_back("SSH_ASKPASS_REQUIRE=force");
  a.push_back("ECCE_ASKPASS_HOST=" + p_host);
  a.push_back("ECCE_ASKPASS_USER=" + p_user);
  a.push_back(p_program);
  a.push_back("-f");
  a.push_back("-N");
  a.push_back("-x");
  a.push_back("-o");
  a.push_back("BatchMode=no");
  a.push_back("-o");
  a.push_back("ConnectTimeout=" + std::to_string(p_connectTimeout));
  if (owned) {
    // A silent link ends the master instead of leaving every command on it hanging.
    a.push_back("-o"); a.push_back("ServerAliveInterval=" + std::to_string(keepaliveSec() ? keepaliveSec() : 30));
    a.push_back("-o"); a.push_back("ServerAliveCountMax=3");
  }
  std::vector<std::string> t = targetArgs();
  a.insert(a.end(), t.begin(), t.end());
  a.push_back("--");
  a.push_back(p_host);
  TransportResult r = DirectTransport::runProcess(a, "", -1, -1, p_askTimeout);
  if (writer.joinable()) {
    // ssh never asked for a password: release the writer, which waits for a reader.
    giveUp = true;
    int rd = open(fifo.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    writer.join();
    if (rd >= 0) close(rd);
  }
  bool ok = !r.timedOut && r.status == 0 && masterAlive();
  const bool userCancel = !ok && haveState &&
                          access((stateDir + "/cancelled").c_str(), F_OK) == 0;
  // An unanswered prompt is the same to everyone else as a cancelled one.
  p_cancelled = userCancel || (!ok && r.timedOut);
  p_refused = !ok && !p_cancelled && mentions(lower(r.err), kLoginText);
  // A network or connect failure says nothing about the password.
  p_unreachable = !ok && !p_cancelled && !p_refused &&
                  hostDidNotAnswer(r.err);
  // What askpass saw: a dialog shown, the stored password fed, and whether
  // ssh asked again after it (= it was refused).
  auto marked = [&](const char* f) {
    return haveState && access((stateDir + "/" + f).c_str(), F_OK) == 0;
  };
  p_prompted = marked("asked");
  const bool fed = marked("fed");
  const bool storedRefused = marked("refused") || (!ok && p_refused && fed);
  std::string answered;
  bool remember = false;
  if (haveState) {
    // Line 1 is the password, line 2 "remember" when the box was ticked.
    answered = readSecret(stateDir + "/answer");
    size_t nl = answered.find('\n');
    if (nl != std::string::npos) {
      remember = answered.compare(nl + 1, std::string::npos, "remember") == 0;
      answered.erase(nl);
    }
  }
  if (storedRefused) {
    // Forget it: the same wrong password must not be sent again.
    if (!pwFile.empty()) unlink(pwFile.c_str());
    if (storeUsable) SecretStore::forgetRemembered(who);
    p_forgetCached = true;
  }
  if (ok && owned && !viaOtherHost) {
    const std::string good = !answered.empty() ? answered : fed ? pw : "";
    if (!good.empty()) {
      p_accepted = good;
      if (pwKept && good != readSecret(pwFile)) writeSmall(pwFile, good + "\n");
      if (remember && storeUsable && SecretStore::save(who, good))
        SecretStore::noteRemembered(who);
    }
  }
  if (!ok && !userCancel) {
    std::string why = r.timedOut ? "no answer in time" : r.err;
    while (!why.empty() && (why[why.size()-1] == '\n' || why[why.size()-1] == '\r'))
      why.erase(why.size() - 1);
    fprintf(stderr, "ecce: could not open the ssh connection to %s: %s\n",
            p_host.c_str(), why.c_str());
  }
  if (haveState) {
    unlink((stateDir + "/password").c_str());
    unlink((stateDir + "/cancelled").c_str());
    for (const char* f : {"answer", "fed", "refused", "asked", "typed"})
      unlink((stateDir + "/" + f).c_str());
    rmdir(stateDir.c_str());
  }
  if (owned) {
    const char* word = ok ? "ok" : userCancel ? "cancelled"
                     : r.timedOut ? "timeout"
                     : p_unreachable ? "unreachable" : "failed";
    writeSmall(outcomeFile, std::to_string((long)time(0)) + " " + word + "\n");
  } else {
    std::lock_guard<std::mutex> lock(gMasterMu);
    if (ok) gMasterFailed.erase(key);
    else gMasterFailed[key] = time(0);
    if (p_cancelled) gMasterCancelled.insert(key);
    else gMasterCancelled.erase(key);
  }
  return ok;
}

std::string OpenSshTransport::envPrefix(std::string& error) const
{
  std::string s;
  for (std::map<std::string, bool>::const_iterator i = p_unset.begin();
       i != p_unset.end(); ++i) {
    if (!validName(i->first)) { error = "bad variable name " + i->first; return ""; }
    s += "unset " + i->first + "\n";
  }
  for (std::map<std::string, std::string>::const_iterator i = p_env.begin();
       i != p_env.end(); ++i) {
    if (!validName(i->first)) { error = "bad variable name " + i->first; return ""; }
    s += "export " + i->first + "=" + shQuote(i->second) + "\n";
  }
  return s;
}

// 255 is ssh's own failure status; the script's stderr is mixed into err, so
// only text that reads like an ssh message turns it into a connection error.
void OpenSshTransport::explain(TransportResult& r) const
{
  if (r.timedOut) return;
  p_sessionsFull = false;
  if (r.status == 255) {
    // "Run ssh in a terminal" helps only when the user's own config shares.
    std::string why = explainFailure(p_host, r.err,
      configSharesConnection(p_host, p_user, p_configFile));
    // ssh follows a master's refusal with a login of its own, which BatchMode
    // denies on a password-only host: that denial says nothing of the password.
    const std::string low = lower(r.err);
    if (ownsFromDir() && mentions(low, kSessionRefusedText) &&
        low.find("stdio forwarding failed") == std::string::npos && masterAlive()) {
      p_sessionsFull = true;
      why = "Every shared connection to " + p_host + " is at the server's "
            "session limit (MaxSessions); try again when a job has ended.";
    } else if (ownsFromDir() && p_unreachable) {
      why = p_host + " did not answer; ECCE tries again later.";
    } else if (ownsFromDir() && mentions(low, kLoginText))
      why = p_cancelled ? "The login to " + p_host + " was cancelled or not answered."
                        : "The login to " + p_host + " was refused; check the "
                          "user name and password, then try again.";
    if (!why.empty()) { r.error = why; r.status = -1; }
  } else if (r.status < 0 && !r.error.empty() &&
             r.error.find("command not found") != std::string::npos) {
    r.error = "cannot run " + p_program + ": " + r.error;
  }
}

TransportResult OpenSshTransport::runImpl(const std::string& script, int timeoutSec,
                                          bool useDir)
{
  TransportResult res;
  std::string err;
  std::string envp = envPrefix(err);
  if (!err.empty()) { res.error = err; return res; }
  // The script is read from fd 3 and stdin is /dev/null, as in DirectTransport.
  std::string full = "exec 3<&-\n" + envp + (useDir ? withDir(script) : script);
  if (p_once && ownsControl() && !masterAlive()) {
    // A script that must not run twice gets its login beforehand, from one
    // that may.
    p_once = false;
    res = runImpl("exit 0\n", p_connectTimeout + 15, false);
    p_once = true;
    if (res.status != 0) { res.timedOut = false; return res; }
  }
  res = DirectTransport::runProcess(sshArgs(kScriptExec), full, -1, -1, timeoutSec);
  if (p_once && (res.timedOut || (res.status == 255 && !neverSent(res)))) {
    // 255 without a word from ssh, over a master that is up, is the script's
    // own status.
    p_lost = res.timedOut || !res.err.empty() || !ownsControl() || !masterAlive();
    explain(res);
    return res;
  }
  if (wantsMaster(res) && openMaster())
    res = DirectTransport::runProcess(sshArgs(kScriptExec), full, -1, -1,
                                      timeoutSec);
  noteForwardingRefused(res);
  for (int n = 0; n < kMaxOverflow && (!p_once || neverSent(res)) &&
                  nextOverflowMaster(res); n++)
    res = DirectTransport::runProcess(sshArgs(kScriptExec), full, -1, -1,
                                      timeoutSec);
  if (p_once)
    p_lost = res.timedOut || (res.status == 255 && !neverSent(res));
  explain(res);
  return res;
}

TransportResult OpenSshTransport::run(const std::string& script, int timeoutSec)
{
  return runImpl(script, timeoutSec, true);
}

TransportResult OpenSshTransport::runWithData(const std::string& script, int inFd,
                                              int outFd, int timeoutSec)
{
  TransportResult res = DirectTransport::runProcess(
    sshArgs(kDataExec), oneLine(script), inFd, outFd, timeoutSec);
  // The failed attempt may have taken some of the data; a descriptor that
  // cannot be rewound is not retried.
  if (wantsMaster(res) &&
      (inFd < 0 || lseek(inFd, 0, SEEK_SET) == 0) &&
      (outFd < 0 || (lseek(outFd, 0, SEEK_SET) == 0 && ftruncate(outFd, 0) == 0)) &&
      openMaster())
    res = DirectTransport::runProcess(sshArgs(kDataExec), oneLine(script), inFd,
                                      outFd, timeoutSec);
  noteForwardingRefused(res);
  for (int n = 0; n < kMaxOverflow && nextOverflowMaster(res) &&
       (inFd < 0 || lseek(inFd, 0, SEEK_SET) == 0) &&
       (outFd < 0 || (lseek(outFd, 0, SEEK_SET) == 0 && ftruncate(outFd, 0) == 0));
       n++)
    res = DirectTransport::runProcess(sshArgs(kDataExec), oneLine(script), inFd,
                                      outFd, timeoutSec);
  explain(res);
  return res;
}

bool OpenSshTransport::connect(std::string& error)
{
  p_connected = false;
  TransportResult r = runImpl("exit 0\n", p_connectTimeout + 15, false);
  if (r.status != 0) {
    std::string why = r.error;
    if (why.empty()) {
      why = r.err;
      while (!why.empty() && (why[why.size()-1] == '\n' || why[why.size()-1] == '\r'))
        why.erase(why.size() - 1);
    }
    error = why.empty() ? "cannot connect to " + p_host : why;
    return false;
  }
  p_connected = true;
  return true;
}

long OpenSshTransport::spawnDetached(const std::string& script, std::string& error,
                                     const std::string& logFile)
{
  std::string target = logFile.empty() ? "/dev/null" : shQuote(logFile);
  //  macOS has no setsid command; nohup alone keeps the job past the
  //  connection there.  sh -c because the login shell may be csh.
  TransportResult r = run("sh -c " + shQuote(
      "s=$(command -v setsid); $s nohup sh -c " + shQuote(script) + " >>" +
      target + " 2>&1 </dev/null & echo $!") + "\n", 30);
  if (r.status != 0 || !r.error.empty()) {
    error = r.error.empty() ? "spawn failed: " + r.err : r.error;
    return -1;
  }
  long pid = strtol(r.out.c_str(), 0, 10);
  if (pid <= 0) {
    error = "no process id returned: " + r.out;
    return -1;
  }
  return pid;
}

// ---- files: streamed through cat, so the mode and every byte survive ----

bool OpenSshTransport::put(const std::string& localPath, const std::string& remotePath,
                           std::string& error)
{
  int in = open(localPath.c_str(), O_RDONLY | O_CLOEXEC);
  if (in < 0) { error = "cannot read " + localPath + ": " + strerror(errno); return false; }
  struct stat sb;
  fstat(in, &sb);
  char mode[16];
  snprintf(mode, sizeof mode, "%04o", (unsigned)(sb.st_mode & 07777));
  std::string p = shPath(remotePath);
  // The server's umask trimmed nothing here: chmod restores what was asked.
  // cat takes a read error here and a lost connection for the end of the file:
  // what is too short is removed, or it would pass for the whole one.  More
  // than expected is a file that grew.  The ":" ends the shell, with the old
  // file untouched, when it may not be written.
#ifdef _WIN32
  const long long size = 0;   // read as text: fewer bytes than the file has
#else
  const long long size = sb.st_size;
#endif
  TransportResult r = runWithData(
      "( : > " + p + " ) || exit 1\n"
      "if cat > " + p + " && { ! [ -f " + p + " ] || "
      "[ \"$(($(wc -c < " + p + ")))\" -ge " +
      std::to_string(size) + " ]; }; then\n"
      "chmod " + mode + " " + p + "\nelse\n"
      "echo 'the file did not arrive whole' >&2\n"
      "[ -f " + p + " ] && rm -f " + p + "\nexit 1\nfi\n", in, -1, 120);
  close(in);
  if (r.status != 0 || !r.error.empty()) {
    std::string why = r.error.empty() ? r.err : r.error;
    error = "cannot write " + remotePath + ": " + why;
    return false;
  }
  return true;
}

bool OpenSshTransport::get(const std::string& remotePath, const std::string& localPath,
                           std::string& error)
{
  std::string p = shPath(remotePath);
  TransportResult m = runImpl("p=" + p + "\n[ -f \"$p\" ] && [ -r \"$p\" ] || "
    "{ echo \"cannot open $p\" >&2; exit 2; }\n"
    "stat -c %a \"$p\" 2>/dev/null || stat -f %Lp \"$p\" || echo 644\n", 60, false);
  if (m.status != 0 || !m.error.empty()) {
    error = "cannot read " + remotePath + ": " + (m.error.empty() ? m.err : m.error);
    return false;
  }
  mode_t mode = (mode_t)strtol(m.out.c_str(), 0, 8);
  int out = open(localPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (out < 0) { error = "cannot write " + localPath + ": " + strerror(errno); return false; }
  TransportResult r = runWithData("cat < " + p + "\n", -1, out, 600);
  bool ok = r.status == 0 && r.error.empty();
  if (!ok)
    error = "cannot read " + remotePath + ": " + (r.error.empty() ? r.err : r.error);
  else
    fchmod(out, mode & 07777);
  close(out);
  return ok;
}

namespace {
// The checksum of the POSIX cksum command, which every host has.
struct Cksum {
  Cksum() : crc(0), size(0) {}
  void byte(unsigned char c)
  {
    static const std::vector<uint32_t> table = makeTable();
    crc = (crc << 8) ^ table[((crc >> 24) ^ c) & 0xff];
  }
  void add(const char* p, size_t n)
  {
    for (size_t i = 0; i < n; i++) byte((unsigned char)p[i]);
    size += n;
  }
  std::string text() const
  {
    Cksum c(*this);
    for (unsigned long long n = size; n; n >>= 8) c.byte(n & 0xff);
    return std::to_string((unsigned long)(~c.crc & 0xffffffffUL)) + " " +
           std::to_string(size);
  }
  static std::vector<uint32_t> makeTable()
  {
    std::vector<uint32_t> t(256);
    for (uint32_t i = 0; i < 256; i++) {
      uint32_t c = i << 24;
      for (int k = 0; k < 8; k++)
        c = (c & 0x80000000u) ? (c << 1) ^ 0x04C11DB7u : c << 1;
      t[i] = c;
    }
    return t;
  }
  uint32_t crc;
  unsigned long long size;
};

// The far side of putAll.  The stream is taken to its end into one file and
// cut up from there: a pipe cannot be read to an exact byte count in plain
// sh (head reads ahead, dd returns short).  Everything happens in a folder of
// its own inside the target, and only whole, checked files are renamed.
const char* const kTakeFiles = R"SH(
fin() { [ "$1" = ok ] && rm -rf "$t"; printf '\n%s %s %s\n' "$w" "$1" "$2"; exit 0; }
t=
unset CDPATH
[ "$(printf abcde | tail -c +2 | head -c 3 | cksum 2>/dev/null)" = '@PROBE@' ] || fin cannot 0
if [ ! -d "$d" ]; then
  [ -e "$d" ] && fin cannot 0
  mkdir -- "$d" || fin failed 0
fi
cd -P -- "$d" || fin failed 0
umask 077
n=0
while [ $n -lt 50 ]; do
  n=$((n + 1))
  mkdir "./.ecceput.$$.$n" 2>/dev/null && { t=./.ecceput.$$.$n; break; }
done
[ -n "$t" ] || fin cannot 0
trap 'rm -rf "$t"' 0
trap 'exit 1' 1 2 13 15
cat > "$t/all" || fin failed 0
take() {
  if [ "$3" -eq 0 ]; then : > "$t/$1"
  else tail -c "+$2" "$t/all" 2>/dev/null | head -c "$3" > "$t/$1"; fi || fin failed "$1"
  set -- "$@" $(cksum < "$t/$1")
  [ "$4 $3" = "$7 $8" ] || fin differs "$1"
  [ ! -d "./$6" ] || fin folder "$1"
  chmod "$5" "$t/$1" || fin failed "$1"
}
# The file that is there stays reachable until all the new ones are in place.
keep() {
  [ -e "./$2" ] || [ -L "./$2" ] || return 0
  ln "./$2" "$t/old$1" 2>/dev/null || cp -pP "./$2" "$t/old$1" || fin failed "$1"
}
place() {
  mv -f "$t/$1" "./$2" && return 0
  undo
  fin failed "$1"
}
# back N NAME: as it was before.  An old file that cannot go back stays in
# the folder, which is then not removed.
back() {
  [ ! -e "$t/$1" ] || return 0
  if [ -e "$t/old$1" ] || [ -L "$t/old$1" ]; then
    mv -f "$t/old$1" "./$2" || trap - 0
  else rm -f "./$2"; fi
}
)SH";
}  // namespace

RemoteTransport::PutAll OpenSshTransport::putAll(
  const std::vector<std::string>& files, const std::string& remoteDir,
  std::string& error)
{
  const long long kMaxBundle = 64LL * 1024 * 1024;   // larger: one by one
  long long expected = 0;
  std::set<std::string> names;
  for (size_t i = 0; i < files.size(); i++) {
    struct stat sb;
    if (stat(files[i].c_str(), &sb) != 0 || !S_ISREG(sb.st_mode))
      return PUT_NOT_HERE;
    expected += sb.st_size;
    if (expected > kMaxBundle || !names.insert(baseName(files[i])).second)
      return PUT_NOT_HERE;
  }

  // A file, so that a login made meanwhile can send it again.
  const char* base = getenv("TMPDIR");
  std::string tmp = std::string(base && *base ? base : "/tmp") + "/ecceputXXXXXX";
  std::vector<char> path(tmp.begin(), tmp.end());
  path.push_back('\0');
  const int fd = mkstemp(&path[0]);
  if (fd < 0) return PUT_NOT_HERE;
  unlink(&path[0]);
  fcntl(fd, F_SETFD, FD_CLOEXEC);

  // The sizes and checksums are of the bytes read here, not of a second look.
  std::string take, keep, place, undo;
  unsigned long long at = 0;
  std::vector<char> buf(65536);
  for (size_t i = 0; i < files.size(); i++) {
    const std::string n = std::to_string(i + 1);
    const std::string name = baseName(files[i]);
    const int in = open(files[i].c_str(), O_RDONLY | O_CLOEXEC);
    struct stat sb;
    ssize_t got = in >= 0 && fstat(in, &sb) == 0 ? 1 : -1;
    Cksum sum;
    while (got > 0) {
      got = read(in, &buf[0], buf.size());
      if (got < 0 && errno == EINTR) { got = 1; continue; }
      if (got <= 0) break;
      sum.add(&buf[0], got);
      for (ssize_t done = 0; done < got; ) {
        const ssize_t w = write(fd, &buf[done], got - done);
        if (w > 0) done += w;
        else if (w < 0 && errno == EINTR) continue;
        else { close(in); close(fd); return PUT_NOT_HERE; }   // no room here
      }
    }
    if (got < 0) {
      error = "cannot read " + files[i] + ": " + strerror(errno);
      if (in >= 0) close(in);
      close(fd);
      return PUT_FAILED;
    }
    close(in);
    char mode[16];
    snprintf(mode, sizeof mode, "%04o", (unsigned)(sb.st_mode & 07777));
    const std::string crc = sum.text();
    take += "take " + n + " " + std::to_string(at + 1) + " " +
            std::to_string(sum.size) + " " + crc.substr(0, crc.find(' ')) +
            " " + mode + " " + shQuote(name) + "\n";
    place += "place " + n + " " + shQuote(name) + "\n";
    keep += "keep " + n + " " + shQuote(name) + "\n";
    undo += "back " + n + " " + shQuote(name) + "\n";
    at += sum.size;
  }

  const std::string word = RemoteSteps::randomWord();
  Cksum probe;
  probe.add("bcd", 3);
  std::string body = kTakeFiles;
  body.replace(body.find("@PROBE@"), 7, probe.text());
  // A folder called "-" would be the previous one to cd.
  const bool plain = remoteDir.compare(0, 1, "/") != 0 &&
                     remoteDir.compare(0, 1, "~") != 0;
  const std::string script = "w=" + word + "\nd=" +
    shPath(plain ? "./" + remoteDir : remoteDir) + body +
    "undo() {\n" + undo + "}\n" + take +
    "[ \"$(($(wc -c < \"$t/all\")))\" -eq " + std::to_string(at) +
    " ] || fin extra 0\n" + keep +
    "trap 'undo; exit 1' 1 2 13 15\n" + place + "trap '' 1 2 13 15\nfin ok " +
    std::to_string(files.size()) + "\n";

  if (lseek(fd, 0, SEEK_SET) != 0) { close(fd); return PUT_NOT_HERE; }
  TransportResult r = runWithData(script, fd, -1,
                                  120 + (int)(at / (256 * 1024)));
  close(fd);

  std::string kind;
  size_t which = 0;
  const std::string mark = "\n" + word + " ";
  const size_t m = r.out.rfind(mark);
  if (m != std::string::npos) {
    const std::string answer = r.out.substr(m + mark.size());
    const size_t sp = answer.find(' ');
    kind = answer.substr(0, sp);
    if (sp != std::string::npos) which = atoi(answer.c_str() + sp + 1);
  }
  if (r.status == 0 && r.error.empty()) {
    if (kind == "ok" && which == files.size()) return PUT_DONE;
    if (kind == "cannot") return PUT_NOT_HERE;
  }
  error = "cannot write " +
          (which > 0 && which <= files.size()
             ? joinPath(remoteDir, baseName(files[which - 1]))
             : "the files to " + remoteDir) + ": ";
  if (!r.error.empty()) error += r.error;
  else if (kind == "differs") error += "it did not arrive whole";
  else if (kind == "extra") error += "more arrived than was sent";
  else if (kind == "folder") error += "a folder has that name";
  else if (!r.err.empty()) error += r.err;
  else error += "no complete answer from " + p_host;
  return PUT_FAILED;
}

// ECCE's own shared connection is known by its socket, which a new login
// makes anew.  A connection shared by the user's own ssh set-up is not.
std::string OpenSshTransport::connectionId() const
{
  const std::string socket = controlSocketPath();
  struct stat sb;
  if (socket.empty() || lstat(socket.c_str(), &sb) != 0) return "";
  return socket + " " + socketStamp(sb);
}

std::string OpenSshTransport::socketStamp(const struct stat& sb)
{
  long nsec = 0;
#if defined(__APPLE__)
  nsec = sb.st_ctimespec.tv_nsec;
#elif !defined(_WIN32)
  nsec = sb.st_ctim.tv_nsec;
#endif
  return std::to_string((unsigned long long)sb.st_ino) + " " +
         std::to_string((long long)sb.st_ctime) + "." + std::to_string(nsec);
}

int OpenSshTransport::remoteKind(const std::string& remotePath)
{
  TransportResult r = runImpl("p=" + shPath(remotePath) + "\nif [ -d \"$p\" ]; "
    "then echo 1; elif [ -e \"$p\" ]; then echo 0; else echo -1; fi\n", 30, false);
  if (r.status != 0 || !r.error.empty()) return -2;
  std::string o = r.out;
  while (!o.empty() && isspace((unsigned char)o[o.size() - 1])) o.erase(o.size() - 1);
  if (o == "1") return 1;
  if (o == "0") return 0;
  if (o == "-1") return -1;
  return -2;
}

bool OpenSshTransport::remoteGlob(const std::string& pattern,
                                  std::vector<std::string>& out, std::string& error)
{
  out.clear();
  std::string pat = pattern;
  if (pat == "~") pat = ".";
  else if (pat.compare(0, 2, "~/") == 0) pat = pat.substr(2).empty() ? "." : pat.substr(2);
  if (pat.find_first_of("*?[") == std::string::npos) {
    out.push_back(pattern);
    return true;
  }
  std::string word;
  for (size_t i = 0; i < pat.size(); i++) {
    unsigned char c = pat[i];
    if (isalnum(c) || strchr("/._-+,:=@%*?[]", c)) word += (char)c;
    else { word += '\\'; word += (char)c; }
  }
  TransportResult r = run("for f in " + word + "; do if [ -e \"$f\" ] || "
                          "[ -L \"$f\" ]; then printf '%s\\n' \"$f\"; fi; done", 30);
  if (r.status != 0 || !r.error.empty()) {
    error = r.error.empty() ? "cannot expand " + pattern : r.error;
    return false;
  }
  out = splitLines(r.out);
  if (out.empty()) {
    error = pattern + ": No such file or directory";
    return false;
  }
  return true;
}

// Copies local (a file or a tree) to remote, which is the final name.
bool OpenSshTransport::putInto(const std::string& local, const std::string& remote,
                               std::string& error)
{
  struct stat sb;
  if (stat(local.c_str(), &sb) != 0) {
    error = "cannot read " + local + ": " + strerror(errno);
    return false;
  }
  if (!S_ISDIR(sb.st_mode)) return put(local, remote, error);
  std::string p = shPath(remote);
  TransportResult r = runImpl("[ -d " + p + " ] || mkdir " + p + "\n", 30, false);
  if (r.status != 0 || !r.error.empty()) {
    error = "cannot create directory " + remote + ": " +
            (r.error.empty() ? r.err : r.error);
    return false;
  }
  DIR* d = opendir(local.c_str());
  if (!d) { error = "cannot read " + local + ": " + strerror(errno); return false; }
  std::vector<std::string> names;
  while (struct dirent* e = readdir(d)) {
    std::string n = e->d_name;
    if (n != "." && n != "..") names.push_back(n);
  }
  closedir(d);
  std::sort(names.begin(), names.end());
  for (size_t i = 0; i < names.size(); i++)
    if (!putInto(joinPath(local, names[i]), joinPath(remote, names[i]), error))
      return false;
  return true;
}

bool OpenSshTransport::putTree(const std::string& localPath,
                               const std::string& remotePath, std::string& error)
{
  std::string target = remotePath;
  if (remoteKind(remotePath) == 1) target = joinPath(target, baseName(localPath));
  return putInto(localPath, target, error);
}

bool OpenSshTransport::getTree(const std::string& remotePath,
                               const std::string& localPath, std::string& error)
{
  struct stat nb;
  std::string tgt = localPath;
  if (stat(localPath.c_str(), &nb) == 0 && S_ISDIR(nb.st_mode))
    tgt = joinPath(localPath, baseName(remotePath));
  int kind = remoteKind(remotePath);
  if (kind < 0) { error = "cannot stat " + remotePath; return false; }
  if (kind == 0) return get(remotePath, tgt, error);
  std::string top = shPath(remotePath);
  TransportResult d = runImpl("cd " + top + " && find . -type d\n", 60, false);
  TransportResult f = runImpl("cd " + top + " && find . ! -type d\n", 60, false);
  if (d.status != 0 || f.status != 0) {
    error = "cannot list " + remotePath + ": " + d.err + f.err +
            (d.error.empty() ? f.error : d.error);
    return false;
  }
  std::vector<std::string> dirs = splitLines(d.out), files = splitLines(f.out);
  for (size_t i = 0; i < dirs.size(); i++) {
    std::string dst = dirs[i] == "." ? tgt : joinPath(tgt, dirs[i].substr(2));
    if (mkdir(dst.c_str(), 0755) != 0 && errno != EEXIST) {
      error = "cannot create " + dst + ": " + strerror(errno);
      return false;
    }
  }
  for (size_t i = 0; i < files.size(); i++)
    if (files[i].size() > 2 && !get(joinPath(remotePath, files[i].substr(2)),
                                    joinPath(tgt, files[i].substr(2)), error))
      return false;
  return true;
}

// ---- the monitor stream ----

RemoteStream* OpenSshTransport::openStream(const std::string& script, int& fd,
                                           std::string& error)
{
  std::string err;
  std::string envp = envPrefix(err);
  if (!err.empty()) { error = err; return 0; }
  // The remote stderr joins stdout; ssh's own messages are dropped, so the
  // reader sees the script's output or EOF and nothing else.
  std::string header = oneLine("exec 2>&1\n" + envp + withDir(script));

#ifdef _WIN32
  // No socketpair() here: ssh.exe runs on two pipes, one each way (#1384).
  DirectTransport::Stream st;
  if (!DirectTransport::openProcessStream(sshArgs(kDataExec), st, error))
    return 0;
  DirectTransport d;
  if (!d.writeStream(st, header)) {
    d.closeStream(st, 0);
    error = "cannot start command on " + p_host;
    return 0;
  }
  OpenSshStream* s = new OpenSshStream;
  s->pid = st.pid;
  s->appFd = fd = st.rfd;
  s->wfd = st.wfd;
  return s;
#else
  // With an owned master, ssh's stderr is kept (unlinked file) for as long
  // as it takes to see whether the master refused the session.
  const bool owned = ownsFromDir();
  for (int attempt = 0;; attempt++) {
  int sp[2];
  if (socketpairCloexec(AF_UNIX, SOCK_STREAM, 0, sp) != 0) {
    error = strerror(errno);
    return 0;
  }
  int devnull = -1;
  if (owned) {
    const char* td = getenv("TMPDIR");
    std::string t = std::string(td && *td ? td : "/tmp") + "/ecce-ssherr.XXXXXX";
    std::vector<char> tm(t.begin(), t.end());
    tm.push_back('\0');
    devnull = mkstemp(&tm[0]);
    if (devnull >= 0) {
      unlink(&tm[0]);
      fcntl(devnull, F_SETFD, FD_CLOEXEC);
    }
  }
  if (devnull < 0) devnull = open("/dev/null", O_WRONLY | O_CLOEXEC);
  if (devnull < 0) {
    error = strerror(errno);
    close(sp[0]); close(sp[1]);
    return 0;
  }
  long pid = DirectTransport::spawnProcess(sshArgs(kDataExec), sp[1], sp[1],
                                           devnull, error);
  close(sp[1]);
  if (pid < 0) { close(devnull); close(sp[0]); return 0; }

  // The script goes first.  ssh reads stdin as soon as it is connected, so
  // this returns then; if it cannot connect it exits and the send fails.
  size_t done = 0;
  while (done < header.size()) {
    ssize_t w = send(sp[0], header.data() + done, header.size() - done, MSG_NOSIGNAL);
    if (w > 0) done += w;
    else if (w < 0 && errno == EINTR) continue;
    else break;
  }
  bool refused = false;
  if (owned && attempt < kMaxOverflow) {
    // The master says so at once, but ssh then tries a connection of its own
    // (which may succeed or only fail later): the message is what counts.
    struct pollfd pf = { sp[0], POLLIN, 0 };
    poll(&pf, 1, 250);
    char eb[2048];
    ssize_t n = pread(devnull, eb, sizeof eb - 1, 0);
    if (n > 0) {
      TransportResult fake;
      fake.status = 255;
      fake.err.assign(eb, n);
      refused = nextOverflowMaster(fake);
    }
  }
  close(devnull);
  if (refused || done < header.size()) {
    DirectTransport::Stream st;
    st.pid = pid;
    st.rfd = sp[0];
    DirectTransport d;
    d.closeStream(st, 0);
    if (refused) continue;
    error = "cannot start command on " + p_host;
    return 0;
  }
  OpenSshStream* s = new OpenSshStream;
  s->pid = pid;
  s->appFd = sp[0];
  fd = sp[0];
  return s;
  }
#endif
}

// ssh has no way to signal a remote command without a tty; ending the client
// closes the session, and the monitor then sees EOF on its stdin.
void OpenSshTransport::interruptStream(RemoteStream* rs)
{
  OpenSshStream* s = static_cast<OpenSshStream*>(rs);
  if (!s || s->pid <= 0) return;
#ifdef _WIN32
  // The tree: with ProxyJump, ssh.exe runs a second ssh.exe for the jump.
  DirectTransport::killTree(s->pid, 130);
#else
  kill(-(pid_t)s->pid, SIGINT);
#endif
}

void OpenSshTransport::closeStream(RemoteStream* rs, int graceMs)
{
  OpenSshStream* s = static_cast<OpenSshStream*>(rs);
  if (!s) return;
  DirectTransport::Stream st;
  st.pid = s->pid;
  st.rfd = s->appFd;   // closing it is the EOF the monitor waits for
  st.wfd = s->wfd;
  DirectTransport d;
  d.closeStream(st, graceMs);
  delete s;
}
