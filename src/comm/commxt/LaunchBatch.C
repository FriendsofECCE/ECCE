#include <algorithm>
#include <climits>
#include <cstdio>

#include "comm/Launch.H"
#include "comm/LaunchBatch.H"
#include "comm/RCommand.H"
#include "dsm/ActivityLog.H"
#include "dsm/EDSI.H"
#include "dsm/JCode.H"
#include "dsm/VDoc.H"
#include "util/TDateTime.H"
#include "dsm/MachinePreferences.H"
#include "dsm/MdTask.H"
#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/TaskJob.H"
#include "dsm/AllocationProfiles.H"
#include "util/EcceMap.H"
#include "util/CpuCores.H"
#include "util/Ecce.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"
#include "util/TypedFile.H"

using std::string;
using std::vector;

bool LaunchBatch::wallTimeRequired(MachinePreferences *prefs)
{
  if (!prefs->isOptionSupported("TL") || !prefs->isOptionSupported("Q"))
    return false;
  const QueueManager *qm = QueueManager::lookup(prefs->getItemKey());
  return qm && qm->queueMgrName() != "Shell";
}


string LaunchBatch::queueWithoutScheduler(const string& machine,
                                          const string& queue)
{
  if (queue.empty()) return "";
  const QueueManager *qm = QueueManager::lookup(machine);
  if (qm && qm->queueMgrName() != "Shell") return "";
  return "queue " + queue + " was asked for, but ECCE knows no scheduler on " +
         machine + ", so the job would run directly on it: set the scheduler "
         "and its queues on the Queues tab of Register Machines, or launch "
         "without a queue";
}


bool LaunchBatch::noWallTime(const string& maxwall)
{
  int days = 0, hours = 0, mins = 0;
  sscanf(maxwall.c_str(), "%d %d:%d", &days, &hours, &mins);
  return days == 0 && hours == 0 && mins == 0;
}


// The value the Launcher would show (WxLauncher::refreshWallTime): the
// machine's last one, else the queue's default, else two hours, within the
// queue's limit; a calculation prepared without opening the Launcher has none.
string LaunchBatch::defaultWallTime(MachinePreferences *prefs,
                                    const string& queue)
{
  long value = prefs->getMaxWallTime(), dflt = 120, max = 0;
  RefMachine *rm = prefs->getRegisteredMachine();
  const QueueManager *qm = rm ? QueueManager::lookup(rm->refname()) : 0;
  const Queue *q = qm ? qm->queue(queue) : 0;
  if (q) {
    if (q->runLimit() > 0) max = q->runLimit();
    if (q->defRun() > 0) dflt = q->defRun();
  }
  if (value <= 0) value = dflt;
  if (max > 0 && value > max) value = max;
  char buf[32];
  snprintf(buf, sizeof buf, "%ld %ld:%ld:00", value/1440, value%1440/60, value%60);
  return buf;
}


static string wallMinutes(const string& w)
{
  int d = 0, h = 0, m = 0;
  sscanf(w.c_str(), "%d %d:%d", &d, &h, &m);
  return std::to_string(d*24 + h) + ":" + (m < 10 ? "0" : "") + std::to_string(m) + " h";
}

static string memGB(unsigned long mb)
{
  char b[32];
  snprintf(b, sizeof b, "%g", mb/1024.0);
  return b;
}

static string dash(const string& s) { return s.empty() ? "-" : s; }

LaunchBatch::Target::Target() : procs(0), gpus(-1) {}

vector<string> LaunchBatch::profileNames(const string& machine)
{
  MachinePreferences *prefs = MachinePreferences::lookup(machine);
  return prefs ? prefs->profileNames() : vector<string>();
}

