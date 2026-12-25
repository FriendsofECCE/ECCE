#include "wx/wxprec.h"
#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <exception>
#ifndef __WXMSW__
#include <csignal>
#endif

#include <wx/dir.h>
#include <wx/ffile.h>
#include <wx/filename.h>
#include <wx/log.h>
#include <wx/process.h>
#include <wx/progdlg.h>
#include <wx/stopwatch.h>
#include <wx/utils.h>
#include <wx/wfstream.h>
#include <wx/zipstrm.h>

#include "util/Ecce.H"
#include "util/GLPath.H"
#include "util/SecretMask.H"
#include "wxgui/ewxExecute.H"
#include "wxgui/ewxReportProblem.H"

namespace {

const char *ISSUE_URL = "https://github.com/FriendsofECCE/ECCE/issues/new";

wxString userHome()
{
  wxString home;
  if (wxGetEnv("ECCE_REALUSERHOME", &home) && !home.empty()) return home;
  return wxFileName::GetHomeDir();
}

void step(const wxString& what)
{
  fprintf(stderr, "Report a Problem: %s\n", (const char *)what.utf8_str());
  fflush(stderr);
}

wxString reason(int err)
{
  return err ? wxString(strerror(err), wxConvLocal) : wxString("unknown reason");
}

// Closing is part of it: on a full disk only that fails. On failure errno
// says why; the callers tell the user, so wx's own messages are off.
bool writeBytes(const wxString& path, const char *data, size_t length)
{
  wxLogNull quiet;
  errno = 0;
  wxFFile f(path, "wb");
  if (!f.IsOpened()) return false;
  const bool written = f.Write(data, length) == length && f.Flush();
  const int err = errno;
  const bool closed = f.Close();
  if (!written) errno = err;
  return written && closed;
}

bool writeText(const wxString& path, const wxString& text)
{
  const wxScopedCharBuffer u = text.utf8_str();
  return writeBytes(path, u.data(), u.length());
}

// Masked into a new file that takes the old one's place: that works for a
// read-only file too, and a program still writing to the old one no longer
// reaches the archive. False: the unmasked file is still there.
bool maskFile(const wxString& path, bool& leftOut)
{
  wxLogNull quiet;
  const wxString masked = path + ".masked";
  bool good = false;
  try {
    wxFFile in(path, "rb"), out(masked, "wb");
    good = in.IsOpened() && out.IsOpened() &&
           SecretMask::mask(in.fp(), out.fp()) && out.Flush();
    good = out.IsOpened() && out.Close() && good;
  } catch (std::exception& ex) {
    step(path + ": " + ex.what());
    good = false;
  }
#ifdef __WXMSW__
  // Windows does not delete a read-only file
  wxFileName(path).SetPermissions(wxS_DEFAULT);
#endif
  const bool removed = wxRemoveFile(path);
  good = good && removed && wxRenameFile(masked, path, false);
  if (!good && wxFileExists(masked)) wxRemoveFile(masked);
  leftOut = !good;
  return removed;
}

// What the user is told when there is no archive. A folder with nothing in
// it helps nobody, so it goes.
wxString failure(const wxString& what, int err, const wxString& dir)
{
  wxString text = what + ": " + reason(err) + ".";
  wxLogNull quiet;
  wxArrayString files;
  wxDir::GetAllFiles(dir, &files);
  bool kept = false;
  for (const wxString& path : files) {
    const wxULongLong size = wxFileName::GetSize(path);
    kept = kept || (size != wxInvalidSize && size != 0);
  }
  if (kept) {
    text += "\n\nThe files collected so far are in\n\n" + dir;
  } else {
    wxFileName::Rmdir(dir, wxPATH_RMDIR_RECURSIVE);
    text += "\n\nNothing was collected.";
  }
  step(text);
  return text;
}

#ifdef __WXMSW__
// Last 'maxBytes' of a file, so an old, large log cannot bloat the archive.
void copyTail(const wxString& from, const wxString& to, wxFileOffset maxBytes)
{
  wxFFile in(from, "rb");
  if (!in.IsOpened()) return;
  wxFileOffset len = in.Length();
  if (len > maxBytes) in.Seek(len - maxBytes);
  wxFFile out(to, "wb");
  if (!out.IsOpened()) return;
  char buf[65536];
  size_t n;
  // From the start of a line: the name that marks a secret may be in the
  // half that is gone.
  bool skip = len > maxBytes;
  while ((n = in.Read(buf, sizeof buf)) > 0) {
    size_t from = 0;
    if (skip) {
      const void *feed = memchr(buf, '\n', n);
      if (!feed) continue;
      from = (const char *)feed - buf + 1;
      skip = false;
    }
    out.Write(buf + from, n - from);
  }
}

// No shell on a Windows PC: logs under ~/.ECCE (never credential files)
// and the last ECCE crash records of the Application event log.
void collectWindows(const wxString& dir)
{
  const wxString state = userHome() + "\\.ECCE";
  wxArrayString logs;
  wxDir::GetAllFiles(state, &logs, "*.log", wxDIR_FILES | wxDIR_DIRS);
  wxDir::GetAllFiles(state, &logs, "error_log", wxDIR_FILES | wxDIR_DIRS);
  wxFileName::Mkdir(dir + "\\logs", wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL);
  int n = 0;
  for (const wxString& f : logs) {
    wxString low = f.Lower();
    if (low.Contains("auth") || low.Contains("login") || low.Contains("passw"))
      continue;
    copyTail(f, wxString::Format("%s\\logs\\%03d-%s", dir, n++,
                                 wxFileName(f).GetFullName()), 2 << 20);
  }

  wxArrayString out, err;
  wxExecute("wevtutil qe Application /q:\"*[System[(EventID=1000)]]\" "
            "/c:200 /rd:true /f:text", out, err,
            wxEXEC_SYNC | wxEXEC_HIDE_CONSOLE);
  wxString crashes, block;
  int kept = 0;
  auto flush = [&]() {
    if (kept < 10 && block.Lower().Contains("ecce")) {
      crashes += block + "\n";
      ++kept;
    }
    block.clear();
  };
  for (const wxString& l : out) {
    if (l.StartsWith("Event[")) flush();
    block += l + "\n";
  }
  flush();
  if (crashes.empty())
    crashes = "No ECCE crash records among the last 200 application errors.\n";
  for (const wxString& l : err) crashes += l + "\n";
  writeText(dir + "\\crashes.txt", crashes);
}
#else
class Finished : public wxProcess
{
public:
  Finished() : wxProcess(wxPROCESS_DEFAULT), done(false), status(0) {}
  void OnTerminate(int, int s) override { done = true; status = s; }
  bool done;
  int status;
};

void drain(wxInputStream *in, wxString& text)
{
  while (in && in->CanRead()) {
    char buf[4096];
    in->Read(buf, sizeof buf);
    if (in->LastRead() == 0) break;
    text += wxString::FromUTF8(buf, in->LastRead());
  }
}

// ecce-diagnose writes ecce-diagnostics-<host>-<time>.txt into 'dir'.
void collectPosix(const wxString& dir, wxWindow *parent)
{
  wxString diag = wxString::FromUTF8(Ecce::ecceHome()) + "/bin/ecce-diagnose";
  if (!wxFileExists(diag)) {
    writeText(dir + "/diagnose-stdout.txt", "ecce-diagnose not found\n");
    return;
  }
  Finished *proc = new Finished;
  proc->Redirect();
  long pid = ewxExecute({"/bin/bash", string(diag.ToUTF8()), "-o", string(dir.ToUTF8())},
                        wxEXEC_ASYNC | wxEXEC_MAKE_GROUP_LEADER, proc);
  if (!pid) {
    delete proc;
    writeText(dir + "/diagnose-stdout.txt",
              "ecce-diagnose could not be started\n");
    return;
  }
  wxProgressDialog dlg("Report a Problem",
                       "Collecting diagnostics, about half a minute...",
                       100, parent, wxPD_APP_MODAL);
  wxString text, errors;
  wxStopWatch watch;
  while (!proc->done && watch.Time() < 300000) {
    dlg.Pulse();
    drain(proc->GetInputStream(), text);   // so its pipes never fill
    drain(proc->GetErrorStream(), errors);
    wxMilliSleep(100);
    wxYield();
  }
  if (proc->done) {
    drain(proc->GetInputStream(), text);
    drain(proc->GetErrorStream(), errors);
    if (proc->status)
      text += wxString::Format("\n(ended with status %d)\n", proc->status);
    delete proc;
  } else {
    text += "\n(stopped after 300 s)\n";
    // wx collects the ended process in its event loop
    if (!ewxReportProblem::endProcessGroup(pid, 5000, [&]() {
          dlg.Pulse();
          drain(proc->GetInputStream(), text);
          drain(proc->GetErrorStream(), errors);
          wxYield();
        }))
      text += "(a part of it is still running)\n";
    if (proc->done) delete proc;
  }
  if (!errors.empty()) text += "\nError output:\n" + errors;
  writeText(dir + "/diagnose-stdout.txt", text);
}
#endif

// False with errno set when the archive cannot be written.
bool addDir(wxZipOutputStream& zip, const wxString& root, const wxString& rel)
{
  wxDir d(rel.empty() ? root : root + wxFILE_SEP_PATH + rel);
  if (!d.IsOpened()) return true;
  wxString name;
  for (bool ok = d.GetFirst(&name); ok; ok = d.GetNext(&name)) {
    wxString r = rel.empty() ? name : rel + "/" + name;
    wxString full = root + wxFILE_SEP_PATH + r;
    if (wxDirExists(full)) {
      if (!addDir(zip, root, r)) return false;
    } else {
      wxFFileInputStream in(full);
      if (!in.IsOk()) continue;
      zip.PutNextEntry(wxFileName(root).GetFullName() + "/" + r);
      errno = 0;
      zip.Write(in);
      if (!zip.CloseEntry() || zip.GetLastError() == wxSTREAM_WRITE_ERROR)
        return false;
    }
  }
  return true;
}

}  // namespace


