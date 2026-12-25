// A job is submitted once, also when the connection ends after the scheduler
// has accepted it: Launch::launchNormal over OpenSshTransport, with a stand-in
// ssh that can be cut and a stand-in Slurm that writes down every job.

#include <algorithm>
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

static int failures = 0;
static void check(const string& name, bool ok, const string& why = "")
{
  cout << (ok ? "ok   " : "FAIL ") << name;
  if (!ok && !why.empty()) cout << "  (" << why << ")";
  cout << endl;
  if (!ok) failures++;
}

static string slurp(const string& f)
{
  ifstream in(f.c_str());
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

static void spit(const string& f, const string& data, mode_t mode = 0644)
{
  { ofstream(f.c_str()) << data; }
  chmod(f.c_str(), mode);
}

static int lines(const string& f)
{
  const string s = slurp(f);
  return (int)std::count(s.begin(), s.end(), '\n');
}

// A calculation without a data server.
class FakeJob : public TaskJob {
public:
  FakeJob() : TaskJob() {}
  string getName() const override { return "water"; }
  bool addProp(const string& k, const string& v) override { props[k] = v; return true; }
  bool jobdata(Jobdata j) override { data = j; return true; }
  Jobdata jobdata() const override { return data; }
  string import(const string&, const string&) override { return ""; }
  map<string, string> props;
  Jobdata data;
};

static string tmp, jobs, others;

struct Result {
  bool ok = false;
  int submits = 0;
  string id, message, uncertain;
};

// One launch. cut: "" none, "after" the command has run, "before" it runs.
static Result launch(RefQueueManager& mgr, const string& runDir, const string& cut,
                     const string& askpass, bool openFirst = true)
{
  Result res;
  unlink(jobs.c_str());
  (void)!system(("rm -rf '" + tmp + "/cd' && mkdir -m 700 '" + tmp + "/cd'").c_str());
  OpenSshTransport::forgetMasterAttempts();

  OpenSshTransport* t = new OpenSshTransport("cluster", 0, "u");
  t->setSshProgram(tmp + "/ssh");
  t->setConfigFile(tmp + "/empty.cfg");
  t->setAskpass(tmp + "/answer");
  t->setAskTimeout(5);
  string error;
  if (!t->connect(error)) res.message = error;
  RCommand* rc = new RCommand();
  rc->p_transport = t;
  rc->p_ssh = true;
  rc->p_connected = true;
  if (!rc->cd(runDir)) res.message = "no run directory: " + rc->commError();
  if (!openFirst) unlink(t->controlSocketPath().c_str());
  t->setAskpass(askpass);

  FakeJob job;
  CalcInfo info;
  info.mgr = &mgr;
  info.scriptName = "submit__water";
  info.machineName = "cluster";
  info.remoteDir = runDir;
  EcceMap options;

  // The constructor wants a stored calculation and a registered machine.
  Launch* l = static_cast<Launch*>(calloc(1, sizeof(Launch)));
  new (&l->p_lastMessage) string();
  new (&l->p_infoMessage) string();
  l->p_taskjob = &job;
  l->p_cache = &info;
  l->p_options = &options;
  l->p_connection = rc;

  if (!cut.empty()) spit(tmp + "/cut", cut);
  res.ok = l->launchNormal();
  unlink((tmp + "/cut").c_str());
  res.submits = lines(jobs);
  res.id = job.data.jobid;
  res.message = l->p_lastMessage;
  for (auto& p : job.props)
    if (p.first.find("submituncertain") != string::npos) res.uncertain = p.second;
  return res;
}

int main()
{
  char tmpl[] = "/tmp/testSubmitOnceXXXXXX";
  if (!mkdtemp(tmpl)) return 1;
  tmp = tmpl;
  jobs = tmp + "/jobs";
  const string home = tmp + "/home", dir = home + "/run";
  mkdir(home.c_str(), 0755);
  mkdir(dir.c_str(), 0755);
  mkdir((tmp + "/bin").c_str(), 0755);
  (void)!symlink(home.c_str(), (tmp + "/link").c_str());
  spit(tmp + "/empty.cfg", "");
  spit(tmp + "/answer", "#!/bin/sh\necho secret\n", 0755);
  spit(tmp + "/cancel", "#!/bin/sh\n: > \"$ECCE_ASKPASS_STATE\"\nexit 1\n", 0755);

  // The master is the file at ControlPath. A cut ends the master too.
  spit(tmp + "/ssh",
    "#!/bin/sh\n"
    "op=; master=; cp=\n"
    "while [ $# -gt 0 ]; do case \"$1\" in\n"
    "  -T|-x) shift;; -f|-N) master=1; shift;; -O) op=$2; shift 2;;\n"
    "  -o) case \"$2\" in ControlPath=*) cp=${2#ControlPath=};; esac; shift 2;;\n"
    "  -F|-p|-l|-J|-S) shift 2;; --) shift; break;; *) break;; esac; done\n"
    "shift\n"
    "deny() { echo 'u@cluster: Permission denied (publickey,password).' >&2; exit 255; }\n"
    "if [ -n \"$op\" ]; then [ -e \"$cp\" ]; exit; fi\n"
    "if [ -n \"$master\" ]; then\n"
    "  [ \"$(\"$SSH_ASKPASS\" \"u@cluster's password: \")\" = secret ] || deny\n"
    "  : > \"$cp\"; exit 0; fi\n"
    "[ -e \"$cp\" ] || deny\n"
    "[ -e '" + tmp + "/cut' ] || exec sh -c \"$1\"\n"
    "when=$(cat '" + tmp + "/cut'); rm -f '" + tmp + "/cut'\n"
    "[ \"$when\" = before ] || sh -c \"$1\" >/dev/null 2>&1\n"
    "rm -f \"$cp\"\n"
    "echo 'client_loop: send disconnect: Broken pipe' >&2; exit 255\n", 0755);

  // Slurm reports the physical path of the directory sbatch was called in.
  spit(tmp + "/bin/sbatch",
    "#!/bin/sh\n"
    "[ ! -e '" + tmp + "/refuse' ] || { echo 'sbatch: error: invalid account' >&2; exit 1; }\n"
    "echo \"$((4242 + $(cat '" + jobs + "' 2>/dev/null | wc -l))) $(pwd -P)\" >> '" + jobs + "'\n"
    "[ ! -e '" + tmp + "/hang' ] || exec sleep 20\n"
    "echo Submitted batch job 4242\n", 0755);
  spit(tmp + "/bin/squeue",
    "#!/bin/sh\n[ \"$1\" = submit__water ] || exit 1\n"
    "cat '" + jobs + "' 2>/dev/null; echo '77 /somewhere/else'\n", 0755);
  spit(dir + "/submit__water", "#!/bin/sh\necho \"1 $(pwd -P)\" >> '" + jobs + "'\n", 0755);

  setenv("PATH", (tmp + "/bin:" + getenv("PATH")).c_str(), 1);
  setenv("HOME", home.c_str(), 1);
  setenv("ECCE_SSH_CONTROL_DIR", (tmp + "/cd").c_str(), 1);
  setenv("ECCE_SUBMIT_TIMEOUT", "2", 1);

  RefQueueManager slurm("Slurm");
  slurm.submitCommand("sbatch ##script##");
  slurm.queryJobNameCommand("squeue ##name##");
  slurm.jobIdParseExpression("[0-9]+");
  slurm.jobIdParseLeadingText("Submitted batch job ");
  const string yes = tmp + "/answer", no = tmp + "/cancel";

  Result r = launch(slurm, dir, "", yes);
  check("a plain submit", r.ok && r.submits == 1 && r.id == "4242", r.message);

  r = launch(slurm, dir, "after", yes);
  check("connection lost after the job was accepted: submitted once",
        r.submits == 1, std::to_string(r.submits) + " jobs");
  check("  the job is found in the queue", r.ok && r.id == "4242", r.id + " " + r.message);

  r = launch(slurm, dir, "after", no);
  check("connection lost and no new login: submitted once", r.submits == 1);
  check("  the calculation is marked as perhaps submitted",
        !r.ok && r.id.empty() && !r.uncertain.empty(), r.message);
  check("  and the message says so", r.message.find("check the queue") != string::npos, r.message);

  r = launch(slurm, dir, "before", yes);
  check("connection lost before the job was accepted: not in the queue, not marked",
        !r.ok && r.submits == 0 && r.uncertain.empty() && !r.message.empty(),
        std::to_string(r.submits) + " jobs, " + r.uncertain);

  r = launch(slurm, dir, "", yes, false);
  check("the login ended before the submit: a new one, submitted once",
        r.ok && r.submits == 1 && r.id == "4242", r.message);

  spit(tmp + "/hang", "");
  r = launch(slurm, "~/run", "", yes);
  check("no answer in time, run directory ~/run: the job is found",
        r.ok && r.submits == 1 && r.id == "4242", r.message);
  r = launch(slurm, tmp + "/link/run", "", yes);
  check("no answer in time, run directory through a link: the job is found",
        r.ok && r.submits == 1 && r.id == "4242", r.message);
  unlink((tmp + "/hang").c_str());

  spit(tmp + "/refuse", "");
  r = launch(slurm, dir, "", yes);
  check("a refused job is a plain failure",
        !r.ok && r.uncertain.empty() && r.message.find("invalid account") != string::npos,
        r.message + " " + r.uncertain);
  unlink((tmp + "/refuse").c_str());

  RefQueueManager pbs("PBS");
  pbs.submitCommand("sbatch ##script##");
  pbs.jobIdParseExpression("[0-9]+");
  r = launch(pbs, dir, "after", yes);
  check("a queue that cannot be asked by name: submitted once, and marked",
        !r.ok && r.submits == 1 && !r.uncertain.empty(), std::to_string(r.submits) + " jobs");

  RefQueueManager shell("Shell");
  shell.submitCommand("./##script## &");
  r = launch(shell, dir, "after", yes);
  sleep(1);
  check("a run without a queue: started once, and marked",
        !r.ok && lines(jobs) == 1 && !r.uncertain.empty(), std::to_string(lines(jobs)) + " runs");

  // Everything that is not a submit keeps its second attempt.
  {
    OpenSshTransport t("cluster", 0, "u");
    t.setSshProgram(tmp + "/ssh");
    t.setConfigFile(tmp + "/empty.cfg");
    t.setAskpass(yes);
    t.run("true");
    spit(tmp + "/cut", "after");
    TransportResult o = t.run("echo again");
    check("another command is run again after a lost connection",
          o.status == 0 && o.out == "again\n", o.error);
  }

  (void)!system(("rm -rf '" + tmp + "'").c_str());
  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
