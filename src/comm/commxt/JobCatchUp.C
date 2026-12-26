#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <cstdlib>
#include "util/Filesystem.H"
#include <map>
#include <set>
#include <memory>
#include <string>
#include <vector>

#include "util/Ecce.H"
#include "util/EcceMap.H"
#include "util/StringTokenizer.H"
#include "util/EcceURL.H"
#include "util/TypedFile.H"
#include "util/WaitingJobs.H"
#include "util/ServerList.H"

#include "dsm/EDSI.H"
#include "dsm/EDSIFactory.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "dsm/NWChemMDModel.H"
#include "dsm/PropertyTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/TaskJob.H"
#include "dsm/UmbrellaWindows.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/VDoc.H"

#include "dsm/ICalculation.H"
#include "dsm/TGBSConfig.H"
#include "tdat/TTheory.H"
#include "util/EcceException.H"
#include "comm/RCommand.H"
#include "comm/JobCatchUp.H"
#include "comm/OpenSshTransport.H"
#include "comm/Launch.H"
#include <fstream>
#include <map>
#include "util/TempStorage.H"
#include "dsm/ActivityLog.H"
#include "dsm/MachinePreferences.H"
#include "util/TDateTime.H"
#include "util/SDirectory.H"
#include "comm/OutputCopyCheck.H"
#include "comm/ReconnectRules.H"
#include "dsm/MachinePreferences.H"
#include "tdat/RefMachine.H"

using std::string;
using std::vector;


static void leaveWaiting(TaskJob* calc, const string& why)
{
  WaitingJobs::add(calc->getURL().toString());
  calc->setState(ResourceDescriptor::STATE_WAITING);
  vector<MetaDataResult> results(1);
  results[0].name = VDoc::getEcceNamespace() + ":runStatusReason";
  results[0].value = "Could not reconnect to the job (" + why + "); ECCE "
                     "tries again at the next session start, or on Run "
                     "Management > Reconnect.";
  calc->addProps(results);
  calc->notifyProperty("runStatusReason", results[0].value);
}


//  The names that the main outputs the calculation holds can have on the
//  compute host.
static vector<string> storedOutputs(const TaskJob* calc)
{
  std::map<string, string> suffixes;
  if (calc->application()) suffixes = calc->application()->getSuffixMapping();
  vector<string> names;
  for (const EcceURL& u : calc->getDataFiles(JCode::PRIMARY_OUTPUT)) {
    const string name = u.getFilePathTail();
    //  A data server escapes a name ("%20"); such a file is not looked for.
    if (u.toString().find("/Outputs/") == string::npos ||
        name.find('%') != string::npos) continue;
    for (const string& n : OutputCopyCheck::hostNames(name, suffixes))
      names.push_back(n);
  }
  return names;
}


bool JobCatchUp::loginFor(const TaskJob* calc, RCommandLogin& login, string& why)
{
  const Launchdata& ld = calc->launchdata();
  RefMachine* m = RefMachine::refLookup(ld.machine);
  if (!m) {
    why = ld.machine + " is not a registered ECCE machine";
    return false;
  }
  login.machine = m->fullname();
  login.remShell = ld.remoteShell;
  login.locShell = m->shell();
  login.user = ld.user;
  login.frontend = m->frontendMachine();
  login.frontendBypass = m->frontendBypass();
  login.shellPath = m->shellPath();
  login.libPath = m->libPath();
  login.sourceFile = m->sourceFile();
  delete m;
  return true;
}


//  The login of a machine registered in ECCE (the user's entry for it), the
//  one the Launch panel would use; false if there is none.
bool JobCatchUp::loginForMachine(const string& machine, RCommandLogin& login, string& why,
                                 const Launchdata* saved)
{
  MachinePreferences* prefs = MachinePreferences::lookup(machine);
  RefMachine* m = prefs ? prefs->getRegisteredMachine() : 0;
  if (!m) {
    why = machine + " is not a machine registered in ECCE";
    return false;
  }
  if (m->noRemoteAccess()) {
    why = machine + " has no remote access";
    return false;
  }
  login.machine = m->fullname();
  login.remShell = prefs->getRemoteShell();
  login.locShell = m->shell();
  login.user = prefs->getUsername();
  login.frontend = m->frontendMachine();
  login.frontendBypass = m->frontendBypass();
  login.shellPath = m->shellPath();
  login.libPath = m->libPath();
  login.sourceFile = m->sourceFile();
  //  As the Launch panel fills itself in for this task (updateControls).
  if (saved && saved->machine == machine) {
    if (!saved->remoteShell.empty())
      login.remShell = RefMachine::sshFamilyName(saved->remoteShell);
    if (!saved->user.empty() && prefs->isOptionSupported("UN")) login.user = saved->user;
  }
  return true;
}


