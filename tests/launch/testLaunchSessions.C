// How many ssh sessions the launch of a batch of five jobs opens: every
// session is a round trip and a new shell on the machine (#1504).  Launch
// over OpenSshTransport with a stand-in ssh and Slurm; the steps are those
// of a real launch, up to the start of the job monitor.
// testLaunchSessions -time: each session takes a second, print the time.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <sys/stat.h>
#include <unistd.h>

#include "comm/OpenSshTransport.H"

// The launch steps are private, and CalcInfo is known only in Launch.C.
#define private public
#define protected public
#include "comm/RCommand.H"
#include "tdat/RefQueueMgr.H"
#include "comm/Launch.H"
#undef private
#undef protected
#include "../../src/comm/commxt/Launch.C"
#include "dsm/CodeFactory.H"

static int failures = 0;
static void check(const string& name, bool ok, const string& why = "")
{
  cout << (ok ? "ok   " : "FAIL ") << name;
  if (!ok && !why.empty()) cout << "  (" << why << ")";
  cout << endl;
  if (!ok) failures++;
}

static void spit(const string& f, const string& data, mode_t mode = 0644)
{
  { ofstream(f.c_str()) << data; }
  chmod(f.c_str(), mode);
}

static int lines(const string& f)
{
  ifstream in(f.c_str());
  int n = 0;
  for (string s; std::getline(in, s);) n++;
  return n;
}

struct MonitorWouldStart {};

// A calculation without a data server.
class FakeJob : public TaskJob {
public:
  explicit FakeJob(const string& n) : TaskJob(), name(n) {}
  string getName() const override { return name; }
  bool addProp(const string&, const string&) override { return true; }
  bool jobdata(Jobdata j) override { data = j; return true; }
  Jobdata jobdata() const override { return data; }
  string import(const string&, const string&) override { return ""; }
  bool setRerun(const bool&) override { return true; }
  bool getRerun() const override { return false; }
  bool hasOrbitalGuess() const override { return false; }
  Session* getSession() const override { return 0; }
  const JCode* application() const override { return CodeFactory::lookup("ORCA"); }
  vector<string> getDataFileNames(JCode::CodeFileType) const override { return vector<string>(); }
  vector<EcceURL> getDataFiles(JCode::CodeFileType) const override { return vector<EcceURL>(); }
  istream* getDataFile(JCode::CodeFileType) const override { return 0; }
  ResourceDescriptor::RUNSTATE getState() const override { return ResourceDescriptor::STATE_READY; }
  bool killRequested(bool) override { return true; }
  bool killReason(const string&) override { return true; }
  // The start of the monitor asks for it: nothing of it is to run here.
  EcceURL getURL() const override { throw MonitorWouldStart(); }
  string name;
  Jobdata data;
};

static string tmp;

// Launch::shareHostChecks where there is one; older code asks for each job.
template <class L>
static auto share(L* l, map<string, string>* kept, int)
    -> decltype(l->shareHostChecks(kept), void()) { l->shareHostChecks(kept); }
template <class L>
static void share(L*, map<string, string>*, long) {}

// One job of the batch, over the login the others use.
static string launchOne(RefQueueManager* mgr, int n, map<string, string>* kept)
{
  const string name = "water" + std::to_string(n), script = "submit__" + name;
  const string local = tmp + "/local/" + name;
  mkdir(local.c_str(), 0755);
  const char* names[] = {"orca.inp", "eccejobmonitor.conf"};
  for (const char* f : names) spit(local + "/" + f, "x\n");
  spit(local + "/" + script, "#!/bin/sh\n", 0755);

  FakeJob job(name);
  spit(local + "/" + job.application()->parseDescriptor(), "x\n");
  CalcInfo info;
  info.mgr = mgr;
  info.scriptName = script;
  info.machineName = info.fullMachineName = "cluster";
  info.userName = "u";
  info.remoteShell = "ssh";
  info.codeName = "ORCA";
  info.directory = local;
  info.remoteDir = tmp + "/run/" + name;
  info.scratchDir = tmp + "/scratch/" + name;
  info.checkScratchFlag = true;
  info.isMd = info.isGromacs = info.frontendFlag = info.reparse = false;
  info.calcURL = "sftp://cluster/none";     // no copy of the calculation there
  EcceMap options;
  options["##input##"] = "orca.inp";
  options["##parse##"] = options["##output##"] = "ecce.out";
  options["##property##"] = "ecce.prop";
  options["##auxiliary##"] = "ecce.aux";

  OpenSshTransport* t = new OpenSshTransport("cluster", 0, "u");
  t->setSshProgram(tmp + "/bin/ssh");
  t->setConfigFile(tmp + "/empty.cfg");
  string error;
  if (!t->connect(error)) return "no connection: " + error;
  RCommand* rc = new RCommand();
  rc->p_transport = t;
  rc->p_ssh = true;
  rc->p_connected = true;
  rc->p_machine = "cluster";

  // The constructor wants a stored calculation.
  Launch* l = static_cast<Launch*>(calloc(1, sizeof(Launch)));
  new (&l->p_lastMessage) string();
  new (&l->p_infoMessage) string();
  new (&l->p_launchWarning) string();
  l->p_taskjob = &job;
  l->p_cache = &info;
  l->p_options = &options;
  l->p_connection = rc;
  share(l, kept, 0);

  try {
    const bool ok = l->validateCodeProgram() && l->validateRemoteDir() &&
                    l->validateScratchDir() && l->validateRemoteInterpreter() &&
                    l->moveFiles() && l->doLaunch();
    if (!ok) return l->p_lastMessage + " (failed)";
  } catch (const MonitorWouldStart&) {
    return l->p_launchWarning;
  }
  return "the monitor was not reached";
}