// Another machine: queue, cores, memory and wall time are kept where the
// machine's queue allows them; account and directories are the profile's.
static void carryOver(TaskJob *task, Launchdata& l,
                      const LaunchBatch::Target& given, string& changes,
                      string& problem, vector<string>& notes)
{
  LaunchBatch::Target target = given;
  if (target.machine.empty()) target.machine = l.machine;
  MachinePreferences *prefs = MachinePreferences::lookup(target.machine);
  RefMachine *rm = prefs ? prefs->getRegisteredMachine() : 0;
  if (!rm) {
    problem = "machine \"" + target.machine + "\" is not registered here";
    return;
  }
  const JCode *app = task->application();
  string code = app ? app->getCodeName() : "";
  if (!code.empty() && !rm->offersCode(code)) {
    problem = "code " + code + " is not registered on " + target.machine;
    return;
  }
  problem = LaunchBatch::queueWithoutScheduler(target.machine, target.queue);
  if (!problem.empty()) return;
  const Launchdata old = l;
  //  The limits that were applied come first: the Organizer column is narrow.
  vector<string> ch, where;
  if (old.machine != target.machine)
    where.push_back("machine " + dash(old.machine) + " \xE2\x86\x92 " + target.machine);

  vector<string> names = prefs->profileNames();
  string pname = target.profile;
  if (std::find(names.begin(), names.end(), pname) == names.end())
    pname = AllocationProfiles::defaultName();
  AllocationProfiles::Profile prof = prefs->getProfile(pname);
  l.machine = target.machine;
  l.profile = AllocationProfiles::isDefault(pname) ? "" : pname;
  if (l.profile != old.profile)
    where.push_back("profile " + dash(old.profile.empty() ? "Default" : old.profile) +
                 " \xE2\x86\x92 " + pname);
  l.account = prefs->isOptionSupported("AA") ? prof.account : "";
  if (l.account != old.account)
    where.push_back("account " + dash(old.account) + " \xE2\x86\x92 " + dash(l.account));
  l.rundir = prof.rundir;
  l.scratchdir = prof.scratchdir;
  if (l.rundir != old.rundir)
    where.push_back("run directory " + dash(old.rundir) + " \xE2\x86\x92 " + dash(l.rundir));
  l.remoteShell = prefs->getRemoteShell();
  l.user = prefs->isOptionSupported("UN") ? prefs->getUsername() : "";

  const QueueManager *qm = QueueManager::lookup(rm->refname());
  const Queue *q = 0;
  if (prefs->isOptionSupported("Q")) {
    const ESQHDict *queues = qm ? qm->queues() : 0;
    string dflt = prof.queue.empty() ? prefs->getQueueName() : prof.queue;
    if (queues && !queues->empty()) {
      if (dflt.empty() || !queues->count(dflt)) dflt = queues->begin()->first;
      l.queue = queues->count(old.queue) ? old.queue : dflt;
      if (!target.queue.empty()) {
        if (queues->count(target.queue)) l.queue = target.queue;
        else notes.push_back("queue " + target.queue + " is not on " +
                             target.machine + ": using " + l.queue);
      } else if (!queues->count(old.queue)) {
        notes.push_back(string(old.queue.empty() ? "no queue stored"
                                                 : "queue " + old.queue + " is not on " + target.machine) +
                        ": using " + l.queue);
      }
      q = qm->queue(l.queue);
    } else {
      l.queue = !target.queue.empty() ? target.queue
                                      : (old.queue.empty() ? dflt : old.queue);
      // Another machine's queue says nothing about one without a scheduler.
      if (target.queue.empty() && old.machine != target.machine &&
          (!qm || qm->queueMgrName() == "Shell"))
        l.queue = dflt;
      if (target.queue.empty() && old.queue.empty() && !l.queue.empty())
        notes.push_back("no queue stored: using " + dash(l.queue));
    }
    if (l.queue != old.queue)
      ch.push_back("queue " + dash(old.queue) + " \xE2\x86\x92 " + dash(l.queue));
  } else {
    l.queue = "";
    l.priority = StringConverter::toString(prefs->getPriority());
  }

  unsigned long maxP = ULONG_MAX, minP = 1;
  if (rm->proccount() > 0) maxP = rm->proccount();
  if (q) {
    if (q->maxProcessors() > 0) maxP = std::min<unsigned long>(maxP, q->maxProcessors());
    minP = std::max<unsigned long>(minP, q->minProcessors());
  }
  if (old.totalprocs > 0) {
    l.totalprocs = std::max(std::min(old.totalprocs, maxP), std::min(minP, maxP));
    if (l.totalprocs != old.totalprocs)
      ch.push_back(std::to_string(old.totalprocs) + " \xE2\x86\x92 " +
                   std::to_string(l.totalprocs) + " cores");
  }
  if (prefs->isOptionSupported("Q")) {
    l.nodes = old.nodes;
    if (rm->nodes() > 0 && l.nodes > rm->nodes()) l.nodes = rm->nodes();
    if (l.totalprocs > 0 && l.nodes > l.totalprocs) l.nodes = l.totalprocs;
    if (l.nodes != old.nodes)
      ch.push_back("nodes " + std::to_string(old.nodes) + " \xE2\x86\x92 " +
                   std::to_string(l.nodes));
  } else {
    l.nodes = 1;
  }

  l.maxmemory = prefs->isOptionSupported("MM") ? old.maxmemory : 0;
  if (q && l.maxmemory > 0 && q->memLimit() > 0 && q->memLimit() < (unsigned)INT_MAX &&
      l.maxmemory > q->memLimit())
    l.maxmemory = q->memLimit();
  if (l.maxmemory != old.maxmemory)
    ch.push_back("memory " + memGB(old.maxmemory) + " \xE2\x86\x92 " +
                 memGB(l.maxmemory) + " GB");
  l.minscratch = prefs->isOptionSupported("SS") ? old.minscratch : 0;

  string wantWall = old.maxwall;
  if (!target.wall.empty()) {
    wantWall = LaunchBatch::parseWall(target.wall);
    if (wantWall.empty()) {
      wantWall = old.maxwall;
      notes.push_back("wall time \"" + target.wall + "\" is not understood: keeping " +
                      wallMinutes(old.maxwall));
    }
  }
  if (!prefs->isOptionSupported("TL")) {
    l.maxwall = "0 0:0";
  } else if (!LaunchBatch::noWallTime(wantWall)) {
    l.maxwall = wantWall;
    int d = 0, h = 0, m = 0;
    sscanf(wantWall.c_str(), "%d %d:%d", &d, &h, &m);
    long mins = d*1440L + h*60L + m;
    if (q && q->runLimit() > 0 && mins > (long)q->runLimit()) {
      mins = q->runLimit();
      notes.push_back("wall time cut to the queue limit " + wallMinutes(std::to_string(mins/1440) + " " +
                      std::to_string(mins%1440/60) + ":" + std::to_string(mins%60)));
      char b[32];
      snprintf(b, sizeof b, "%ld %ld:%ld", mins/1440, mins%1440/60, mins%60);
      l.maxwall = b;
    }
  }
  if (l.maxwall != old.maxwall && !(LaunchBatch::noWallTime(l.maxwall) &&
                                    LaunchBatch::noWallTime(old.maxwall)))
    ch.push_back("wall time " + wallMinutes(old.maxwall) + " \xE2\x86\x92 " +
                 wallMinutes(l.maxwall));

  ch.insert(ch.end(), where.begin(), where.end());
  for (size_t i = 0; i < ch.size(); i++) changes += (i ? "; " : "") + ch[i];
}