bool JobCatchUp::reconnect(TaskJob* calc, string& message, const LoginFn& loginFn,
                           const RemoteFn& remote, bool forget,
                           const AuthDataFn& authData)
{
  Jobdata job = calc->jobdata();
  if (job.jobid.empty()) {
    message = "No job id available to reconnect";
    return false;
  }
  //  The session start and a Reconnect, or two windows: the second would
  //  remove what the first one's monitor has just stored.
  WaitingJobs::Claim claim(calc->getURL().toString());
  if (claim.busy()) {
    message = "another ECCE window is reconnecting this job";
    return false;
  }
  //  A live eccejobmaster (also one between restarts of its store, with the
  //  job shown Waiting) still monitors the job: a second one must not start.
  if (WaitingJobs::watched(calc->getURL().toString())) {
    message = "previous monitor still running";
    return false;
  }
  EDSIServerCentral servers;
  if ((servers.remoteSubmitEnabled(calc->getURL()) ||
       ServerList::remoteSubmitSelected(calc->getURL().toString())) &&
      authData) {
    bool handled = false;
    const bool resumed = Launch::resumeRemote(calc, message, authData, handled);
    if (handled) return resumed;
  }
  ResourceDescriptor::RUNSTATE state = calc->getState();

  //  Log in before anything is removed: a host that does not answer leaves
  //  the calculation's results as they were.
  RCommand* conn = 0;
  if (loginFn) {
    if (forget) OpenSshTransport::forgetMasterAttempts();
    RCommandLogin args;
    if (!loginFor(calc, args, message) || !loginFn(args, conn, message)) {
      leaveWaiting(calc, message);
      return false;
    }
  }

  //  A job of all umbrella windows: some may be finished only in ECCE, left out
  //  of the last run; what the job has replaces the rest.
  const bool keep = UmbrellaWindows::runsAll(calc);

  EcceMap kvargs;
  if (!calc->application()) {
    message = "No code registration data found for the calculation";
    leaveWaiting(calc, message);
    delete conn;
    return false;
  }
  TypedFile file;
  calc->getDataFile(JCode::PRIMARY_OUTPUT, file);
  kvargs["##output##"] = file.name();
  calc->getDataFile(JCode::PARSE_OUTPUT, file);
  kvargs["##parse##"] = file.name();
  calc->getDataFile(JCode::PROPERTY_OUTPUT, file);
  kvargs["##property##"] = file.name();
  calc->getDataFile(JCode::AUXILIARY_OUTPUT, file);
  kvargs["##auxiliary##"] = file.name();

  MdTask* mdTask = dynamic_cast<MdTask*>(calc);
  if (mdTask != 0) {
    NWChemMDModel taskModel;
    try {
      mdTask->getTaskModel(taskModel);
      kvargs["##output_frag##"] = mdTask->getOutputFragmentName();
      kvargs["##restart##"] = mdTask->getRestartName();
      kvargs["##md_output##"] = mdTask->getMdOutputName();
      kvargs["##topology##"] = mdTask->getTopologyName();
    } catch (...) {
    }
  }

  //  Shared with the remote work, which outlives a Cancel.
  std::shared_ptr<Launch> launch = std::make_shared<Launch>(calc, kvargs);
  //  A Reconnect asks for the login again, even right after a cancel.
  if (conn) launch->adoptConnection(conn);
  else if (forget) OpenSshTransport::forgetMasterAttempts();
  bool ok = launch->validateLocalDir() &&
            launch->validateRemoteLogin() &&
            launch->generateJobMonitoringFiles();
  //  The stored results are removed only when the run folder can replace them.
  const vector<string> stored = keep ? vector<string>() : storedOutputs(calc);
  std::shared_ptr<bool> gone = std::make_shared<bool>(false);
  //  A job that is queued or runs may have no output yet: it is reconnected,
  //  and what is stored stays until the job's own files replace it.
  const bool active = state == ResourceDescriptor::STATE_WAITING ||
                      state == ResourceDescriptor::STATE_SUBMITTED ||
                      state == ResourceDescriptor::STATE_RUNNING;
  std::shared_ptr<bool> none = std::make_shared<bool>(false);
  if (ok) {
    std::function<bool()> work = [launch, stored, gone, none, active]() {
      if (!launch->runFolderHolds(stored, active, *none)) {
        *gone = true;
        return false;
      }
      if (!launch->moveJobMonitoringFiles()) return false;
      launch->prepareJobStore();
      return true;
    };
    const string machine = calc->launchdata().machine;
    const string url = calc->getURL().toString();
    bool waited = true;
    try {
      if (!remote) ok = work();
      else waited = remote("Copying the job monitor to " + machine + "...", work, ok);
    } catch (...) {
      //  The Organizer's window went in the wait, and the calculation with
      //  it: the next session takes the job up.
      WaitingJobs::add(url);
      throw;
    }
    if (!waited) {
      message = "Cancelled while copying the job monitor to " + machine;
      leaveWaiting(calc, message);
      return false;
    }
  }
  if (!ok && *gone && !active) {
    //  An ended job: trying again at each session start would not help.
    message = launch->message();
    return false;
  }
  if (ok) {
    // The new monitor parses the output from the start.
    PropertyTask* ptask = dynamic_cast<PropertyTask*>(calc);
    if (ptask && !keep && !*none && !ptask->deleteProperties()) {
      message = "Unable to delete existing output properties";
      leaveWaiting(calc, message);
      return false;
    }
    // Run logs of monitor errors are kept for debugging.
    if (state != ResourceDescriptor::STATE_FAILED)
      calc->removeJobLog();
    if (!keep && !*none) calc->removeOutputFiles();
    WaitingJobs::remove(calc->getURL().toString());
    calc->setState(ResourceDescriptor::STATE_SUBMITTED);
  }
  ok = ok && launch->startJobStore("");
  if (ok) {
    //  Until the new monitor holds its own lock, the claim stands in for it.
    for (int i = 0; i < 20 && !WaitingJobs::watched(calc->getURL().toString()); i++)
      usleep(100000);
    message = "Monitoring reconnected to job " + job.jobid + " on " +
              calc->launchdata().machine;
    if (!launch->launchWarning().empty()) message += ". " + launch->launchWarning();
  } else {
    message = launch->message();
    leaveWaiting(calc, message);
  }
  return ok;
}


