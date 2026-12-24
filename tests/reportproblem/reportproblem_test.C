// Help > Report a Problem... (#1100): the masking, and collect() itself
// without ecce-diagnose (no window is needed then). It must give an archive,
// or a reason and no empty folder; and no secret in either.
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#ifndef _WIN32
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <wx/app.h>
#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/init.h>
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

static void masking()
{
  masks("MY_TOKEN=abc", "MY_TOKEN=<masked>");
  masks("db_pwd : abc def", "db_pwd : <masked>");
  masks("{\"password\": \"abc\"}", "{\"password\": <masked>");
  masks("Authorization: Basic abc", "Authorization: <masked>");
  masks("API-Key=abc", "API-Key=<masked>");
  masks("see http://joe:p@ss@host:80/x", "see http://joe:<masked>@host:80/x");
  masks("run --password abc --cores 4", "run --password <masked> --cores 4");
  masks("run --token 'a b' -v", "run --token <masked> -v");
  masks("password abc", "password <masked>");
  masks("sent bearer abc.def now", "sent bearer <masked> now");
  masks("with ghp_0123456789abc.", "with <masked>");
  masks("a\n-----BEGIN RSA PRIVATE KEY-----\nabc\n-----END RSA PRIVATE KEY-----"
        "\nb", "a\n<masked>\n<masked>\n<masked>\nb");
  masks("log line\nabcd\n-----END PRIVATE KEY-----\nb",
        "log line\n<masked>\n<masked>\nb");
  // and what a report is read for stays
  for (const char* kept : {"PWD=/home/joe", "http://host:8096/Ecce/users/joe",
                           "12:30:01 job started", "disk-0123456789 mounted",
                           "Permission denied (publickey,password).",
                           "password", "", "a\n\nb\n"})
    masks(kept, kept);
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

int main()
{
  wxInitializer init;
  if (!init.IsOk()) return 2;
  masking();
  const wxString root = wxFileName::CreateTempFileName("eccereport");
  wxRemoveFile(root);
  wxFileName::Mkdir(root);
  wxSetEnv("ECCE_HOME", root);   // no ecce-diagnose there
  archive(root);
#ifndef _WIN32
  fullDisk(root);
  lockedHome(root);
#endif
  wxFileName::Rmdir(root, wxPATH_RMDIR_RECURSIVE);
  return failures ? 1 : 0;
}