string LaunchBatch::parseWall(const string& text)
{
  int d = 0, h = 0, m = 0;
  char junk;
  long mins;
  if (sscanf(text.c_str(), "%d %d:%d%c", &d, &h, &m, &junk) == 3 && d >= 0 && h >= 0 && m >= 0)
    mins = d*1440L + h*60L + m;
  else if (sscanf(text.c_str(), "%d:%d%c", &h, &m, &junk) == 2 && h >= 0 && m >= 0)
    mins = h*60L + m;
  else if (sscanf(text.c_str(), "%ld%c", &mins, &junk) == 1 && mins >= 0)
    ;
  else
    return "";
  char buf[48];
  snprintf(buf, sizeof buf, "%ld %ld:%ld", mins/1440, mins%1440/60, mins%60);
  return buf;
}

//  The core limits the Launcher enforces for this machine and queue.
static void procLimits(RefMachine *rm, const string& queue,
                       unsigned long& minP, unsigned long& maxP, unsigned long& dflt)
{
  minP = 1;
  maxP = rm->proccount() > 0 ? rm->proccount() : ULONG_MAX;
  dflt = 0;
  const QueueManager *qm = QueueManager::lookup(rm->refname());
  const Queue *q = (qm && !queue.empty()) ? qm->queue(queue) : 0;
  if (!q) return;
  if (q->maxProcessors() > 0) maxP = std::min<unsigned long>(maxP, q->maxProcessors());
  minP = std::max<unsigned long>(minP, q->minProcessors());
  dflt = q->defProcessors();
}

