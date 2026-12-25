///////////////////////////////////////////////////////////////////////////////
// SOURCE FILENAME: Ecce.C
//
//
// DESIGN:
//	This class is intended for generic Ecce functions like
//	argument processing and version number management.
//
//	Currently, it process the arguments -v and -V.  This should
//	be pulled from the argument stack but currently are not.
//
//	Most of the information about the version number is passed in
//	at instantiation time.  Thus this class is really intended to
//	be instantiated once at the beginning of each program.
//
//	The operating system and machine architecture are defined
//	statically within this class at compile time.  This class
//	will not compile if ECCE_OS is not defined.
//
//	Each program must define the global version data necessary
//	to instantiate this class.  A more desirable strategy would
//	be to do everything through the build process but this will
//	be impractical on ECCE' where a single build or tape cut
//	can include more than one tool with differing versions.
//
//      The environment variable static data members and methods
//      handle defaults if non-essential environment varaibles are
//      not set.
//
///////////////////////////////////////////////////////////////////////////////

#include <strstream>
using std::ostrstream;

#include <string.h>
#ifndef _WIN32
#include <pwd.h>
#include <unistd.h>
#endif
#include <stdlib.h>              // getenv
#include <algorithm>
#include <iterator>
#include <system_error>
#include <fstream>
#ifdef _WIN32
#include <windows.h>
#endif
#include "util/Filesystem.H"      // ecce::fs, also for macOS 10.13
#include "util/LocalData.H"
#include "util/PosixCompat.H"      // access, gethostname, setenv
#include <locale.h>
#include <cstdint>
#include <random>
#include <fstream>
#include <sys/stat.h>


#include "util/EcceException.H"
#include "util/RemoteServerDir.H"
#include "util/Ecce.H"
#include "util/EnvSwitches.H"
#include "util/ErrMsg.H"
#include "util/KeyValueReader.H"
#include "util/SFile.H"
#include "util/Preferences.H"
#include "util/SessionLease.H"

#include <iostream>
#include <set>
#include <map>
#include <mutex>


// ECCE_VERSION must be supplied by the Makefile.
const char* Ecce::p_ecceVersion = ECCE_VERSION;
#ifndef ECCE_BUILD_COMMIT
#define ECCE_BUILD_COMMIT ""
#endif


// -----------------------
// Public Member Functions
// -----------------------

// ---------- Virtual Destructor ------------
///////////////////////////////////////////////////////////////////////////////
// man
//  Description
//    Virtual destructor.
///////////////////////////////////////////////////////////////////////////////
Ecce::~Ecce(void)
{ }



///////////////////////////////////////////////////////////////////////////////
// Perform standard initialization required by all applications.
///////////////////////////////////////////////////////////////////////////////
void Ecce::initialize()
{
   // Force use of standard locale.  According to the man pages:
   // The locale "C"  or  "POSIX"  is  a  portable  locale;  its
   // LC_CTYPE  part  corresponds  to  the 7-bit ASCII character set.
   // We do this so that date strings are in english and not chineese or
   // some other language that messes up dav calls.
   // Alternatively we could use setlocale(LC_TIME,"") and use an
   // environment variable if C turns out not to be portable.
   // We also had problems with LC_NUMERIC for french locales so just
   // try setting LC_ALL rather than piece meal them.
   // Note that the "" argument causes setlocale to check env variables 
   // which should get set in the Ecce script.  This seemed to a better idea
   // than hardwiring it in case we run across special problems.
   setlocale(LC_ALL, "");
   // Numbers in files, input decks and parser output always use '.', whatever
   // the user's regional settings (a decimal comma breaks every PDB read).
   setlocale(LC_NUMERIC, "C");

   // Define a default exception handler that dumps core instead of just exit.
   EcceException::setDefaultHandler();

   // Switches ticked in Preferences > Advanced become environment variables
   // here, before any code reads them and before children are started (#307).
   EnvSwitches::apply();

   SessionLease::acquire();
}

#ifdef _WIN32
// These reach sh scripts, where a backslash is an escape ("C:\Users" breaks
// test -d and cp), so make them forward-slash paths whatever the user exported.
static struct WindowsEnvSlashes {
  WindowsEnvSlashes() {
    static const char* const vars[] = { "ECCE_HOME", "ECCE_TMPDIR", "ECCE_LOCAL_DATA" };
    for (const char* v : vars) {
      const char* e = getenv(v);
      if (!e || !strchr(e, '\\')) continue;
      std::string s = e;
      for (char& c : s) if (c == '\\') c = '/';
      _putenv_s(v, s.c_str());
    }
  }
} s_windowsEnvSlashes;
#endif