JobCatchUp::Plan JobCatchUp::plan(TaskJob* calc)
{
  Plan p;
  if (!calc) {
    p.problem = "not a calculation";
    return p;
  }
  p.url = calc->getURL().toString();
  p.name = calc->getName();
  Launchdata l = calc->launchdata();
  p.machine = l.machine;
  ReconnectRules::Input in;
  in.state = calc->getState();
  in.machine = l.machine;
  if (!l.machine.empty()) {
    MachinePreferences* prefs = MachinePreferences::lookup(l.machine);
    in.machineRegistered = prefs && prefs->getRegisteredMachine();
  }
  Jobdata j = calc->jobdata();
  in.jobid = j.jobid;
  in.jobpath = j.jobpath;
  p.state = ReconnectRules::stateText(in.state);
  p.problem = ReconnectRules::problem(in);
  return p;
}


vector<JobCatchUp::Result> JobCatchUp::run(
    std::function<bool(size_t, size_t)> progress, const LoginFn& login,
    const RemoteFn& remote, std::function<bool(const std::string&)> include,
    const AuthDataFn& authData)
{
  vector<Result> results;
  vector<string> urls = WaitingJobs::list();
  OpenSshTransport::forgetMasterAttempts();
  for (size_t i = 0; i < urls.size(); i++) {
    if (include && !include(urls[i])) continue;
    if (progress && !progress(i, urls.size()))
      break;
    Result r;
    r.url = urls[i];
    r.ok = false;
    if (WaitingJobs::watched(urls[i]))
      continue;

    TaskJob* calc =
        dynamic_cast<TaskJob*>(EDSIFactory::getResource(EcceURL(urls[i])));
    if (!calc) {
      // Removed or renamed meanwhile: nothing left to catch up.  A data
      // server that does not answer now is not that; the record waits.
      std::unique_ptr<EDSI> edsi(EDSIFactory::getEDSI(EcceURL(urls[i])));
      vector<MetaDataRequest> wanted(1);
      wanted[0].name = "DAV:getlastmodified";
      vector<MetaDataResult> got;
      if (!edsi || edsi->getMetaData(wanted, got) ||
          edsi->m_msgStack.findKey("RESOURCE_NOT_FOUND") ||
          edsi->m_msgStack.findKey("NOT_EXIST"))
        WaitingJobs::remove(urls[i]);
      continue;
    }
    ResourceDescriptor::RUNSTATE state = calc->getState();
    if (state != ResourceDescriptor::STATE_WAITING &&
        state != ResourceDescriptor::STATE_SUBMITTED &&
        state != ResourceDescriptor::STATE_RUNNING) {
      // Ended, reset or relaunched from elsewhere.
      WaitingJobs::remove(urls[i]);
      continue;
    }
    r.ok = reconnect(calc, r.message, login, remote, false, authData);
    r.message = calc->getName() + ": " + r.message;
    results.push_back(r);
  }
  return results;
}


//  The stored outputs are copied to a scratch directory and read by the job
//  store as an import is: that is the one path that parses without a login.

