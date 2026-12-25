// Help > Report a Problem... (#1100): the masking, and collect() itself
// without ecce-diagnose (no window is needed then). It must give an archive,
// or a reason and no empty folder; and no secret in either.
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#ifndef _WIN32
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <wx/app.h>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/init.h>
#include <wx/stopwatch.h>
#include <wx/utils.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>

#include "util/SecretMask.H"
#include "wxgui/ewxReportProblem.H"

using std::string;

static int failures = 0;

static void check(bool ok, const string& what)
{
  printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}

static void masks(const string& in, const string& want)
{
  const string got = SecretMask::mask(in);
  check(got == want, want + (got == want ? "" : "   got: " + got));
}

static string expand(string s)
{
  for (const auto& code : {std::make_pair("<TAB>", "\t"),
                           std::make_pair("<LF>", "\n")})
    for (size_t at; (at = s.find(code.first)) != string::npos;)
      s.replace(at, string(code.first).size(), code.second);
  return s;
}

// The table that mask() of ecce-diagnose is tested with as well
static void masking()
{
  std::ifstream table(MASKING_TABLE);
  string line;
  int count = 0;
  while (std::getline(table, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    count++;
    const size_t arrow = line.find(" ==> ");
    const string in = expand(line.substr(0, arrow));
    masks(in, arrow == string::npos ? in : expand(line.substr(arrow + 5)));
  }
  check(count > 80, std::to_string(count) + " lines in the table");
  masks("", "");
  masks("a\n\nb\n", "a\n\nb\n");
  masks("caf\xe9 password=abc\r\n", "caf\xe9 password=<masked>\n");
}

static void put(const wxString& path, const string& text)
{
  wxFFile(path, "wb").Write(text.data(), text.size());
}

static string get(const wxString& path)
{
  wxFFile f(path, "rb");
  string text(f.IsOpened() ? f.Length() : 0, ' ');
  if (!text.empty()) f.Read(&text[0], text.size());
  return text;
}

static wxString newFolder(const wxString& root, const char* name)
{
  const wxString dir = root + wxFILE_SEP_PATH + name;
  wxFileName::Mkdir(dir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  return dir;
}

static bool maskFolder(const wxString& dir, wxArrayString& leftOut)
{
  wxString unmasked;
  wxStopWatch watch;
  const bool good = ewxReportProblem::maskFiles(dir, leftOut, unmasked);
  printf("      %s: %ld ms\n", (const char*)dir.utf8_str(), watch.Time());
  check(good == unmasked.empty(), "the file in the way is named");
  return good;
}

static void bigFiles(const wxString& root, bool large)
{
  const wxString dir = newFolder(root, "big"), one = dir + "/line.log",
                 log = dir + "/long.log";
  string text;
  while (text.size() < 50u << 20)
    text += "{\"at\":\"http://joe:planted@host/\",\"id\":\"sk-planted01\"},";
  put(one, text);
  if (large) {
    text.clear();
    while (text.size() < 1u << 20)
      text += "12:30:01 step 12 energy -76.02 author key bindings\n"
              "run --db-password planted --cores 4\n";
    wxFFile f(log, "wb");
    for (int i = 0; i < 200; i++) f.Write(text.data(), text.size());
  }
  wxStopWatch watch;
  wxArrayString leftOut;
  check(maskFolder(dir, leftOut) && leftOut.empty(), "big files are masked");
  check(watch.Time() < (large ? 30000 : 10000), "within seconds");
  check(get(one).find("planted") == string::npos &&
        get(one).size() > 10u << 20, "the long line without its secrets");
  if (large) check(get(log).find("planted") == string::npos, "the long log");
  wxFileName::Rmdir(dir, wxPATH_RMDIR_RECURSIVE);
}

static wxArrayString made(const wxString& home, int flags)
{
  wxArrayString found;
  wxDir dir(home);
  wxString name;
  for (bool ok = dir.GetFirst(&name, "ecce-bug-*", flags); ok;
       ok = dir.GetNext(&name))
    found.Add(home + wxFILE_SEP_PATH + name);
  return found;
}

static wxString newHome(const wxString& root, const char* name)
{
  const wxString home = root + wxFILE_SEP_PATH + name;
  wxFileName::Mkdir(home + wxFILE_SEP_PATH + ".ECCE", wxS_DIR_DEFAULT,
                    wxPATH_MKDIR_FULL);
  // quoted in version.txt on every system; a log on Windows
  for (const char* file : {"gl-renderer", "test.log"})
    wxFFile(home + wxFILE_SEP_PATH + ".ECCE" + wxFILE_SEP_PATH + file, "wb")
      .Write(wxString("renderer Test password=planted-secret\n"));
  wxSetEnv("ECCE_REALUSERHOME", home);
  return home;
}

static void archive(const wxString& root)
{
  const wxString home = newHome(root, "good");
  wxString error;
  const wxString path = ewxReportProblem::collect(error);
  check(!path.empty() && wxFileExists(path), "an archive is made");
  wxFFileInputStream in(path);
  wxZipInputStream zip(in);
  string text;
  bool version = false;
  while (wxZipEntry* entry = zip.GetNextEntry()) {
    version = version || entry->GetName().EndsWith("version.txt");
    char buf[4096];
    while (zip.Read(buf, sizeof buf).LastRead() > 0)
      text.append(buf, zip.LastRead());
    delete entry;
  }
  check(version, "with version.txt");
  check(text.find("ECCE ") != string::npos &&
        text.find("renderer Test") != string::npos, "that says what it should");
  check(text.find("planted-secret") == string::npos, "and holds no password");
}

#ifndef _WIN32
// No file can grow: what a full disk does to every write.
static void fullDisk(const wxString& root)
{
  const wxString home = newHome(root, "full");
  signal(SIGXFSZ, SIG_IGN);
  struct rlimit before, none;
  getrlimit(RLIMIT_FSIZE, &before);
  none = before;
  none.rlim_cur = 0;
  // The result lines may go to a file as well
  fflush(stdout);
  setrlimit(RLIMIT_FSIZE, &none);
  wxString error;
  const wxString path = ewxReportProblem::collect(error);
  setrlimit(RLIMIT_FSIZE, &before);
  clearerr(stderr);
  check(path.empty() && error.Contains("cannot be written: ") &&
        !error.Contains("unknown reason"),
        "full disk: a reason: " + string(error.utf8_str()));
  check(made(home, wxDIR_DIRS).empty(), "full disk: no empty folder left");
  check(made(home, wxDIR_FILES).empty(), "full disk: no broken archive left");
}

static void lockedFiles(const wxString& root)
{
  const wxString dir = newFolder(root, "files"), file = dir + "/crash.ips",
                 other = dir + "/unreadable";
  put(file, "stack\npassword=planted\n");
  chmod(file.utf8_str(), 0444);
  wxArrayString leftOut;
  check(maskFolder(dir, leftOut) && leftOut.empty() &&
        get(file) == "stack\npassword=<masked>\n",
        "a read-only file is masked, not lost");
  if (geteuid() == 0) return;
  put(other, "password=planted\n");
  chmod(other.utf8_str(), 0);
  check(maskFolder(dir, leftOut) && leftOut.size() == 1 &&
        leftOut[0] == "unreadable" && !wxFileExists(other) &&
        wxFileExists(file), "an unreadable file is taken out and named");
  chmod(dir.utf8_str(), 0500);
  check(!maskFolder(dir, leftOut), "no archive when a file cannot go");
  chmod(dir.utf8_str(), 0700);
}

// After its time limit: a group in which one ignores SIGTERM
static void stopped()
{
  int ready[2];
  if (pipe(ready) != 0) return;
  const pid_t pid = fork();
  if (pid == 0) {
    setpgid(0, 0);
    if (fork() == 0) signal(SIGTERM, SIG_IGN);
    if (write(ready[1], "x", 1) != 1) _exit(1);
    for (;;) pause();
  }
  char c;
  if (read(ready[0], &c, 1) != 1 || read(ready[0], &c, 1) != 1) return;
  const bool gone = ewxReportProblem::endProcessGroup(
    pid, 500, [pid]() { waitpid(pid, nullptr, WNOHANG); });
  check(gone && kill(-pid, 0) != 0, "nothing of a stopped program is left");
}

static void lockedHome(const wxString& root)
{
  if (geteuid() == 0) return;   // root may write anywhere
  const wxString home = newHome(root, "locked");
  chmod(home.utf8_str(), 0500);
  wxString error;
  const wxString path = ewxReportProblem::collect(error);
  chmod(home.utf8_str(), 0700);
  check(path.empty() && error.Contains(home) &&
        error.Contains("cannot be created: "),
        "home that cannot be written: " + string(error.utf8_str()));
}
#endif

// --large: also a log of 200 MB
int main(int argc, char** argv)
{
  wxInitializer init;
  if (!init.IsOk()) return 2;
  masking();
  const wxString root = wxFileName::CreateTempFileName("eccereport");
  wxRemoveFile(root);
  wxFileName::Mkdir(root);
  wxSetEnv("ECCE_HOME", root);   // no ecce-diagnose there
  archive(root);
  bigFiles(root, argc > 1 && string(argv[1]) == "--large");
#ifndef _WIN32
  lockedFiles(root);
  stopped();
  fullDisk(root);
  lockedHome(root);
#endif
  wxFileName::Rmdir(root, wxPATH_RMDIR_RECURSIVE);
  return failures ? 1 : 0;
}