// Every ECCE program of a session holds its lease from the start (#233),
// also those that never call initialize(); acquire() runs once.
static struct SessionLeaseAtStart {
  SessionLeaseAtStart() { SessionLease::acquire(); }
} s_sessionLeaseAtStart;


// A dialog can be shown: X or Wayland on Linux and other X11 systems, the
// native desktop on macOS and Windows. The one place DISPLAY is read in
// C++ (tests/session/display_gate.sh).
bool Ecce::guiAvailable()
{
#if defined(__APPLE__) || defined(_WIN32)
  return true;
#else
  const char* x = getenv("DISPLAY");
  const char* w = getenv("WAYLAND_DISPLAY");
  return (x && *x) || (w && *w);
#endif
}



///////////////////////////////////////////////////////////////////////////////
//  man
//  Description
//	Returns the complete version name.
///////////////////////////////////////////////////////////////////////////////
const char * Ecce::ecceVersion() 
{
  return p_ecceVersion;
}


// Empty for a release build; the commit for anything else.
const char * Ecce::buildCommit()
{
  return ECCE_BUILD_COMMIT;
}



///////////////////////////////////////////////////////////////////////////////
//  man
//  Description
//    These static methods and the corresponding static data members
//    handle the retrieval of environment variable values.  They also
//    support default values if the environment variables are optional.
//    Run-Time errors are signalled if required environment variables
//    are not defined.
///////////////////////////////////////////////////////////////////////////////
//  Without the variables (a command-line tool run outside the ecce wrapper)
//  fall back to what the wrappers export by default: the login name and
//  $HOME.  Load-time objects (preferences, the periodic table) read these,
//  so a missing variable aborted ecce-thermo and ecce-rate before main().
const char* Ecce::realUser(void)
{
  static const char* realUser = getenv(Ecce::realUserVar);
  if (realUser == (const char*)0) {
#ifdef _WIN32
    realUser = getenv("USERNAME");
#else
    struct passwd *pw = getpwuid(getuid());
    realUser = pw ? strdup(pw->pw_name) : getenv("USER");
#endif
  }
  EE_RT_ASSERT(realUser !=  (const char*)0, EE_FATAL,
	       string("You Must Define ") + Ecce::realUserVar);
  return realUser;
}
// The remembered login is kept separately per mode: a name recalled
// for the central server (ECCE_REMOTE_SERVER) must never become the
// default for the local data server, and vice versa. Shared by
// serverUser() (reads it) and rememberServerUser() (writes it).
static const char* serverLoginPrefFile()
{
  return (getenv("ECCE_REMOTE_SERVER") != (const char*)0)
       ? "ServerLogin.remote" : "ServerLogin";
}

const char* Ecce::serverUser(void)
{
  // `ecce -l NAME`, or a name typed into the first login dialog of the
  // session (see setSessionServerUser()), is session-only: exported
  // rather than written to a file, so it can never leak into a later
  // plain `ecce` as a remembered login for the wrong server.
  const char* sessionLogin = getenv("ECCE_SERVER_LOGIN");
  if (sessionLogin != (const char*)0 && sessionLogin[0] != '\0') {
    return sessionLogin;
  }

  Preferences prefs(serverLoginPrefFile());
  static string login;
  if (prefs.getString("Login", login)) {
    return login.c_str();
  } else {
    return Ecce::realUser();
  }
}

// Called once, by whichever process owns the session's first successful
// data-server login (the gateway), when the name that actually
// authenticated differs from what serverUser() had assumed -- e.g. the
// user changed the name in the login dialog. Every later serverUser()
// call in THIS process, and in every process this one goes on to spawn
// (environment is inherited), returns `name` from then on.
void Ecce::setSessionServerUser(const string& name)
{
  setenv("ECCE_SERVER_LOGIN", name.c_str(), 1);
}

// Remembers `name` as the server login to default to next time, in the
// file for the current mode (see serverLoginPrefFile()) -- or, if it is
// the same as the Unix username, clears any existing override so that
// default (no file needed) applies again. Never call this for a name
// that came from `ecce -l`: that stays session-only by design, and
// letting it reach this file is exactly the bug this pair of functions
// exists to prevent (a central-server login becoming a later local
// session's default, or vice versa).
void Ecce::rememberServerUser(const string& name)
{
  Preferences prefs(serverLoginPrefFile());
  if (name == string(Ecce::realUser())) {
    prefs.remove_entry("Login");
  } else {
    prefs.setString("Login", name);
  }
  prefs.saveFile();
}
bool Ecce::validSessionId(const string& id)
{
  if (id.size() != 16) return false;
  for (size_t i = 0; i < id.size(); i++)
    if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f')))
      return false;
  return true;
}