namespace {

//  An output imported before the importer could read its setup (an ORCA -3c
//  composite before #898) has no theory or no basis, so the Viewer cannot
//  compute its orbitals.  The import's own setup step, run on the stored
//  output, fills them in (#1436).  Only for an imported calculation: a
//  launched one has the setup it was run with.
void refreshImportSetup(TaskJob* calc, const std::string& stage,
                        const std::string& file)
{
  ICalculation* icalc = dynamic_cast<ICalculation*>(calc);
  const JCode* code = calc->application();
  if (!icalc || !code || file.empty()) return;
  std::unique_ptr<TTheory> theory(icalc->theory());
  if (theory) {
    if (!code->theoryNeedsBasis(*theory)) return;
    std::unique_ptr<TGBSConfig> basis(icalc->gbsConfig());
    if (basis) return;
  }
  const std::string script = code->getScript("CalcImport");
  const std::string sub = stage + "/setup";
  if (script.empty() || mkdir(sub.c_str(), 0700) != 0) return;
  RCommand sh("system");
  std::string out;
  if (!sh.isOpen() || !sh.cd(sub) ||
      !sh.exec("ln -s " + RCommand::quotePath("../" + file) + " " +
               RCommand::quotePath(file)) ||
      !sh.execout(RCommand::quotePath(Ecce::codeFile(Ecce::CodeParsers, script)) +
                  " " + RCommand::quotePath(file), out))
    return;
  //  The import step also resets the run state and dates; they stay.
  const ResourceDescriptor::RUNSTATE state = calc->getState();
  std::vector<MetaDataResult> kept;
  for (const char* key : {"startdate", "completiondate", "runStatusReason"}) {
    MetaDataResult m;
    m.name = VDoc::getEcceNamespace() + ":" + key;
    m.value = calc->getProp(m.name);
    kept.push_back(m);
  }
  try {
    calc->import(sub, file);
  } catch (EcceException&) {
    //  The properties are still re-parsed; the setup stays as it was.
  }
  calc->setState(state);
  calc->addProps(kept);
}

}  // namespace

bool JobCatchUp::reparse(TaskJob* calc, std::string& message)
{
  if (!calc || !calc->application()) {
    message = "No code registration data found for the calculation";
    return false;
  }
  const ResourceDescriptor::RUNSTATE state = calc->getState();
  if (state == ResourceDescriptor::STATE_SUBMITTED ||
      state == ResourceDescriptor::STATE_RUNNING ||
      state == ResourceDescriptor::STATE_WAITING) {
    message = "the job may still be running; Reconnect or wait";
    return false;
  }
  //  An MD run's results come from trajectory and topology files that are
  //  not staged here; removing its properties first would lose them.
  const std::string code = calc->application()->name();
  if (code == "GROMACS" || code == "NWChemMD") {
    message = code + " results need the run's trajectory files; use Reconnect";
    return false;
  }

  SDirectory* dir = TempStorage::getTempJobDirectory(
                              calc->getURL().getFilePathTail().c_str());
  const std::string stage = dir->path();
  delete dir;
  TempStorage::JobDirGuard stageGuard(stage);

  EcceMap kvargs;
  const JCode::CodeFileType kinds[2] = { JCode::PARSE_OUTPUT,
                                         JCode::PRIMARY_OUTPUT };
  const char* keys[2] = { "##parse##", "##output##" };
  int copied = 0;
  for (int i = 0; i < 2; i++) {
    TypedFile file;
    calc->getDataFile(kinds[i], file);
    std::istream* is = calc->getDataFile(kinds[i]);
    if (!is || file.name().empty()) { delete is; continue; }
    std::ofstream out((stage + "/" + file.name()).c_str(), std::ios::binary);
    out << is->rdbuf();
    delete is;
    if (!out) continue;
    kvargs[keys[i]] = file.name();
    copied++;
  }
  if (!copied) {
    message = "the calculation has no stored output to parse";
    return false;
  }
  if (kvargs["##parse##"].empty()) kvargs["##parse##"] = kvargs["##output##"];
  if (kvargs["##output##"].empty()) kvargs["##output##"] = kvargs["##parse##"];
  if (state == ResourceDescriptor::STATE_LOADED)
    refreshImportSetup(calc, stage, kvargs["##parse##"]);

  Launch launch(calc, kvargs, false, stage + "/", calc->getName(), true);
  bool ok = launch.validateLocalDir() &&
            launch.validateRemoteLogin() &&
            launch.generateJobMonitoringFiles() &&
            launch.moveJobMonitoringFiles() &&
            launch.startJobStore(stage + "/");
  message = ok ? "re-parsing the stored outputs" : launch.message();
  if (ok) stageGuard.keep();   // eccejobmaster removes it after the parse
  return ok;
}