LaunchBatch::Plan LaunchBatch::plan(TaskJob *task, const Target& target)
{
  Plan p;
  if (!task) { p.problem = "not a calculation"; return p; }
  p.name = task->getName();
  p.url = task->getURL().toString();
  Launchdata l = task->launchdata();
  p.machine = l.machine;
  p.queue = l.queue;
  p.wall = l.maxwall;
  p.procs = l.totalprocs;
  p.data = l;

  ResourceDescriptor::RUNSTATE state = task->getState();
  if (state != ResourceDescriptor::STATE_READY &&
      state != ResourceDescriptor::STATE_CREATED) {
    p.problem = "not ready (already submitted or finished)";
    return p;
  }
  {
    const string waits = Launch::waitsFor(task);
    if (!waits.empty()) { p.problem = "waits for " + waits; return p; }
  }
  const Launchdata stored = l;
  vector<string> notes;
  if (target.any()) {
    carryOver(task, l, target, p.changes, p.problem, notes);
    if (!p.problem.empty()) return p;
    p.retarget = true;
    p.data = l;
    p.machine = l.machine;
    p.queue = l.queue;
    p.wall = l.maxwall;
    p.procs = l.totalprocs;
  }
  if (l.machine.empty()) { p.problem = "no machine stored"; return p; }
  MachinePreferences *prefs = MachinePreferences::lookup(l.machine);
  RefMachine *rgst = prefs ? prefs->getRegisteredMachine() : 0;
  if (!prefs || !rgst) {
    p.problem = "machine \"" + l.machine + "\" is not registered here";
    return p;
  }
  // A run directory nobody set is not a reason to refuse a job on this
  // computer: the Launch panel fills in this same default and saves it the
  // first time it is opened, so only a launch that never opens the panel
  // (ecce-rerun, a script, a test hook) ever saw the empty value.  A remote
  // machine still refuses: a path on someone else's computer is not ours
  // to invent.
  if (l.rundir.empty() && rgst &&
      !RCommand::isRemote(rgst->fullname(), l.remoteShell, l.user)) {
    l.rundir = string(Ecce::realUserHome()) + "/ecce-runs";
    p.data.rundir = l.rundir;
    p.filled = true;
    notes.push_back("no run directory stored: using " + l.rundir);
  }
  if (l.rundir.empty()) { p.problem = "no run directory stored"; return p; }
  // Without it ssh would log in with the name on this computer.
  if (l.user.empty() && prefs->isOptionSupported("UN") &&
      prefs->getUsername().empty() && !rgst->noRemoteAccess() &&
      RCommand::isRemote(rgst->fullname(), l.remoteShell, l.user)) {
    p.problem = "no user name for " + l.machine;
    return p;
  }
  if (prefs->isOptionSupported("AA") && l.account.empty() &&
      prefs->getAllocationAccount().empty())
    notes.push_back("no project (account) set for " + l.machine);
  if (target.procs > 0) {
    unsigned long minP, maxP, dflt;
    procLimits(rgst, l.queue, minP, maxP, dflt);
    if (target.procs < minP || target.procs > maxP) {
      p.problem = "procs=" + std::to_string(target.procs) + " is outside the limits of " +
                  (l.queue.empty() ? l.machine : "queue " + l.queue) + " (" +
                  std::to_string(minP) + " to " +
                  (maxP == ULONG_MAX ? string("any") : std::to_string(maxP)) + " cores)";
      return p;
    }
    if (l.totalprocs > 0 && l.totalprocs != target.procs)
      notes.push_back("cores " + std::to_string(l.totalprocs) + " \xE2\x86\x92 " +
                      std::to_string(target.procs));
    l.totalprocs = target.procs;
    p.data.totalprocs = l.totalprocs;
    p.procs = l.totalprocs;
    p.filled = true;
  } else if (l.totalprocs == 0 && !target.machine.empty()) {
    //  The Launcher's own default for this machine.
    unsigned long minP, maxP, dflt;
    procLimits(rgst, l.queue, minP, maxP, dflt);
    unsigned long n = prefs->getProcessors() > 0 ? prefs->getProcessors() : 0;
    if (n == 0) {
      if (l.machine == "localhost" && !prefs->isOptionSupported("Q")) n = CpuCores::physical();
      else if (dflt > 0) n = dflt;
      else n = std::max<unsigned long>(minP, maxP == ULONG_MAX ? 1 : maxP / 2);
    }
    n = std::min(std::max(n, minP), maxP);
    l.totalprocs = n;
    p.data.totalprocs = n;
    p.procs = n;
    p.filled = true;
    notes.push_back("no core count stored: using " + std::to_string(n) + ", the machine's default");
  }
  if (l.totalprocs == 0) { p.problem = "no core count stored"; return p; }
  // This computer has no login node: a queue left over there does no harm.
  if (l.machine != "localhost")
    p.problem = queueWithoutScheduler(l.machine, l.queue);
  if (!p.problem.empty()) return p;
  //  Checked for every launch, not only with gpus=: a stored request moved
  //  to a queue with fewer GPUs would otherwise be submitted as stored.
  if (target.gpus >= 0 || l.gpus > 0) {
    const QueueManager *qm = QueueManager::lookup(l.machine);
    const Queue *q = (qm && !l.queue.empty()) ? qm->queue(l.queue) : 0;
    const unsigned long want = target.gpus >= 0 ? (unsigned long)target.gpus : l.gpus;
    if (q && q->hasGpus() && want > q->maxGpus()) {
      p.problem = (target.gpus >= 0 ? "gpus=" : "stored GPUs ") +
                  std::to_string(want) + " is more than queue " +
                  l.queue + " allows (" + std::to_string(q->maxGpus()) + ")";
      return p;
    }
  }
  if (target.gpus >= 0) {
    const QueueManager *qm = QueueManager::lookup(l.machine);
    const Queue *q = (qm && !l.queue.empty()) ? qm->queue(l.queue) : 0;
    if (target.gpus > 0 && !(q && q->hasGpus()))
      notes.push_back((l.queue.empty() ? "machine " + l.machine : "queue " + l.queue) +
                      " has no GPUs registered; requesting them anyway");
    if (q && target.gpus > 0 && !target.gpuType.empty() && !q->gpuTypes().empty()) {
      const string types = " " + q->gpuTypes() + " ";
      if (types.find(" " + target.gpuType + " ") == string::npos)
        notes.push_back("GPU type " + target.gpuType + " is not among queue " +
                        l.queue + "'s (" + q->gpuTypes() + ")");
    }
    if (l.gpus != (unsigned long)target.gpus || l.gpuType != target.gpuType)
      notes.push_back("GPUs " + std::to_string(target.gpus) +
                      (target.gpuType.empty() ? "" : " " + target.gpuType));
    l.gpus = (unsigned long)target.gpus;
    l.gpuType = target.gpus > 0 ? target.gpuType : "";
    p.data.gpus = l.gpus;
    p.data.gpuType = l.gpuType;
    p.filled = true;
  }
  // A stored 0 is "unset" (an empty-created calculation); gensub divides by it.
  if (l.nodes == 0) {
    l.nodes = 1;
    p.data.nodes = 1;
    p.filled = true;
    notes.push_back("no node count stored: using 1");
  }
  if (prefs->isOptionSupported("Q") && l.queue.empty()) {
    p.problem = "no queue stored";
    return p;
  }
  if (wallTimeRequired(prefs) && noWallTime(l.maxwall)) {
    p.wall = defaultWallTime(prefs, l.queue);
    notes.push_back("no wall time stored: using " + wallMinutes(p.wall));
  }
  {
    //  Without TL no time limit reaches the job script; Slurm then shows
    //  UNLIMITED. The wall time asked for is the override, else the stored one.
    string want = target.wall.empty() ? stored.maxwall : LaunchBatch::parseWall(target.wall);
    if (!prefs->isOptionSupported("TL") && !want.empty() && !noWallTime(want))
      notes.push_back("machine " + l.machine + " does not pass a time limit: wall time " +
                      wallMinutes(want) + " is not applied");
  }
  {
    // A timed-out submit may have queued the job; launching again runs it twice.
    const string u = task->getProp(VDoc::getEcceNamespace() + ":submituncertain");
    if (!u.empty()) notes.push_back("may already be in the queue: " + u);
  }
  for (size_t i = 0; i < notes.size(); i++) p.notes += (i ? "; " : "") + notes[i];
  p.ready = true;
  return p;
}