string Ecce::sessionId()
{
  const char* id = getenv("ECCE_SESSION_ID");
  return (id && validSessionId(id)) ? string(id) : string();
}

// ECCE_HOST, else HOST, else the host name: ecce_session_host's order.
// On Windows the name is %COMPUTERNAME% (what ecce.cmd puts in HOST): the
// DNS host name differs from it in case, and while the file system then
// still finds the session's files, MQTT topics are case-sensitive.
string Ecce::sessionHost()
{
  const char* host = getenv("ECCE_HOST");
  if (!host || !*host) host = getenv("HOST");
#ifdef _WIN32
  if (!host || !*host) host = getenv("COMPUTERNAME");
#endif
  if (host && *host) return host;
  char buf[256];
  if (gethostname(buf, sizeof(buf) - 1) != 0) return "localhost";
  buf[sizeof(buf) - 1] = '\0';
  return buf;
}

// tr -c 'A-Za-z0-9._-' '_' in the C locale, byte by byte.
static string sessionSanitize(string s)
{
  for (size_t i = 0; i < s.size(); i++) {
    unsigned char ch = s[i];
    bool keep = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
                (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' ||
                ch == '-';
    if (!keep) s[i] = '_';
  }
  return s;
}

string Ecce::sessionKeyFor(const string& id)
{
  if (!validSessionId(id)) return "";
  return sessionSanitize(sessionHost() + "_" + id);
}

string Ecce::sessionKey()
{
  return sessionKeyFor(sessionId());
}

string Ecce::sessionPointerFile()
{
  const char* home = getenv("ECCE_REALUSERHOME");
  if (!home || !*home) return "";
  return string(home) + "/.ECCE/session_" + sessionSanitize(sessionHost());
}

string Ecce::newSessionId()
{
  std::random_device rd;
  static const char hex[] = "0123456789abcdef";
  string id;
  for (int i = 0; i < 2; i++) {          // 2 x 32 bits = 16 hex digits
    uint32_t word = rd();
    for (int j = 0; j < 4; j++) {
      id += hex[(word >> (8 * j + 4)) & 0xf];
      id += hex[(word >> (8 * j)) & 0xf];
    }
  }
  return id;
}

#ifdef _WIN32
static void setIfUnset(const char* name, const string& value)
{
  if (!getenv(name) && !value.empty()) _putenv_s(name, value.c_str());
}

static string slashes(string p)
{
  for (size_t i = 0; i < p.size(); i++) if (p[i] == '\\') p[i] = '/';
  return p;
}

static bool fileExists(const string& p)
{
  return std::ifstream(p.c_str()).good();
}
#endif

void Ecce::commandEnvironment()
{
#ifdef _WIN32
  const char* up = getenv("USERPROFILE");
  const string uh = up ? slashes(up) : "";
  setIfUnset("ECCE_REALUSERHOME", uh);
  // The programs live in <ECCE_HOME>/bin.
  char exe[4096];
  DWORD n = GetModuleFileNameA(NULL, exe, sizeof(exe));
  if (n > 0 && n < sizeof(exe)) {
    string bin = slashes(string(exe, n));
    bin = bin.substr(0, bin.rfind('/'));
    size_t cut = bin.rfind('/');
    if (cut != string::npos) setIfUnset("ECCE_HOME", bin.substr(0, cut));
  }
  // ecce.cmd's choice of local data folder or data server, in its order.
  if (getenv("ECCE_LOCAL_DATA")) return;
  const char* home = getenv("ECCE_HOME");
  bool server = getenv("ECCE_REMOTE_SERVER") ||
    (home && fileExists(string(home) + "/siteconfig/RemoteServer/DataServers"));
  if (!server && !uh.empty() &&
      fileExists(uh + "/.ECCE/RemoteServer/DataServers")) {
    server = true;
    setIfUnset("ECCE_REMOTE_DIR", uh + "/.ECCE/RemoteServer");
  }
  if (server) setIfUnset("ECCE_REMOTE_SERVER", "1");
  else setIfUnset("ECCE_LOCAL_DATA", slashes(LocalData::prefFolder()));
#else
  // The installed wrappers set everything else.
  const char* h = getenv("HOME");
  if (!getenv("ECCE_REALUSERHOME") && h) setenv("ECCE_REALUSERHOME", h, 0);
#endif
}

const char* Ecce::realUserHome(void)
{
  static const char* userHome = getenv("ECCE_REALUSERHOME");
  if (userHome == (const char*)0) {
#ifdef _WIN32
    userHome = getenv("USERPROFILE");
#else
    userHome = getenv("HOME");
#endif
  }
  EE_RT_ASSERT(userHome !=  (const char*)0, EE_FATAL,
	       "You Must Define ECCE_REALUSERHOME");
  return userHome;
}
const char* Ecce::ecceHome(void)
{
  static const char* ecceHome = getenv(Ecce::ecceHomeVar);
  EE_RT_ASSERT(ecceHome !=  (const char*)0, EE_FATAL,
	       string("You Must Define ") + Ecce::ecceHomeVar);
  return ecceHome;
}
const char* Ecce::realUserPrefPath(void)
{
  static string result;

  // Initailize this way for g++
  if (result.empty()) {
    result = Ecce::realUserHome();
    result += "/.ECCE/";
  }
  return result.c_str();
}
static bool isDir(const string& path)
{
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static string s_machineProfileDirectory;

void Ecce::setMachineProfileDirectory(const string& directory)
{
  s_machineProfileDirectory = directory;
  while (s_machineProfileDirectory.size() > 1 &&
         s_machineProfileDirectory[s_machineProfileDirectory.size() - 1] == '/')
    s_machineProfileDirectory.erase(s_machineProfileDirectory.size() - 1);
  if (!s_machineProfileDirectory.empty()) s_machineProfileDirectory += "/";
#ifndef _WIN32
  if (s_machineProfileDirectory.empty()) unsetenv("ECCE_MACHINE_PROFILE_DIR");
  else setenv("ECCE_MACHINE_PROFILE_DIR", s_machineProfileDirectory.c_str(), 1);
#endif
}

string Ecce::machineProfileDirectory()
{
  return s_machineProfileDirectory;
}

string Ecce::siteCacheKey()
{
  if (!getenv("ECCE_REMOTE_SERVER"))
    return "";
  std::ifstream in((remoteServerDir() + "/DataServers").c_str());
  string text((std::istreambuf_iterator<char>(in)),
              std::istreambuf_iterator<char>());
  // The file's own explanation, in a comment, has a <Url> too.
  string::size_type c;
  while ((c = text.find("<!--")) != string::npos) {
    string::size_type e = text.find("-->", c);
    text.erase(c, e == string::npos ? string::npos : e + 3 - c);
  }
  string url;
  string::size_type u = text.find("<Url>");
  if (u != string::npos)
    url = text.substr(u + 5, text.find("</Url>", u) - u - 5);
  string::size_type s = url.find("://");
  if (s != string::npos) url = url.substr(s + 3);
  url = url.substr(0, url.find('/'));
  string key;
  for (size_t i = 0; i < url.size(); i++) {
    char c = url[i];
    bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_';
    key += ok ? c : '_';
  }
  return key;
}

// The caches the fetch code (#192) writes; absent until it has run.
static string serverCacheDir(const string& what)
{
  string key = Ecce::siteCacheKey();
  if (key.empty()) return "";
  string dir = string(Ecce::realUserPrefPath()) + "server/" + key + "/" + what;
  return isDir(dir) ? dir + "/" : "";
}

// The address a Machines file gives for a machine, "" if it lists none.  Kept
// per file while it is unchanged: RefMachine::config() asks at every click.
static string listedAddress(const string& file, const string& machine)
{
  struct Table { long long time, nsec, size; std::map<string,string> hosts; };
  static std::map<string,Table> tables;
  static std::mutex lock;
  std::lock_guard<std::mutex> guard(lock);
  struct stat st;
  if (stat(file.c_str(), &st) != 0) { tables.erase(file); return ""; }
#ifdef __linux__
  const long long nsec = st.st_mtim.tv_nsec;
#else
  const long long nsec = 0;
#endif
  auto it = tables.find(file);
  if (it == tables.end() || it->second.time != (long long)st.st_mtime ||
      it->second.nsec != nsec || it->second.size != (long long)st.st_size) {
    Table t = {(long long)st.st_mtime, nsec, (long long)st.st_size, {}};
    std::ifstream in(file.c_str());
    string line;
    while (std::getline(in, line)) {
      string::size_type tab = line.find('\t');
      if (line.empty() || line[0] == '#' || tab == string::npos) continue;
      string::size_type b = line.find_first_not_of('\t', tab);
      if (b == string::npos) continue;
      string host = line.substr(b, line.find_first_of("\t\r", b) - b);
      for (char& c : host) c = (char)tolower((unsigned char)c);
      t.hosts.insert(std::make_pair(line.substr(0, tab), host));
    }
    it = tables.insert_or_assign(file, t).first;
  }
  auto host = it->second.hosts.find(machine);
  return host == it->second.hosts.end() ? "" : host->second;
}

bool Ecce::serverSiteApplies(const string& machine)
{
  if (machine == "localhost") return false;
  string theirs, own;
  for (const SiteLayer& l : siteConfigLayers()) {
    if (l.user) {
      if (own.empty()) own = listedAddress(l.dir + "MyMachines", machine);
    } else if (l.fromServer) {
      theirs = listedAddress(l.dir + "Machines", machine);
    }
  }
  return !theirs.empty() && (own.empty() || own == theirs);
}

std::vector<Ecce::SiteLayer> Ecce::siteConfigLayers(const string& machine)
{
  std::vector<SiteLayer> layers;
  if (s_machineProfileDirectory.empty()) {
    const char *profile = getenv("ECCE_MACHINE_PROFILE_DIR");
    if (profile && *profile) s_machineProfileDirectory = profile;
  }
  string userDir, siteDir;
  if (machine != "localhost" && !Ecce::siteCacheKey().empty()) {
    // serverUser() insists on ECCE_REALUSER, which a bare tool may lack
    if (getenv("ECCE_SERVER_LOGIN") || getenv(Ecce::realUserVar))
      userDir = serverCacheDir(string("user-") + Ecce::serverUser());
    siteDir = serverCacheDir("site");
  }
  SiteLayer l;
  l.user = true;
  l.fromServer = !userDir.empty();
  l.dir = l.fromServer ? userDir : string(Ecce::realUserPrefPath());
  if (!s_machineProfileDirectory.empty()) {
    SiteLayer profile;
    profile.user = true;
    profile.fromServer = false;
    profile.dir = s_machineProfileDirectory;
    layers.push_back(profile);
  }
  layers.push_back(l);
  if (!siteDir.empty() && (machine.empty() || serverSiteApplies(machine))) {
    l.dir = siteDir; l.user = false; l.fromServer = true;
    layers.push_back(l);
  }
  l.dir = string(Ecce::ecceHome()) + "/siteconfig/";
  l.user = false; l.fromServer = false;
  layers.push_back(l);
  return layers;
}

string Ecce::siteConfigFile(const string& name, const string& machine)
{
  std::vector<SiteLayer> layers = siteConfigLayers(machine);
  for (size_t i = 0; i < layers.size(); i++) {
    if (layers[i].user) continue;
    string path = layers[i].dir + name;
    if (access(path.c_str(), F_OK) == 0) return path;
  }
  return "";
}

string Ecce::siteConfigDirs(const string& machine)
{
  std::vector<SiteLayer> layers = siteConfigLayers(machine);
  string dirs;
#ifdef _WIN32
  const char *sep = ";";   // "C:/..." has a colon of its own
#else
  const char *sep = ":";
#endif
  for (size_t i = 0; i < layers.size(); i++) {
    if (i) dirs += sep;
    dirs += layers[i].dir;
  }
  return dirs;
}

string Ecce::userRegistrationDir()
{
  return siteConfigLayers()[0].dir;
}

#ifdef ECCE_CODE_PACKS
// The pack version in a manifest.json as numbers, "1.10.0" -> {1, 10}: the
// same order as version_key in scripts/ecce_codefiles.py. Empty when there is
// none. Only the outermost object counts; its lists may have keys of that name.
static std::vector<int> packVersion(const string& manifest)
{
  std::ifstream in(manifest.c_str());
  const string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  string key, last, value;
  int depth = 0;
  for (size_t i = 0; i < text.size() && value.empty(); i++) {
    const char c = text[i];
    if (c == '{' || c == '[') depth++;
    else if (c == '}' || c == ']') depth--;
    else if (c == ':') key = last;
    else if (c == ',') key.clear();
    else if (c == '"') {
      last.clear();
      for (i++; i < text.size() && text[i] != '"'; i++) {
        if (text[i] == '\\') i++;
        if (i < text.size()) last += text[i];
      }
      if (depth == 1 && key == "version") value = last;
    }
  }
  std::vector<int> numbers;
  value = value.substr(0, value.find('-'));
  for (size_t at = 0; !value.empty() && at != string::npos; ) {
    numbers.push_back(atoi(value.c_str() + at));
    at = value.find('.', at);
    if (at != string::npos) at++;
  }
  while (numbers.size() > 1 && numbers.back() == 0) numbers.pop_back();
  return numbers;
}

// Folders of the packs in use: user layer, system layer (ecce-pack's layout:
// <layer>/<name>/manifest.json), then the packs that come with ECCE. Of a pack
// that comes with ECCE only one copy is used, the user's or the system's if it
// is newer: an old download must not outlive an update of ECCE.
static std::vector<string> packRoots()
{
  namespace fs = ecce::fs;
  std::vector<string> layers;
  string own = string(Ecce::ecceHome()) + "/data/client/packs";
#ifdef _WIN32
  const char sep = ';';
#else
  const char sep = ':';
#endif
  if (const char* env = getenv("ECCE_PACK_DIRS")) {
    string rest(env);
    size_t at;
    std::vector<string> given;
    while (!rest.empty() && given.size() < 3) {
      at = rest.find(sep);
      string one = rest.substr(0, at);
      if (!one.empty()) given.push_back(one);
      rest = at == string::npos ? string() : rest.substr(at + 1);
    }
    if (given.size() == 3) {        // a test of a missing pack
      own = given.back();
      given.pop_back();
    }
    layers = given;
  } else {
    const char* home = getenv("HOME");
#if defined(_WIN32)
    const char* local = getenv("LOCALAPPDATA");
    const char* common = getenv("ProgramData");
    if (local) layers.push_back(string(local) + "/ECCE/packs");
    layers.push_back(string(common ? common : "C:/ProgramData") + "/ECCE/packs");
#elif defined(__APPLE__)
    if (home) layers.push_back(string(home) + "/Library/Application Support/ECCE/packs");
    layers.push_back("/Library/Application Support/ECCE/packs");
#else
    const char* xdg = getenv("XDG_DATA_HOME");
    if (xdg && *xdg) layers.push_back(string(xdg) + "/ecce/packs");
    else if (home) layers.push_back(string(home) + "/.local/share/ecce/packs");
    layers.push_back("/opt/ecce/packs");
#endif
  }
  layers.push_back(own);
  std::vector<string> roots;
  for (const string& layer : layers) {
    std::error_code ec;
    std::vector<string> found;
    for (fs::directory_iterator it(layer, ec), end; !ec && it != end; it.increment(ec)) {
      string name = it->path().filename().string();
      if (name[0] != '.' && fs::is_regular_file(it->path() / "manifest.json", ec))
        found.push_back(it->path().string());
    }
    std::sort(found.begin(), found.end());
    if (&layer != &layers.back()) {
      roots.insert(roots.end(), found.begin(), found.end());
      continue;
    }
    for (const string& mine : found) {
      const string name = fs::path(mine).filename().string();
      const std::vector<int> version = packVersion(mine + "/manifest.json");
      bool newer = false;
      for (size_t i = 0; i < roots.size(); ) {
        if (fs::path(roots[i]).filename().string() != name) { i++; continue; }
        if (packVersion(roots[i] + "/manifest.json") > version) { newer = true; i++; }
        else roots.erase(roots.begin() + i);
      }
      if (!newer) roots.push_back(mine);
    }
  }
  return roots;
}
#endif

static const char* codePartName(Ecce::CodePart part)
{
  switch (part) {
    case Ecce::CodeCap:     return "cap";
    case Ecce::CodeCodereg: return "codereg";
    case Ecce::CodeParsers: return "parsers";
    case Ecce::CodePixmaps: return "pixmaps";
    case Ecce::CodeHelp:    return "help";
    case Ecce::CodeProperties: return "properties";
    case Ecce::CodeExamples: return "examples";
    default:                return "verify";
  }
}

static string builtinCodeDir(Ecce::CodePart part)
{
  switch (part) {
    case Ecce::CodeCap:     return string(Ecce::ecceDataPath()) + "/client/cap";
    case Ecce::CodeCodereg: return string(Ecce::ecceHome()) + "/scripts/codereg";
    case Ecce::CodeParsers: return string(Ecce::ecceHome()) + "/scripts/parsers";
    case Ecce::CodePixmaps: return string(Ecce::ecceDataPath()) + "/client/pixmaps";
    case Ecce::CodeHelp:    return string(Ecce::ecceHome()) + "/doc/help";
    case Ecce::CodeProperties: return string(Ecce::ecceDataPath()) + "/client/config";
    case Ecce::CodeExamples: return string(Ecce::ecceHome()) + "/data/client/examples";
    default:                return string(Ecce::ecceDataPath()) + "/client/config/verify";
  }
}

#ifdef ECCE_CODE_PACKS
// Scripts of a pack import sibling modules of the install (templates.py,
// ai_common.py, ...): children of this process get the pack folders on
// PYTHONPATH. (The Windows client's Python ignores it; there sitecustomize.py
// of packaging/windows/bundle-tools.ps1 does the same.)
static std::vector<string> packRootsWithEnvironment()
{
  std::vector<string> roots = packRoots();
  const char* sep =
#ifdef _WIN32
      ";";
#else
      ":";
#endif
  string python;
  for (const string& root : roots)
    for (const char* part : { "parsers", "codereg" })
      python += root + "/" + part + sep;
  if (!python.empty()) {
    for (const char* part : { "scripts/parsers", "scripts/codereg" })
      python += string(Ecce::ecceHome()) + "/" + part + sep;
    const char* old = getenv("PYTHONPATH");
    if (old && *old) python += old; else python.erase(python.size() - 1);
    setenv("PYTHONPATH", python.c_str(), 1);
  }
  return roots;
}
#endif

std::vector<string> Ecce::codePartDirs(CodePart part)
{
  std::vector<string> dirs;
#ifdef ECCE_CODE_PACKS
  static const std::vector<string> roots = packRootsWithEnvironment();
  for (const string& root : roots) {
    std::error_code ec;
    string dir = root + "/" + codePartName(part);
    if (ecce::fs::is_directory(dir, ec)) dirs.push_back(dir);
  }
#endif
  dirs.push_back(builtinCodeDir(part));
  return dirs;
}

static bool sameContent(const string& a, const string& b)
{
  std::ifstream x(a.c_str(), std::ios::binary), y(b.c_str(), std::ios::binary);
  return x && y && std::equal(std::istreambuf_iterator<char>(x), std::istreambuf_iterator<char>(),
                              std::istreambuf_iterator<char>(y), std::istreambuf_iterator<char>());
}

string Ecce::codeFile(CodePart part, const string& name)
{
  std::vector<string> dirs = codePartDirs(part);
  for (size_t i = 0; i + 1 < dirs.size(); i++) {   // the last is the built-in one
    string path = dirs[i] + "/" + name;
    struct stat st;
    if (stat(path.c_str(), &st) != 0) continue;
    // A site that changed a code's file in the install, as before packs,
    // would otherwise look in vain for why it has no effect.  An unchanged
    // copy is no news.
    const string hidden = dirs.back() + "/" + name;
    static std::set<string> told;
    if (stat(hidden.c_str(), &st) == 0 && told.insert(hidden).second && !sameContent(hidden, path))
      std::cerr << "ECCE: " << hidden << " is not used: the code pack has "
                << path << std::endl;
    return path;
  }
  return dirs.back() + "/" + name;
}

std::vector<string> Ecce::codeFragments()
{
  std::vector<string> files;
#ifdef ECCE_CODE_PACKS
  namespace fs = ecce::fs;
  static const std::vector<string> roots = packRoots();
  for (const string& root : roots) {
    std::error_code ec;
    std::vector<string> found;
    for (fs::directory_iterator it(root + "/config", ec), end; !ec && it != end; it.increment(ec))
      if (it->path().extension() == ".xml") found.push_back(it->path().string());
    std::sort(found.begin(), found.end());
    files.insert(files.end(), found.begin(), found.end());
  }
  // Last: the stand-in blocks of packaged codes, so old calculations stay
  // calculations without the pack; a block an installed pack gave wins.
  std::error_code ec;
  std::vector<string> standIns;
  for (fs::directory_iterator it(string(ecceDataPath()) + "/client/config/missing-packs", ec), end;
       !ec && it != end; it.increment(ec))
    if (it->path().extension() == ".xml") standIns.push_back(it->path().string());
  std::sort(standIns.begin(), standIns.end());
  files.insert(files.end(), standIns.begin(), standIns.end());
#else
  // A build without packs has the codes' files built in and their
  // registrations here (CMakeLists.txt, ECCE_CODE_PACKS OFF).
  std::error_code ec;
  std::vector<string> builtIn;
  for (ecce::fs::directory_iterator it(string(ecceDataPath()) + "/client/config/codes", ec), end;
       !ec && it != end; it.increment(ec))
    if (it->path().extension() == ".xml") builtIn.push_back(it->path().string());
  std::sort(builtIn.begin(), builtIn.end());
  files.insert(files.end(), builtIn.begin(), builtIn.end());
#endif
  return files;
}

const char* Ecce::ecceDataPath(void)
{
  static const char* environment = getenv(Ecce::ecceDataPathVar);
  static string defaultDataPath;
  
  // Initailize this way for g++
  if (defaultDataPath.empty()) {
   defaultDataPath = Ecce::ecceHome();
   defaultDataPath += "/data";
  }

  if (environment != (const char*)0) {
    return environment;
  } else {
    return defaultDataPath.c_str();
  }
}
const char* Ecce::ecceDataLoadPath(void)
{
  static string result;

  // Initailize this way for g++
  if (result.empty()) {
    result = Ecce::ecceDataPath();
    result += "/admin/refload";
  }
  return result.c_str();
}
const char* Ecce::ecceDataPrefPath(void)
{
  static string result;
  // Initailize this way for g++
  if (result.empty()) {
    result = Ecce::ecceDataPath();
    result +=  "/client/config";
  }
  return result.c_str();
}

const char* Ecce::ecceDataGBSPath(void)
{
  static string result;
  // Initailize this way for g++
  if (result.empty()) {
    result = Ecce::ecceDataPath();
    result +=  "/admin/basissets";
  }
  return result.c_str();
}

const char* Ecce::ecceDataControllersPath(void)
{
  static string result;
  // Initailize this way for g++
  if (result.empty()) {
    result = Ecce::ecceHome();
    result +=  "/scripts/parsers";
  }
  return result.c_str();
}

//  The helper programs in bin (autosym, passdialog, eccejobmaster, ...)
//  are not on the user's PATH, and the applications no longer run with
//  their working directory set to the bin directory.  Every historical
//  "./<name>" invocation of one therefore found nothing, and each of
//  them failed silently in its own way (GitHub #134).
//
//  Falls back to the bare name rather than asserting, so a developer
//  with the helpers on PATH still works and an unset ECCE_HOME degrades
//  to the old behavior instead of taking the application down.
bool Ecce::ecceAutoAccounts(void)
{
  string path;
  if (getenv("ECCE_REMOTE_SERVER")) {
    path = remoteServerDir() + "/site_runtime";
  } else {
    path = "$ECCE_HOME/siteconfig/site_runtime";
  }
  SFile file(path);
  KeyValueReader reader(file.path(true));
  reader.setSeparator(' ');

  string key, value;
  while (reader.getpair(key, value) && key!="ECCE_AUTO_ACCOUNTS");
  bool status = key == "ECCE_AUTO_ACCOUNTS" &&
                       (value == "yes" || value == "Yes" || value == "YES" ||
                        value == "true" || value == "True" || value == "TRUE");

  return status;
}

// True when site_runtime has "<key> yes|true".
static bool siteFlag(const char *wanted)
{
  string path;
  if (getenv("ECCE_REMOTE_SERVER")) {
    path = remoteServerDir() + "/site_runtime";
  } else {
    path = "$ECCE_HOME/siteconfig/site_runtime";
  }
  SFile file(path);
  KeyValueReader reader(file.path(true));
  reader.setSeparator(' ');

  string key, value;
  while (reader.getpair(key, value) && key != wanted);
  return key == wanted &&
         (value == "yes" || value == "Yes" || value == "YES" ||
          value == "true" || value == "True" || value == "TRUE");
}

bool Ecce::ecceNoUpdateCheck(void)
{
  return siteFlag("ECCE_NO_UPDATE_CHECK");
}

bool Ecce::ecceHideMoDiagram(void)
{
  return siteFlag("ECCE_HIDE_MO_DIAGRAM");
}

bool Ecce::ecceStoreTrajectories(void)
{
  string path;
  if (getenv("ECCE_REMOTE_SERVER")) {
    path = remoteServerDir() + "/site_runtime";
  } else {
    path = "$ECCE_HOME/siteconfig/site_runtime";
  }
  SFile file(path);
  KeyValueReader reader(file.path(true));
  reader.setSeparator(' ');

  string key, value;
  while (reader.getpair(key, value) && key!="ECCE_STORE_TRAJECTORIES");
  bool status = key == "ECCE_STORE_TRAJECTORIES" && 
                       (value == "yes" || value == "Yes" || value == "YES" ||
                        value == "true" || value == "True" || value == "TRUE");

  return status;
}

//////////////////////////////////////////////////////////////////////////////
//
//  These are so confusing - Here's examples using my trees:
//
//  ECCE_HOME = /files/ecceDir
//  ECCE_DATA = /files/ecceDir/data ($ECCE_HOME/data)
//
//////////////////////////////////////////////////////////////////////////////
const char* Ecce::realUserVar = "ECCE_REALUSER";
const char* Ecce::ecceDataPathVar = "ECCE_DATA";
const char* Ecce::ecceHomeVar = "ECCE_HOME";



// ---------- Hidden Constructors ------------
///////////////////////////////////////////////////////////////////////////////
//  Description
//    Hidden constructors to prevent uninitialized Ecce objects.
///////////////////////////////////////////////////////////////////////////////
Ecce::Ecce(void)
{ }
Ecce::Ecce(const Ecce&)
{ }
 

