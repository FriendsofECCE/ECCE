///////////////////////////////////////////////////////////////////////////////
// HEADER FILENAME: Ecce.H
//
//
// CLASS SYNOPSIS:
//    The Ecce class has the following uses: manage version information
//    for ECCE aplication (including parsing -v -V from the command-line),
//    and static data members and functions to manage required, non-
//    ObjectStore environment variables.
//
//      
// DESCRIPTION:
//    Ecce statics provide access to environment variable names as static
//    data members, and static functions that get the values of those
//    environment variables, or defaults if they are not defined.
//
///////////////////////////////////////////////////////////////////////////////
#ifndef ECCE_HH
#define ECCE_HH

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <unistd.h>
#ifdef _WIN32
#include <windows.h>
#endif
using std::string;


// application includes

class Ecce
{

   public:

      // Generic initialization to be called by every app.
      static void initialize();

      static const char *ecceVersion();
      static const char *buildCommit();

      // Environment Variable Wrappers
      static const char*  realUserVar;        // ECCE_REALUSER
      static const char*  realUser();         // Accessor with Default
      static const char*  serverUser();       // Accessor with Default

      // Set once by the gateway, when the session's first successful
      // data-server login turns out to be a different name than
      // serverUser() had assumed (see Ecce.C for the full rationale).
      static void setSessionServerUser(const string& name);
      static void rememberServerUser(const string& name);
      // The session (#233): ECCE_SESSION_ID, 16 lower-case hex characters
      // made by `ecce` and inherited by every process of the session.
      // sessionKey() is "<host>_<id>" as packaging/gateway/ecce-session-
      // lib.sh derives it (the broker and credential file names, the
      // session topic level); both are "" without a well-formed id.
      static string       sessionId();
      static string       sessionKey();
      static string       sessionKeyFor(const string& id);
      // ~/.ECCE/session_<host>: the id of the newest session started on
      // this host by this account; "" without ECCE_REALUSERHOME.
      static string       sessionPointerFile();
      static string       sessionHost();
      static string       newSessionId();
      static bool         validSessionId(const string& id);
      // Whether a dialog can be shown at all (X/Wayland on Linux, always on
      // macOS and Windows), e.g. to ask for an ssh host key or password.
      static bool         guiAvailable();
      static const char*  realUserHome();     // HOME
      static const char*  realUserPrefPath(); // $HOME/.ECCE* Prefs Directory
      // Where configuration files are looked up, highest priority first
      // (#192).  Local mode: [~/.ECCE, install siteconfig].  -remote with a
      // cache of the server's files: [the user's server copy, the server's
      // site copy, install siteconfig]; a cache that does not exist is left
      // out, so with none this is the local list.  A layer from the server
      // has fromServer set.  Every dir ends in '/'.
      //
      // "localhost" is always the client: for machine == "localhost" the
      // server layers are dropped and the user layer is ~/.ECCE.
      struct SiteLayer {
        string dir;
        bool user;         // registrations of the user, not of the site
        bool fromServer;   // a cache of what the server publishes
      };
      static std::vector<SiteLayer> siteConfigLayers(const string& machine = "");
      // A server-side remote-submit request can prepend a private, per-job
      // machine-registration layer without changing the user's home files.
      static void setMachineProfileDirectory(const string& directory);
      static string machineProfileDirectory();
      // Path of `name` in the first site layer (not the user's) that has
      // it, else "".
      static string       siteConfigFile(const string& name,
                                         const string& machine = "");
      // The layer directories joined with ':', for gensub's
      // ECCE_SITECONFIG_DIRS.
      static string       siteConfigDirs(const string& machine = "");
      // Where the user's own registrations (MyMachines, Queues, <m>.Q,
      // CONFIG.<m>, MachPrefs) are read and written; trailing '/'.
      static string       userRegistrationDir();
      // "<host>_<port>" of the -remote data server; "" in local mode.
      static string       siteCacheKey();
      // For a command run outside ecce's wrappers (a Windows Command
      // Prompt): fills in, where unset, what the wrappers set, so the
      // command finds the session, its data folder and ECCE_HOME. A no-op
      // for anything already set.
      static void         commandEnvironment();
      static const char*  ecceHomeVar;        // ECCE_HOME
      static const char*  ecceHome();         // Accessor with Default
      // Where a code's files are looked up (#475). With ECCE_CODE_PACKS off the
      // only layer is the install; with it on, installed packs (user, then
      // system folder) come first, so a pack shadows a built-in file of the
      // same name. Packs are read once per process.
      enum CodePart { CodeCap, CodeCodereg, CodeParsers, CodePixmaps, CodeVerify,
                      CodeHelp,
                      CodeProperties,  // a pack's property keys and panels
                      CodeExamples };  // example sets, a folder each
      // Search folders for a part, highest precedence first, built in last.
      static std::vector<string> codePartDirs(CodePart part);
      // Full path of `name` in the first folder that has it; the built-in
      // path when none does (so a missing file reads as it did before).
      static string       codeFile(CodePart part, const string& name);
      // ResourceDescriptor fragments (config/*.xml) of installed packs.
      static std::vector<string> codeFragments();
      static const char*  ecceDataPathVar;    // ECCE_DATA - Data Directory
      static const char*  ecceDataPath();     // Accessor with Default
      static const char*  ecceDataLoadPath(); // ECCE_DATA/refload
      static const char*  ecceDataPrefPath(); // ECCE_DATA/config
      static const char*  ecceDataGBSPath();  // ECCE_DATA/basissets
      static const char*  ecceDataControllersPath();