//  The copy runs on the login's own thread (remote), the store here.
bool JobCatchUp::fetchFiles(TaskJob* calc, const vector<string>& patterns,
                            bool listOnly, const LoginFn& loginFn,
                            const RemoteFn& remote, vector<string>& lines)
{
  const string name = calc->getName();
  auto refuse = [&](const string& why) {
    lines.push_back(name + "\tno\t" + why);
    return false;
  };
  const Launchdata ld = calc->launchdata();
  const string dir = calc->jobdata().jobpath;
  if (ld.machine.empty() || dir.empty())
    return refuse("not launched: no run directory is recorded");
  for (size_t i = 0; i < patterns.size(); i++) {
    const string& p = patterns[i];
    if (p.empty() || p[0] == '.' || p.find('/') != string::npos)
      return refuse("pattern '" + p + "' must be a file name, not starting with '.'");
  }

  RCommandLogin args;
  string why;
  RCommand* conn = 0;
  if (!loginFor(calc, args, why)) return refuse(why);
  if (loginFn ? !loginFn(args, conn, why) : !(conn = args.open())) {
    if (why.empty()) why = "could not log in to " + ld.machine;
    return refuse(why);
  }
  //  The remote work can outlive a Cancel (RemoteFn): it holds copies and this,
  //  read here only once the work has ended.
  struct Shared {
    std::unique_ptr<RCommand> c;
    string tmp, err, listing;
    vector<string> each;                   // names matched per pattern
    bool copied = true;
    ~Shared() {
      std::error_code ec;
      if (!tmp.empty()) ecce::fs::remove_all(tmp, ec);
    }
  };
  auto s = std::make_shared<Shared>();
  s->c.reset(conn);

  string tmp = TempStorage::systemTempDir() + "/ecce-fetch-XXXXXX";
  vector<char> tbuf(tmp.begin(), tmp.end());
  tbuf.push_back(0);
  if (!listOnly && !mkdtemp(&tbuf[0])) return refuse("cannot create a scratch folder");
  tmp = &tbuf[0];
  if (!listOnly) s->tmp = tmp;
  s->each.resize(patterns.size());
  std::function<bool()> work = [s, dir, listOnly, patterns, args]() {
    RCommand *c = s->c.get();
    string& err = s->err;
    string q = RCommand::quotePath(dir);
    if (listOnly) {
      if (!c->execout("ls -la -- " + q, s->listing)) { err = "cannot list " + dir; return false; }
      return true;
    }
    vector<string> found;
    for (size_t i = 0; i < patterns.size(); i++) {
      string out;
      c->execout("cd " + q + " && ls -1d -- " + patterns[i] + " 2>/dev/null", out);
      StringTokenizer t(out, "\n\r");
      string f;
      while (!(f = t.next()).empty()) {
        s->each[i] += f + "\n";
        if (std::find(found.begin(), found.end(), f) == found.end()) found.push_back(f);
      }
    }
    if (found.empty()) return true;
    vector<string> full;
    for (size_t i = 0; i < found.size(); i++) full.push_back(dir + "/" + found[i]);
    if (c->sshBackend() != "") s->copied = c->copyOnLogin(false, full, s->tmp, err);
    else s->copied = RCommand::get(err, args.machine, args.remShell, args.user, "", full, s->tmp);
    return true;
  };
  bool ok = true;
  if (!remote) ok = work();
  else if (!remote("Fetching files from " + ld.machine + "...", work, ok))
    return refuse("cancelled while fetching from " + ld.machine);
  if (!ok) return refuse(s->err);

  if (listOnly) {
    StringTokenizer t(s->listing, "\n\r");
    string l;
    while (!(l = t.next()).empty()) lines.push_back("\tls\t" + l);
    return true;
  }
  if (!s->copied) return refuse("copy failed: " + s->err);
  const vector<string>& each = s->each;

  //  The code's suffix mapping, as the job store applies it, so that the
  //  file is stored under the name the job store would have given it.
  std::map<string, string> suffixes;
  if (calc->application()) suffixes = calc->application()->getSuffixMapping();
  bool all = true;
  std::set<string> stored;
  for (size_t i = 0; i < patterns.size(); i++) {
    if (each[i].empty()) {
      lines.push_back(patterns[i] + "\tnone\t");
      all = false;
      continue;
    }
    StringTokenizer t(each[i], "\n");
    string f;
    while (!(f = t.next()).empty()) {
      if (!stored.insert(f).second) continue;
      const string path = tmp + "/" + f;
      string out = f;
      size_t dot = f.rfind('.');
      if (dot != string::npos && dot != 0 && dot + 1 != f.size()) {
        std::map<string, string>::const_iterator m = suffixes.find(f.substr(dot + 1));
        if (m != suffixes.end()) out = f.substr(0, dot + 1) + m->second;
      }
      std::ifstream in(path.c_str(), std::ios::in | std::ios::binary);
      struct stat st;
      if (!in || ::stat(path.c_str(), &st) != 0) {
        lines.push_back(f + "\tno\tnot copied");
        all = false;
      } else if (!calc->putOutputFile(out, &in)) {
        lines.push_back(f + "\tno\tnot stored: " + calc->messages());
        all = false;
      } else {
        lines.push_back(out + "\tok\t" + std::to_string((long long)st.st_size));
      }
    }
  }
  return all;
}