bool LaunchBatch::storeTarget(TaskJob *task, const Plan& plan)
{
  return (!plan.retarget && !plan.filled) || task->launchdata(plan.data);
}

bool LaunchBatch::storeRunDirectory(TaskJob *task)
{
  Launchdata l = task->launchdata();
  Jobdata j;
  j.jobpath = l.rundir + TempStorage::getJobRunDirectoryPath(task->getURL());
  return task->jobdata(j);
}

static void setReason(TaskJob *task, const string& reason)
{
  vector<MetaDataResult> r(1);
  r[0].name = VDoc::getEcceNamespace() + ":runStatusReason";
  r[0].value = reason;
  task->addProps(r);
  task->notifyProperty("runStatusReason", reason);
}

void LaunchBatch::recordFailure(TaskJob *task, const string& reason)
{
  if (!task || reason.empty()) return;
  //  Recording must never turn a failed submit into a crash, and the reason
  //  must not depend on the run log being writable.
  try { setReason(task, reason); } catch (...) {}
  try {
    //  The job store opens the run log only once a job runs.
    TDateTime date;
    string entry = ActivityLog::entry(ActivityLog::ERROR, "Job submission failed",
                                      date, reason.c_str());
    task->appendJobLogCreating("eccejobstore", entry.c_str());
  } catch (...) {}
}

