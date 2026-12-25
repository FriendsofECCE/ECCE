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
  const vector<string> stored = storedOutputs(calc);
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
    if (!remote) ok = work();
    else if (!remote("Copying the job monitor to " + machine + "...", work, ok)) {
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
    if (ptask && !*none && !ptask->deleteProperties()) {
      message = "Unable to delete existing output properties";
      leaveWaiting(calc, message);
      return false;
    }
    // Run logs of monitor errors are kept for debugging.
    if (state != ResourceDescriptor::STATE_FAILED)
      calc->removeJobLog();
    if (!*none) calc->removeOutputFiles();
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
      // Removed or renamed meanwhile; nothing left to catch up.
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
      !sh.execout(script + " " + RCommand::quotePath(file), out))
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
  std::shared_ptr<RCommand> c(conn);

  string tmp = TempStorage::systemTempDir() + "/ecce-fetch-XXXXXX";
  vector<char> tbuf(tmp.begin(), tmp.end());
  tbuf.push_back(0);
  if (!listOnly && !mkdtemp(&tbuf[0])) return refuse("cannot create a scratch folder");
  tmp = &tbuf[0];
  auto cleanup = [&]() {
    std::error_code ec;
    if (!listOnly) ecce::fs::remove_all(tmp, ec);
  };

  string err, listing;
  vector<string> each(patterns.size());    // names matched per pattern
  bool copied = true;
  std::function<bool()> work = [&]() {
    string q = RCommand::quotePath(dir);
    if (listOnly) {
      if (!c->execout("ls -la -- " + q, listing)) { err = "cannot list " + dir; return false; }
      return true;
    }
    vector<string> found;
    for (size_t i = 0; i < patterns.size(); i++) {
      string out;
      c->execout("cd " + q + " && ls -1d -- " + patterns[i] + " 2>/dev/null", out);
      StringTokenizer t(out, "\n\r");
      string f;
      while (!(f = t.next()).empty()) {
        each[i] += f + "\n";
        if (std::find(found.begin(), found.end(), f) == found.end()) found.push_back(f);
      }
    }
    if (found.empty()) return true;
    vector<string> full;
    for (size_t i = 0; i < found.size(); i++) full.push_back(dir + "/" + found[i]);
    if (c->sshBackend() != "") copied = c->copyOnLogin(false, full, tmp, err);
    else copied = RCommand::get(err, args.machine, args.remShell, args.user, "", full, tmp);
    return true;
  };
  bool ok = true;
  if (!remote) ok = work();
  else if (!remote("Fetching files from " + ld.machine + "...", work, ok))
    return refuse("cancelled while fetching from " + ld.machine);
  if (!ok) { cleanup(); return refuse(err); }

  if (listOnly) {
    StringTokenizer t(listing, "\n\r");
    string l;
    while (!(l = t.next()).empty()) lines.push_back("\tls\t" + l);
    return true;
  }
  if (!copied) { cleanup(); return refuse("copy failed: " + err); }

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
  cleanup();
  return all;
}