namespace {

string shq(const string& s)
{
  string q = "'";
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\'') q += "'\\''";
    else q += s[i];
  }
  return q + "'";
}

//  A path inside the run directory, spelled without '..' or a leading '/'.
bool insideRelative(const string& p, string& why)
{
  if (p.empty() || p[0] == '/' || p.find('\n') != string::npos) {
    why = "'" + p + "' is not a path inside the run directory";
    return false;
  }
  size_t a = 0;
  while (a <= p.size()) {
    size_t b = p.find('/', a);
    if (b == string::npos) b = p.size();
    if (p.compare(a, b - a, "..") == 0) {
      why = "'" + p + "' leaves the run directory";
      return false;
    }
    a = b + 1;
  }
  return true;
}

//  A directory for the shell: "~" and "~/x" start at the login's home.
string shdir(const string& d)
{
  if (d == "~") return "\"$HOME\"";
  if (d.compare(0, 2, "~/") == 0) return "\"$HOME\"" + shq(d.substr(1));
  return shq(d);
}

//  execout() gives every line end as CR LF; as part of a value the CR would
//  become part of a file's name or number.
string unixLines(const string& text)
{
  string out;
  for (size_t i = 0; i < text.size(); i++)
    if (text[i] != '\r' || i + 1 >= text.size() || text[i + 1] != '\n') out += text[i];
  return out;
}

//  Checks one put target on the machine: its folder resolves (symbolic links
//  followed) to a place inside `dir`, the file is no link and no folder, and
//  exists only with force. A missing `dir` is made with mkdir. Prints "OK
//  <absolute path>" or "NO <reason>".
string targetScript(const string& dir, const string& rel, bool force,
                    bool mkdir, const string& missing)
{
  return "cd -P " + shdir(dir) + " 2>/dev/null || " +
         (mkdir ? "{ mkdir -p " + shdir(dir) + " 2>/dev/null && cd -P " + shdir(dir) +
                  " 2>/dev/null || { echo 'NO the directory cannot be made'; exit 0; }; }\n"
                : "{ echo " + shq("NO " + missing) + "; exit 0; }\n") +
         //  Not $(pwd -P): it drops line breaks at the end of a folder's name.
         "R=$PWD; REL=" + shq(rel) + "\n"
         "P=$(dirname \"$REL\"); B=$(basename \"$REL\")\n"
         "cd -P \"$R/$P\" 2>/dev/null || { echo \"NO the folder $P is not in the run directory\"; exit 0; }\n"
         "H=$PWD\n"
         "case \"$H\" in \"$R\"|\"$R\"/*) ;; *) echo 'NO the folder leaves the run directory'; exit 0;; esac\n"
         "T=\"$H/$B\"\n"
         "CR=$(printf '\\r')\n"
         "case \"$T\" in *'\n'*|*\"$CR\"*) echo 'NO the path has a line break in a name'; exit 0;; esac\n"
         "if [ -L \"$T\" ]; then echo \"NO $REL is a symbolic link\"; exit 0; fi\n"
         "if [ -d \"$T\" ]; then echo \"NO $REL is a folder\"; exit 0; fi\n"
         "if [ -e \"$T\" ] && [ " + string(force ? "0" : "1") + " = 1 ]; then echo \"NO $REL exists; --force replaces it\"; exit 0; fi\n"
         "printf 'OK %s\\n' \"$T\"\n";
}

}  // namespace