#ifndef __WXMSW__
bool ewxReportProblem::endProcessGroup(long pid, long wait,
                                       const std::function<void()>& idle)
{
  for (int sig : {SIGTERM, SIGKILL}) {
    kill(-pid, sig);
    wxStopWatch watch;
    while (watch.Time() < wait) {
      idle();
      if (kill(-pid, 0) != 0) return true;
      wxMilliSleep(50);
    }
  }
  return false;
}
#endif


bool ewxReportProblem::maskFiles(const wxString& dir, wxArrayString& leftOut,
                                 wxString& unmasked)
{
  wxArrayString files;
  wxDir::GetAllFiles(dir, &files);
  for (const wxString& path : files) {
    bool out = false;
    if (!maskFile(path, out)) {
      unmasked = path;
      return false;
    }
    if (out) {
      step("left out, passwords in it cannot be masked: " + path);
      leftOut.Add(wxFileName(path).GetFullName());
    }
  }
  return true;
}


wxString ewxReportProblem::collect(wxString& error, wxWindow *parent)
{
  const wxString home = userHome();
  const wxString name = "ecce-bug-" + wxDateTime::Now().Format("%Y%m%d-%H%M%S");
  const wxString dir = home + wxFILE_SEP_PATH + name;
  const wxString archive = dir + ".zip";
  {
    wxLogNull quiet;
    errno = 0;
    if (!wxFileName::Mkdir(dir, wxS_DIR_DEFAULT, wxPATH_MKDIR_FULL)) {
      error = "The folder " + dir + " cannot be created: " + reason(errno) +
              ".";
      step(error);
      return "";
    }
  }

  // The version alone first: whatever ends the program after this, the
  // folder is not empty. One stderr line per step shows where it stopped.
  step("collecting into " + dir);
  const wxString version = dir + wxFILE_SEP_PATH + "version.txt";
  const wxString ecce = wxString("ECCE ") + Ecce::ecceVersion() + "\n";
  if (!writeText(version, ecce)) {
    error = failure(version + " cannot be written", errno, dir);
    return "";
  }
  step("version written");
  try {
    writeText(version, ecce + wxGetOsDescription() + "\n" +
              wxString::FromUTF8(GLPath::describeForDisplay().c_str()) + "\n");
#ifdef __WXMSW__
    collectWindows(dir);
#else
    collectPosix(dir, parent);
#endif
    step("diagnostics collected");
  } catch (std::exception& ex) {
    // An archive of what there is, with the reason in it
    step(wxString("stopped: ") + ex.what());
    writeText(dir + wxFILE_SEP_PATH + "stopped.txt",
              wxString("Collection stopped: ") + ex.what() + "\n");
  }
  wxArrayString leftOut;
  wxString unmasked;
  if (!maskFiles(dir, leftOut, unmasked)) {
    error = "No archive was made: the file\n\n" + unmasked +
      "\n\nmay hold passwords and can neither be changed nor deleted. Look "
      "through the files in that folder before sending any of them.";
    step(error);
    return "";
  }
  if (!leftOut.empty()) {
    error = "Left out, because passwords in it could not be masked: " +
            wxJoin(leftOut, ',') + ".";
    writeText(dir + wxFILE_SEP_PATH + "left-out.txt", error + "\n");
  }

  wxLogNull quiet;
  errno = 0;
  wxFFileOutputStream out(archive);
  bool made = out.IsOk();
  int err = errno;
  if (made) {
    wxZipOutputStream zip(out);
    made = addDir(zip, dir, "");
    err = errno;
    errno = 0;
    const bool closed = zip.Close() && out.Close();
    if (made && !closed) {
      made = false;
      err = errno;
    }
  }
  if (!made) {
    if (out.GetFile()) out.Close();
    wxRemoveFile(archive);
    error = failure("The archive " + archive + " cannot be written", err, dir);
    return "";
  }
  step("archive " + archive);
  return archive;
}


void ewxReportProblem::run(wxWindow *parent)
{
  wxString error;
  wxString archive = collect(error, parent);
  if (archive.empty()) {
    wxMessageBox(error, "Report a Problem", wxOK | wxICON_ERROR, parent);
    return;
  }
  const wxString folder = wxFileName(archive).GetPath();
  wxString msg = "The diagnostics are collected in\n\n" + archive +
    "\n\nPasswords, keys and tokens are masked in it, but it does contain "
    "host names, user names and paths: look through it before sending it. Nothing has been "
    "uploaded. Open the issue page and attach the archive there.";
  if (!error.empty()) msg += "\n\n" + error;
  for (;;) {
    wxMessageDialog dlg(parent, msg, "Report a Problem",
                        wxYES_NO | wxCANCEL | wxICON_INFORMATION);
    dlg.SetYesNoCancelLabels("Open folder", "Open issue page", "Close");
    int r = dlg.ShowModal();
    if (r == wxID_YES) wxLaunchDefaultApplication(folder);
    else if (r == wxID_NO) wxLaunchDefaultBrowser(ISSUE_URL);
    else break;
  }
}