void LaunchBatch::clearFailure(TaskJob *task)
{
  if (!task) return;
  const string ns = VDoc::getEcceNamespace();
  if (!task->getProp(ns + ":submituncertain").empty()) {
    vector<MetaDataResult> r(1);
    r[0].name = ns + ":submituncertain";
    r[0].value = "";
    try { task->addProps(r); } catch (...) {}
  }
  if (task->getProp(ns + ":runStatusReason").empty()) return;
  try { setReason(task, ""); } catch (...) {}
}

void LaunchBatch::queueArgs(const Launchdata& l, EcceMap& kv)
{
  const QueueManager *qm = QueueManager::lookup(l.machine);
  const Queue *q = qm ? qm->queue(l.queue) : 0;
  if (!q) return;
  //  Newlines as a literal \n: the param file is one value per line.
  string r = q->requestLines(), enc;
  for (size_t i = 0; i < r.size(); i++)
    if (r[i] == '\n') enc += "\\n"; else enc += r[i];
  kv["##requestlines##"] = enc;
  //  GPUs go out as stored; a queue without GPUs still passes them on,
  //  since the launch has already warned.
  if (l.gpus > 0) {
    kv["##gpus##"] = std::to_string(l.gpus);
    kv["##gputype##"] = l.gpuType;
    kv["##gpurequest##"] = q->gpuRequest();
  }
}