bool JobCatchUp::remoteAction(TaskJob* calc, const string& mode, bool force,
                              const string& to, const vector<string>& files,
                              const string& command, int seconds,
                              const LoginFn& loginFn, const RemoteFn& remote,
                              vector<string>& lines, const string& machine, bool mkdir)
{
  const bool onMachine = calc == 0;
  const string name = onMachine ? machine : calc->getName();
  string what = mode == "put" ? "put" : "run";
  for (size_t i = 0; i < files.size(); i++) what += " " + files[i];
  if (mode == "put" && !to.empty()) what += " into " + to;
  if (mode == "run") what += " " + command;
  string summary;                   // the result as the run log gets it
  auto record = [&]() {
    try {
      TDateTime date;
      const string entry = ActivityLog::entry(ActivityLog::INFO, "ecce-remote",
          date, (what + (force ? " (--force)" : "") + (mkdir ? " (--mkdir)" : "") +
                 ": " + summary).c_str());
      if (calc) {
        calc->appendJobLogCreating("ecce-remote", entry.c_str());
      } else {
        //  A machine has no run log: its uses go in the user's own file.
        std::ofstream log((string(Ecce::realUserPrefPath()) + "machine_remote.log").c_str(),
                          std::ios::app);
        log << "machine " << machine << ": " << entry;
        if (entry.empty() || entry[entry.size() - 1] != '\n') log << "\n";
      }
    } catch (...) {}
  };
  auto refuse = [&](const string& why) {
    lines.push_back(name + "\tno\t" + why);
    summary = "refused: " + why;
    record();
    return false;
  };

  Launchdata ld;
  string dir;
  if (onMachine) {
    ld.machine = machine;
    dir = mode == "put" ? to : string();
    if (machine.empty()) return refuse("no machine");
    if (mode == "put" && dir.empty()) return refuse("no directory to put the files in");
  } else {
    ld = calc->launchdata();
    dir = calc->jobdata().jobpath;
  }
  if (!onMachine && (ld.machine.empty() || dir.empty()))
    return refuse("not launched: no run directory is recorded");
  const ResourceDescriptor::RUNSTATE st = onMachine ? ResourceDescriptor::STATE_COMPLETED
                                                    : calc->getState();
  if (!force && (st == ResourceDescriptor::STATE_SUBMITTED ||
                 st == ResourceDescriptor::STATE_RUNNING ||
                 st == ResourceDescriptor::STATE_WAITING))
    return refuse("the job is still running; --force acts anyway");
  string why;
  string folder = (to.empty() || onMachine) ? "." : to;
  if (mode == "put") {
    if (files.empty()) return refuse("no file to put");
    if (folder != "." && !insideRelative(folder, why)) return refuse(why);
    //  The answer about a target is one line: a break in it names another file.
    if ((dir + folder).find_first_of("\r\n") != string::npos)
      return refuse("a directory with a line break in its name is not supported");
    for (size_t i = 0; i < files.size(); i++)
      if (files[i].substr(files[i].rfind('/') + 1).find_first_of("\r\n") != string::npos)
        return refuse("a file name with a line break is not supported");
    for (size_t i = 0; i < files.size(); i++)
      if (files[i].find_first_of("*?[") != string::npos)
        return refuse("'" + files[i] + "': a file name with * ? [ is not supported");
  } else if (command.empty()) {
    return refuse("no command");
  }

  RCommandLogin args;
  RCommand* conn = 0;
  if (!(onMachine ? loginForMachine(machine, args, why) : loginFor(calc, args, why)))
    return refuse(why);
  if (loginFn ? !loginFn(args, conn, why) : !(conn = args.open())) {
    if (why.empty()) why = "could not log in to " + ld.machine;
    return refuse(why);
  }
  //  As in fetchFiles: the work may outlive a Cancel and this call.
  struct Shared {
    std::unique_ptr<RCommand> c;
    vector<string> lines;
    string summary;
    bool all = true;
  };
  auto s = std::make_shared<Shared>();
  s->c.reset(conn);
  std::function<bool()> work = [s, mode, force, to, files, command, seconds, mkdir,
                                onMachine, name, ld, dir, folder, args]() {
    RCommand *c = s->c.get();
    vector<string>& lines = s->lines;
    string& summary = s->summary;
    bool& all = s->all;
    if (mode == "run") {
      const int limit = seconds > 0 ? seconds : 60;
      //  Output and error go to files so that they come back apart, with the
      //  exit code of the command itself; base64 keeps any bytes intact.
      const long cap = 256 * 1024;
      const string lim = std::to_string(limit), capS = std::to_string(cap);
      string sc = (dir.empty() ? string() : "cd -P " + shdir(dir) + " 2>/dev/null || { echo 'NO the run directory is missing'; exit 0; }\n") +
                  "T=$(mktemp -d \"${TMPDIR:-/tmp}/ecce-remote.XXXXXX\") || { echo 'NO no scratch folder'; exit 0; }\n"
                  "if command -v timeout >/dev/null 2>&1; then\n"
                  "  timeout -k 5 " + lim + " sh -c " + shq(command) + " >\"$T/o\" 2>\"$T/e\" </dev/null\n"
                  "else sh -c " + shq(command) + " >\"$T/o\" 2>\"$T/e\" </dev/null; fi\n"
                  "RC=$?\n"
                  "echo \"RC $RC\"\n"
                  "echo \"OUT $(wc -c <\"$T/o\" | tr -d ' ')\"; head -c " + capS + " \"$T/o\" | base64 | tr -d '\\n'; echo\n"
                  "echo \"ERR $(wc -c <\"$T/e\" | tr -d ' ')\"; head -c " + capS + " \"$T/e\" | base64 | tr -d '\\n'; echo\n"
                  "rm -rf \"$T\"\n";
      string out;
      c->execout(sc, out, "", limit + 40);
      if (c->timedOut()) {
        lines.push_back(name + "\tno\tno answer from " + ld.machine + " within the time limit");
        summary = "no answer within the time limit";
        all = false;
        return true;
      }
      out = unixLines(out);
      //  Keep empty rows: an empty output is an empty base64 line.
      vector<string> rows;
      size_t a = 0;
      while (a < out.size()) {
        size_t b = out.find('\n', a);
        if (b == string::npos) b = out.size();
        rows.push_back(out.substr(a, b - a));
        a = b + 1;
      }
      if (!rows.empty() && rows[0].compare(0, 3, "NO ") == 0) {
        lines.push_back(name + "\tno\t" + rows[0].substr(3));
        summary = "refused: " + rows[0].substr(3);
        all = false;
        return true;
      }
      if (rows.size() < 5 || rows[0].compare(0, 3, "RC ") != 0 ||
          rows[1].size() < 4 || rows[3].size() < 4) {
        lines.push_back(name + "\tno\tunexpected answer from " + ld.machine);
        summary = "unexpected answer";
        all = false;
        return true;
      }
      const string rc = rows[0].substr(3), outLen = rows[1].substr(4),
                   errLen = rows[3].substr(4);
      lines.push_back(name + "\tok\t" + rc);
      lines.push_back("\tout\t" + rows[2]);
      lines.push_back("\terr\t" + rows[4]);
      if (rc == "124" || rc == "137") lines.push_back("\ttimeout\t1");
      summary = "exit " + rc + ", " + outLen + " bytes out, " + errLen + " bytes error" +
                (rc == "124" ? ", stopped by the time limit of " + lim + " s" : "");
      return true;
    }
    vector<string> done;
    for (size_t i = 0; i < files.size() && all; i++) {
      const string& f = files[i];
      size_t slash = f.rfind('/');
      const string base = slash == string::npos ? f : f.substr(slash + 1);
      const string rel = folder == "." ? base : folder + "/" + base;
      struct stat sb;
      if (::stat(f.c_str(), &sb) != 0 || !S_ISREG(sb.st_mode)) {
        lines.push_back(base + "\tno\tnot a readable file here");
        done.push_back(base + " not a file");
        all = false;
        break;
      }
      string chk;
      c->execout(targetScript(dir, rel, force, onMachine && mkdir,
                              onMachine ? "the directory " + to + " does not exist on " +
                                          ld.machine + "; --mkdir makes it"
                                        : string("the run directory is missing")),
                 chk, "", 60);
      chk = unixLines(chk);
      const string row = chk.substr(0, chk.find('\n'));
      if (row.compare(0, 3, "OK ") != 0) {
        const string r = row.compare(0, 3, "NO ") == 0 ? row.substr(3) : "cannot check the target on " + ld.machine;
        lines.push_back(base + "\tno\t" + r);
        done.push_back(base + " refused: " + r);
        all = false;
        break;
      }
      const string target = row.substr(3);
      string err;
      bool ok;
      if (c->sshBackend() != "") ok = c->copyOnLogin(true, vector<string>(1, f), target, err);
      else ok = RCommand::put(err, args.machine, args.remShell, args.user, "", vector<string>(1, f), target);
      if (ok) {
        string sz;
        c->execout("wc -c <" + shq(target), sz, "", 60);
        sz = unixLines(sz);
        while (!sz.empty() && (sz.back() == '\n' || sz.back() == ' ')) sz.pop_back();
        while (!sz.empty() && sz[0] == ' ') sz.erase(0, 1);
        ok = sz == std::to_string((long long)sb.st_size);
      }
      if (!ok) {
        const string r = "copy failed" + (err.empty() ? string() : ": " + err);
        lines.push_back(base + "\tno\t" + r);
        done.push_back(base + " " + r);
        all = false;
        break;
      }
      lines.push_back(rel + "\tok\t" + std::to_string((long long)sb.st_size));
      done.push_back(rel + " " + std::to_string((long long)sb.st_size) + " bytes");
    }
    for (size_t i = 0; i < done.size(); i++) summary += (i ? "; " : "") + done[i];
    return true;
  };
  bool ok = true, all = false;
  auto finished = [&]() {
    lines.insert(lines.end(), s->lines.begin(), s->lines.end());
    summary = s->summary;
    all = s->all;
  };
  if (!remote) { ok = work(); finished(); }
  else if (remote((mode == "put" ? "Putting files on " : "Running a command on ") + ld.machine + "...", work, ok)) finished();
  else {
    lines.push_back(name + "\tno\tcancelled while working on " + ld.machine);
    summary = "cancelled";
  }
  record();
  return all && ok;
}