int main(int argc, char** argv)
{
  const bool timed = argc > 1 && string(argv[argc - 1]) == "-time";
  // The user's folder is read once, before main(): it must be in the
  // environment the program starts with, or the machine is not registered.
  if (argc < 2 || string(argv[1]) == "-time") {
    char tmpl[] = "/tmp/testLaunchSessionsXXXXXX";
    if (!mkdtemp(tmpl)) return 1;
    setenv("ECCE_REALUSERHOME", (string(tmpl) + "/home").c_str(), 1);
    unsetenv("ECCE_MACHINE_PROFILE_DIR");
    execl(argv[0], argv[0], tmpl, timed ? "-time" : (char*)0, (char*)0);
    return 1;
  }
  tmp = argv[1];
  for (const char* d : {"/home", "/home/.ECCE", "/bin", "/local", "/run", "/scratch"})
    mkdir((tmp + d).c_str(), 0755);
  mkdir((tmp + "/cd").c_str(), 0700);
  spit(tmp + "/home/.ECCE/MyMachines", "cluster\tcluster\tt\tt\tt\t1:1\tssh\tORCA\tna\n");
  spit(tmp + "/home/.ECCE/CONFIG.cluster", "ORCA: " + tmp + "/bin/orca\n");
  spit(tmp + "/bin/orca", "#!/bin/sh\n", 0755);
  spit(tmp + "/empty.cfg", "");
  const string log = tmp + "/log";
  // The shared connection is the file at ControlPath, always there; a line
  // in the log for each session on it.
  spit(tmp + "/bin/ssh",
    "#!/bin/sh\n"
    "for a; do case $a in ControlPath=*) [ -e \"${a#*=}\" ] || : > \"${a#*=}\";; -O|-N) exit 0;; esac; done\n"
    "for last; do :; done\n"
    "echo \"$last\" | tr '\\n' ' ' | cut -c1-150 >> '" + log + "'\n" +
    (timed ? "sleep 1\n" : "") +
    "exec sh -c \"$last\"\n", 0755);
  spit(tmp + "/bin/sbatch",
    "#!/bin/sh\necho x >> '" + tmp + "/jobs'\necho Submitted batch job 4242\n", 0755);
  const string path = getenv("PATH");
  setenv("PATH", (tmp + "/bin:" + path).c_str(), 1);
  setenv("ECCE_SSH_CONTROL_DIR", (tmp + "/cd").c_str(), 1);

  RefMachine* m = RefMachine::refLookup("cluster");
  check("the machine is registered", m != 0);
  delete m;
  RefQueueManager* mgr = new RefQueueManager("Slurm");
  mgr->submitCommand("sbatch ##script##");
  mgr->jobIdParseExpression("[0-9]+");
  mgr->jobIdParseLeadingText("Submitted batch job ");

  const int batch = 5;
  // What a job may open: a change that adds a session shows here.  One of
  // them tests the connection just before the submit, which goes out once.
  const int firstMost = 15, nextMost = 11;
  map<string, string> kept;
  int before = 0;
  for (int n = 1; n <= batch; n++) {
    const auto start = std::chrono::steady_clock::now();
    const string why = launchOne(mgr, n, &kept);
    const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const int now = lines(log), used = now - before;
    before = now;
    const string job = "job " + std::to_string(n);
    check(job + " is submitted once", why.empty() && lines(tmp + "/jobs") == n, why);
    cout << "     " << used << " sessions, " << s << " s" << endl;
    const int most = n == 1 ? firstMost : nextMost;
    check(job + " opens at most " + std::to_string(most) + " sessions", used <= most,
          std::to_string(used));
  }
  cout << "     " << before << " sessions for " << batch << " jobs" << endl;
  if (getenv("TEST_SHOW_SESSIONS")) (void)!system(("cat '" + log + "'").c_str());

  setenv("PATH", path.c_str(), 1);
  (void)!system(("rm -rf '" + tmp + "'").c_str());
  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