      // Full path to a helper program in $ECCE_HOME/bin.
      //
      // INLINE ON PURPOSE.  MoFragments.C uses it and is compiled
      // standalone by tests/symmetry, which has no util library to
      // link against -- an out-of-line definition here put the whole
      // of Ecce.C, and everything it drags in, on that test's link
      // line.  It is getenv and access; there is nothing to hide.
#ifdef _WIN32
      // A path with a space is quoted so cmd.exe and sh read it as one word.
      static string winQuote(const string& p)
      {
        return p.find(' ') == string::npos ? p : "\"" + p + "\"";
      }
#endif
      static string ecceBinCommand(const string& name)
      {
        const char* home = getenv("ECCE_HOME");
        if (home == (const char*)0 || *home == '\0') return name;

        string path = string(home) + "/bin/" + name;
#ifdef _WIN32
        // Windows programs carry .exe, and a build tree keeps them
        // beside the running program rather than under $ECCE_HOME/bin.
        string exe = path + ".exe";
        if (access(exe.c_str(), 0) == 0) {
          for (size_t i = 0; i < exe.size(); i++) if (exe[i] == '/') exe[i] = '\\';
          return winQuote(exe);   // cmd.exe reads "/" in a command as a switch
        }
        char self[MAX_PATH];
        DWORD n = GetModuleFileNameA(NULL, self, MAX_PATH);
        if (n > 0 && n < MAX_PATH) {
          string dir(self, n);
          size_t slash = dir.find_last_of("\\/");
          if (slash != string::npos) {
            string beside = dir.substr(0, slash + 1) + name + ".exe";
            if (access(beside.c_str(), 0) == 0) return winQuote(beside);
          }
        }
        return name;
#endif
#ifdef __APPLE__
        // bin/<tool> is a link into a helper bundle of ECCE.app; macOS
        // names the process (Dock, menu bar) after the bundle only when
        // it is started by the real path.  Bundle names have spaces.
        char real[4096];
        if (access(path.c_str(), X_OK) == 0 && realpath(path.c_str(), real)) {
          string r = real;
          return r.find(' ') == string::npos ? r : "\"" + r + "\"";
        }
#endif
        // A space in $ECCE_HOME (HOME of "Asa Oberg") must stay one word.
        if (access(path.c_str(), X_OK) == 0)
          return path.find(' ') == string::npos ? path : "\"" + path + "\"";
        return name;
      }

