///////////////////////////////////////////////////////////////////////////////
// HEADER FILENAME: JobCatchUp.H
//
// DESCRIPTION:
//    Catching up calculations whose monitoring stopped while the client was
//    away (#208).  reconnect() is Run Management > Reconnect without its
//    dialogs: it starts a fresh job monitor, which reads the job's files
//    from the start with the same parsers as live monitoring, so a finished
//    job ends Completed (or Failed, as it really ended) with its
//    properties, and a running one is monitored again.  run() does that for
//    every calculation recorded in WaitingJobs, at session start.
//
//    Wx-free; the Organizer and tests/launch/launchjob call it.
///////////////////////////////////////////////////////////////////////////////
#ifndef JOBCATCHUP_HH
#define JOBCATCHUP_HH

#include <functional>
#include <string>
#include <vector>

#include "comm/RCommand.H"

class TaskJob;
struct Launchdata;

namespace JobCatchUp {

// The compute-host path leaves a failed login waiting with its reason.
// Opens a login; the Organizer runs it off its GUI thread, so that a host
// that does not answer can be abandoned. False (with why) when no login.
using LoginFn = std::function<bool(const RCommandLogin&, RCommand*& login,
                                   std::string& why)>;

// What opens the login of the calculation's machine; false if unregistered.
bool loginFor(const TaskJob* calc, RCommandLogin& login, std::string& why);

// The same for a machine registered in ECCE, by name.  saved: the launch data
// of a task not launched yet; its user and remote shell come first there.
bool loginForMachine(const std::string& machine, RCommandLogin& login, std::string& why,
                     const Launchdata* saved = nullptr);

// Runs the remote work after the login (copying the job monitor, its
// commands); the Organizer runs it off its GUI thread. work owns what it
// uses, so an abandoned one finishes alone. False: cancelled.
using RemoteFn = std::function<bool(const std::string& what,
                                    const std::function<bool()>& work,
                                    bool& result)>;
// Reads this user's data-server credentials on the owning AuthCache thread.
using AuthDataFn = std::function<std::string(const std::string& url)>;

// forget: drop the remembered cancelled or refused logins first, so that
// the user's Reconnect may ask again; a run over many jobs does it once, so
// that one Cancel is not followed by a dialog per job.
bool reconnect(TaskJob* calc, std::string& message,
               const LoginFn& login = nullptr,
               const RemoteFn& remote = nullptr, bool forget = true,
               const AuthDataFn& authData = nullptr);

// Re-Parse Outputs (#651): the code's parsers and the progress record run
// again over the outputs stored with the calculation, with no login to the
// compute machine. Properties are replaced; run state, dates and the status
// reason are kept. The job store does the work in the background.
bool reparse(TaskJob* calc, std::string& message);

// One calculation of Reconnect Selected (#601): what the dialog lists.
struct Plan {
  std::string url, name, machine, state;
  std::string problem;       // empty: can be reconnected
};

Plan plan(TaskJob* calc);

struct Result {
  std::string url;
  std::string message;
  bool ok;
};

// Every waiting calculation not already watched by a running monitor.
// progress(done, total) is called before each one.
// progress returning false (Cancel) leaves the rest waiting.
// include leaves disconnected stores waiting without opening their data URLs.
std::vector<Result> run(
    std::function<bool(size_t, size_t)> progress = nullptr,
    const LoginFn& login = nullptr,
    const RemoteFn& remote = nullptr,
    std::function<bool(const std::string&)> include = nullptr,
    const AuthDataFn& authData = nullptr);

// ecce-fetch: copy the run directory's files matching `patterns` (file-name
// globs) over the calculation's login into its stored Outputs, or only list
// the directory. One line per result: "name\tok\tbytes", "pattern\tnone\t",
// "\tls\ttext" (list) or "calc\tno\treason".
bool fetchFiles(TaskJob* calc, const std::vector<std::string>& patterns,
                bool listOnly, const LoginFn& login, const RemoteFn& remote,
                std::vector<std::string>& lines);

// ecce-remote: put local files into the run directory (mode "put"; `to` is a
// folder inside it) or run `command` there (mode "run"; `seconds` is the time
// limit). Only inside the run directory, nothing overwritten and no running
// job touched without `force`; every request goes into the calculation's run
// log. Lines: "name\tok\tbytes" (put); "calc\tok\texit code" followed by
// "\tout\tbase64" and "\terr\tbase64" (run), "\ttimeout\t1" if the limit
// stopped it; "name\tno\treason" otherwise.
bool remoteAction(TaskJob* calc, const std::string& mode, bool force,
                  const std::string& to, const std::vector<std::string>& files,
                  const std::string& command, int seconds,
                  const LoginFn& login, const RemoteFn& remote,
                  std::vector<std::string>& lines,
                  const std::string& machine = std::string(), bool mkdir = false);
// With calc == 0 the same on a registered machine: `to` is the directory on
// it (put; made with `mkdir`) and run starts in the login's home. Nothing
// else limits where; each use goes into ~/.ECCE/machine_remote.log.

}

#endif