void LaunchBatch::buildArgs(TaskJob *task, EcceMap& kv)
{
  Launchdata l = task->launchdata();
  MachinePreferences *prefs = MachinePreferences::lookup(l.machine);
  char buf[32];

  TypedFile f;
  task->getDataFile(JCode::PRIMARY_INPUT, f);     kv["##input##"] = f.name();
  task->getDataFile(JCode::PARSE_OUTPUT, f);      kv["##parse##"] = f.name();
  task->getDataFile(JCode::PRIMARY_OUTPUT, f);    kv["##output##"] = f.name();
  task->getDataFile(JCode::PROPERTY_OUTPUT, f);   kv["##property##"] = f.name();
  task->getDataFile(JCode::AUXILIARY_OUTPUT, f);  kv["##auxiliary##"] = f.name();
  if (MdTask *md = dynamic_cast<MdTask*>(task)) {
    try {
      kv["##output_frag##"] = md->getOutputFragmentName();
      kv["##restart##"] = md->getRestartName();
      kv["##md_output##"] = md->getMdOutputName();
      kv["##topology##"] = md->getTopologyName();
    } catch (...) {}
  }
  kv["##title##"] = task->getName();

  if (prefs && prefs->isOptionSupported("Q")) {
    kv["##queue##"] = l.queue;
    queueArgs(l, kv);
    if (prefs->isOptionSupported("AA"))
      //  The account the calculation was launched with; the machine's
      //  current one only for calculations stored before it was recorded.
      kv["##account_no##"] = l.account.empty() ? prefs->getAllocationAccount()
                                               : l.account;
    if (prefs->isOptionSupported("MM"))
      kv["##maxmemory##"] = StringConverter::toString((size_t)l.maxmemory);
    if (prefs->isOptionSupported("SS"))
      kv["##minscratch##"] = StringConverter::toString((size_t)l.minscratch);
    if (prefs->isOptionSupported("TL")) {
      int days = 0, hours = 0, mins = 0;
      sscanf(l.maxwall.c_str(), "%d %d:%d:00", &days, &hours, &mins);
      hours += days*24;
      snprintf(buf, sizeof buf, "%d:%d:00", hours, mins);
      kv["##wall_clock_time##"] = buf;
      snprintf(buf, sizeof buf, "%d", days*86400 + hours*3600 + mins*60);
      kv["##wall_clock_seconds##"] = buf;
      snprintf(buf, sizeof buf, "%d:%d", hours, mins);
      kv["##wall_clock_hrmin##"] = buf;
    }
  }
  snprintf(buf, sizeof buf, "%lu", l.totalprocs);  kv["##numProcs##"] = buf;
  snprintf(buf, sizeof buf, "%lu", l.nodes);       kv["##numNodes##"] = buf;
  snprintf(buf, sizeof buf, "%lu", l.threads > 0 ? l.threads : 1UL);
  kv["##threads##"] = buf;
  if (prefs && prefs->isOptionSupported("SD")) kv["##scratch##"] = l.scratchdir;
  kv["##runDir##"] = task->jobdata().jobpath;

  string nice;
  if (l.priority != "" && l.priority != "0") {
    nice = "nice";
    if (l.priority != "10") nice += " -" + l.priority;
  }
  kv["##priority##"] = nice;
}

LaunchBatch::Job::Job(TaskJob *task, std::map<string, string> *checks)
  : p_task(task), p_launch(0), p_args(0), p_checks(checks) {}

LaunchBatch::Job::~Job() { delete p_launch; delete p_args; }

bool LaunchBatch::Job::begin(string& error)
{
  if (!storeRunDirectory(p_task)) {
    error = "Unable to save launch settings for " + p_task->getName();
    return false;
  }
  Launchdata l = p_task->launchdata();
  MachinePreferences *prefs = MachinePreferences::lookup(l.machine);
  RefMachine *rm = prefs ? prefs->getRegisteredMachine() : 0;
  if (!rm) { error = "machine " + l.machine + " is not registered"; return false; }
  if (wallTimeRequired(prefs) && noWallTime(l.maxwall)) {
    l.maxwall = defaultWallTime(prefs, l.queue);
    if (!p_task->launchdata(l)) {
      error = "Unable to save launch settings for " + p_task->getName();
      return false;
    }
  }
  //  As the Launcher: a userSubmit or noRemoteAccess machine is only staged,
  //  and staging needs a shell the user drives, so it is not a batch job.
  if (rm->userSubmit() || rm->noRemoteAccess()) {
    error = "machine " + l.machine + " is set to staged launches; "
            "use the Launcher";
    return false;
  }
  p_args = new EcceMap();
  buildArgs(p_task, *p_args);
  p_launch = new Launch(p_task, *p_args, true);
  p_launch->shareHostChecks(p_checks);
  return true;
}

bool LaunchBatch::Job::done() const { return !p_launch || p_launch->done(); }
string LaunchBatch::Job::description() const
{ return p_launch ? p_launch->description() : string(); }
bool LaunchBatch::Job::step()
{
  try { return p_launch->nextOperation(); } catch (...) { return false; }
}
string LaunchBatch::Job::message() const
{ return p_launch ? p_launch->message() : string(); }
string LaunchBatch::Job::settingsNote() const
{ return p_launch ? p_launch->settingsNote() : string(); }
string LaunchBatch::Job::takeWarning()
{
  string w = p_launch->launchWarning();
  p_launch->clearLaunchWarning();
  return w;
}