      // The exit status of a system() call.  POSIX returns a wait status
      // (status << 8); Windows returns the exit code itself, which ">> 8"
      // would turn into 0 for every code below 256.
      static int systemExitStatus(int rc)
      {
#ifdef _WIN32
        return rc;
#else
        return rc == -1 ? -1 : (rc >> 8) & 0xff;
#endif
      }

      // The Python that runs ECCE's own scripts on this machine.  On Windows
      // the package's own by path: PATH may hold another Python when ECCE is
      // not started by ecce.cmd.  Without it "python.exe", not "python3":
      // python.org installs no python3.exe, and the python3.exe on PATH is
      // usually the Microsoft Store stub, which exits 9009.  'windowed' asks
      // for pythonw.exe, which opens no console window.
      static string pythonProgram(bool windowed = false)
      {
#ifdef _WIN32
        const string exe = windowed ? "pythonw.exe" : "python.exe";
        const string own = string(ecceHome()) + "/python/" + exe;
        if (FILE* f = fopen(own.c_str(), "rb")) {
          fclose(f);
          return own;
        }
        return exe;
#else
        (void)windowed;
        return "python3";
#endif
      }

      // A script to run by path in a command line.  cmd.exe cannot run an
      // extensionless script, so on Windows its #! line names the
      // interpreter (perl or python3) and the path is quoted.
      static string scriptCommand(const string& path)
      {
#ifdef _WIN32
        string first;
        if (FILE* f = fopen(path.c_str(), "r")) {
          char buf[256];
          if (fgets(buf, sizeof buf, f)) first = buf;
          fclose(f);
        }
        string quoted = "\"" + path + "\"";
        if (first.compare(0, 2, "#!") == 0) {
          if (first.find("perl") != string::npos) return "perl " + quoted;
          if (first.find("python") != string::npos)
            return "\"" + pythonProgram() + "\" " + quoted;
        }
        return quoted;
#else
        return path;
#endif
      }

      // system() for a command line of quoted words and redirections;
      // returns the exit status.  On Windows it is cmd.exe /s /c "line"
      // (/s keeps the line's own quotes), with no console window, which a
      // GUI program's system() would flash up, and no inherited handles.
      static int runCommand(const string& cmd)
      {
#ifdef _WIN32
        const char* comspec = getenv("COMSPEC");
        string shell = comspec && *comspec ? comspec : "cmd.exe";
        string line = "\"" + shell + "\" /d /s /c \"" + cmd + "\"";
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        memset(&si, 0, sizeof(si));
        si.cb = sizeof(si);
        if (!CreateProcessA(NULL, &line[0], 0, 0, FALSE, CREATE_NO_WINDOW,
                            0, 0, &si, &pi))
          return -1;
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return (int)code;
#else
        return systemExitStatus(system(cmd.c_str()));
#endif
      }

#ifdef _WIN32
      // One argument for a Windows command line, quoted the way the C
      // runtime splits it again (backslashes before a quote doubled).
      static string winArg(const string& s)
      {
        string r = "\"";
        size_t bs = 0;
        for (size_t i = 0; i < s.size(); i++) {
          if (s[i] == '\\') { bs++; continue; }
          r.append(s[i] == '"' ? 2*bs + 1 : bs, '\\');
          r += s[i];
          bs = 0;
        }
        r.append(2*bs, '\\');
        return r + "\"";
      }
#endif

      // popen(cmd, "r") read to its end; returns the exit status, -1 if
      // it did not start.  On Windows popen() is cmd.exe in a new console,
      // which flashes up a window from a GUI program; here cmd.exe runs
      // with no window, standard input NUL, and only the pipe and standard
      // error inherited (another thread's child cannot pick up the pipe).
      // shell=false (Windows) runs cmd as a program and winArg()-quoted
      // arguments, with no cmd.exe to expand %, quotes or & in them.
      static int readCommand(const string& cmd, string& out,
                             bool shell = true)
      {
        out.clear();
#ifdef _WIN32
        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        HANDLE rd = 0, wr = 0;
        if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
        SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
        HANDLE nul = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                 OPEN_EXISTING, 0, NULL);
        HANDLE err = INVALID_HANDLE_VALUE;
        HANDLE se = GetStdHandle(STD_ERROR_HANDLE);
        if (se != NULL && se != INVALID_HANDLE_VALUE &&
            !DuplicateHandle(GetCurrentProcess(), se, GetCurrentProcess(),
                             &err, 0, TRUE, DUPLICATE_SAME_ACCESS))
          err = INVALID_HANDLE_VALUE;
        if (err == INVALID_HANDLE_VALUE) err = nul;
        HANDLE list[3];
        DWORD n = 0;
        list[n++] = wr;
        if (nul != INVALID_HANDLE_VALUE) list[n++] = nul;
        if (err != nul) list[n++] = err;

        SIZE_T sz = 0;
        InitializeProcThreadAttributeList(NULL, 1, 0, &sz);
        std::vector<char> attr(sz);
        LPPROC_THREAD_ATTRIBUTE_LIST al =
            (LPPROC_THREAD_ATTRIBUTE_LIST)&attr[0];
        bool ok = InitializeProcThreadAttributeList(al, 1, 0, &sz) &&
                  UpdateProcThreadAttribute(al, 0,
                      PROC_THREAD_ATTRIBUTE_HANDLE_LIST, list,
                      n * sizeof(HANDLE), NULL, NULL);
        PROCESS_INFORMATION pi;
        if (ok) {
          STARTUPINFOEXA si;
          memset(&si, 0, sizeof(si));
          si.StartupInfo.cb = sizeof(si);
          si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
          si.StartupInfo.hStdInput = nul;
          si.StartupInfo.hStdOutput = wr;
          si.StartupInfo.hStdError = err;
          si.lpAttributeList = al;
          string line = cmd;
          if (shell) {
            const char* comspec = getenv("COMSPEC");
            line = "\"" + string(comspec && *comspec ? comspec : "cmd.exe") +
                   "\" /d /s /c \"" + cmd + "\"";
          }
          ok = CreateProcessA(NULL, &line[0], 0, 0, TRUE,
                              CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,
                              0, 0, &si.StartupInfo, &pi) != 0;
          DeleteProcThreadAttributeList(al);
        }
        CloseHandle(wr);
        if (err != nul) CloseHandle(err);
        if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
        if (!ok) {
          CloseHandle(rd);
          return -1;
        }
        char buf[4096];
        DWORD got = 0;
        while (ReadFile(rd, buf, sizeof(buf), &got, NULL) && got > 0)
          out.append(buf, got);
        CloseHandle(rd);
        WaitForSingleObject(pi.hProcess, INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        return (int)code;
#else
        (void)shell;
        FILE* p = popen(cmd.c_str(), "r");
        if (!p) return -1;
        char buf[4096];
        size_t got;
        while ((got = fread(buf, 1, sizeof(buf), p)) > 0) out.append(buf, got);
        int st = pclose(p);
        if (st == -1) return -1;
        // A child killed by a signal is a failure, not exit status 0.
        return (st & 0x7f) ? 128 + (st & 0x7f) : (st >> 8) & 0xff;
#endif
      }

      // site_runtime settings that can't be overriden
      static bool   ecceAutoAccounts();
      static bool   ecceStoreTrajectories();
      static bool   ecceNoUpdateCheck();
      static bool   ecceHideMoDiagram();

   protected:

      Ecce();
      Ecce(const Ecce&);
      virtual ~Ecce();


   private:

      static     const char*  p_ecceVersion;



};

#endif /* ECCE_HH */
