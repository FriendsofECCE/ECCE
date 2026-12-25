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

// One launch. cut: what goes wrong with the submit, and only with it; see the
// stand-in ssh.
static Result launch(RefQueueManager& mgr, const string& runDir, const string& cut,
                     const string& askpass, bool openFirst = true,
                     const string& lastId = "")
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
  info.jobId = lastId;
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
    // A full master refuses the session; ssh's own login is then denied.
    "if [ \"$(cat '" + tmp + "/full' 2>/dev/null)\" = \"$cp\" ]; then\n"
    "  echo 'mux_client_request_session: session request failed: Session open refused by peer' >&2; deny; fi\n"
    "in='" + tmp + "/stdin.'$$; cat > \"$in\"\n"
    "if [ ! -e '" + tmp + "/cut' ] || ! grep -q -e '^sbatch' -e 'nohup.*submit__' -e 'echo again' \"$in\"; then\n"
    "  sh -c \"$1\" < \"$in\"; rc=$?; rm -f \"$in\"; exit $rc; fi\n"
    "when=$(cat '" + tmp + "/cut'); rm -f '" + tmp + "/cut'\n"
    "run() { sh -c \"$1\" < \"$in\"; }\n"
    "case $when in\n"
    "  denied) run \"$1\" >/dev/null 2>&1; echo 'banner: Permission denied (see the rules)' >&2; exit 255;;\n"
    "  silent) run \"$1\" >/dev/null 2>&1; exit 255;;\n"
    "  number) printf '31337\\n12 users'; run \"$1\"; exit 0;;\n"
    "  nopid) run \"$1\" >/dev/null 2>&1; echo 31337; exit 0;;\n"
    "  slow) run \"$1\" >/dev/null 2>&1; sleep 1;;\n"
    "  before) ;; *) run \"$1\" >/dev/null 2>&1;; esac\n"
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
    // older: also asked before the submit; queue: only once a job is accepted.
    "if [ -e '" + tmp + "/older' ]; then . '" + tmp + "/older'; fi\n"
    "if [ -e '" + tmp + "/queue' ] && [ -e '" + jobs + "' ]; then . '" + tmp + "/queue'; fi\n"
    "cat '" + jobs + "' 2>/dev/null\n"
    "[ -e '" + tmp + "/alone' ] || echo '77 /somewhere/else'\n", 0755);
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

  const string alone = tmp + "/alone";
  spit(alone, "");
  r = launch(slurm, dir, "before", yes);
  unlink(alone.c_str());
  check("connection lost before the job was accepted: not in the queue, not marked",
        !r.ok && r.submits == 0 && r.uncertain.empty() && !r.message.empty(),
        std::to_string(r.submits) + " jobs, " + r.uncertain);
  r = launch(slurm, dir, "before", yes);
  check("the same with a job of that name for another directory: marked",
        !r.ok && r.submits == 0 && r.id.empty() && !r.uncertain.empty(), r.id + " " + r.message);
  check("  with its number and directory, and not called absent",
        r.uncertain.find("77") != string::npos &&
        r.uncertain.find("/somewhere/else") != string::npos &&
        r.message.find("not in it") == string::npos, r.message);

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

  // ssh's words in a login shell's text, with the connection still up.
  r = launch(slurm, dir, "denied", yes);
  check("\"Permission denied (\" on stderr after the job was accepted: submitted once",
        r.submits == 1 && r.ok && r.id == "4242", std::to_string(r.submits) + " jobs " + r.message);
  r = launch(slurm, dir, "silent", yes);
  check("255 without a word, connection still up: the job is found",
        r.submits == 1 && r.ok && r.id == "4242", r.message);

  {
    OpenSshTransport t("cluster", 0, "u");
    t.setSshProgram(tmp + "/ssh");
    t.setConfigFile(tmp + "/empty.cfg");
    t.setAskpass(yes);
    t.run("true");
    spit(tmp + "/full", t.controlSocketPath());
    TransportResult o = t.run("echo x >> '" + tmp + "/once'\n", 10, Transport::Once);
    check("a full connection: the next one, sent once",
          o.status == 0 && !o.lost && lines(tmp + "/once") == 1, o.error);
    unlink((tmp + "/full").c_str());

    // The answer of one call says nothing about another on the same transport.
    spit(tmp + "/cut", "slow");
    unlink((tmp + "/once").c_str());
    TransportResult a, b;
    std::thread first([&]() {
      a = t.run("echo x >> '" + tmp + "/once' # echo again", 10, Transport::Once); });
    usleep(500000);
    b = t.run("true", 10, Transport::Once);
    first.join();
    check("two at a time: only the one that was cut is lost, and it ran once",
          a.lost && !b.lost && b.status == 0 && lines(tmp + "/once") == 1,
          a.error + " " + std::to_string(lines(tmp + "/once")));
  }

  // What the queue's answer proves after a submit without an answer.
  const string q = tmp + "/queue";
  auto uncertain = [&](const string& what, const string& cut, const string& answer) {
    spit(q, answer);
    Result u = launch(slurm, dir, cut, yes);
    check(what + ": marked", !u.ok && u.id.empty() && !u.uncertain.empty(),
          u.id + " " + u.message);
    unlink(q.c_str());
    return u;
  };
  spit(q, "[ -e '" + tmp + "/asked' ] || { : > '" + tmp + "/asked'; exit 0; }\n");
  r = launch(slurm, dir, "after", yes);
  check("a job the queue lists only the second time is found",
        r.ok && r.id == "4242", r.message);
  unlink(q.c_str());

  spit(dir + "/.ecce.status", "0\n");
  r = uncertain("a job that has ended already", "after", "exit 0\n");
  check("  and the message names the file", r.message.find(".ecce.status") != string::npos, r.message);
  unlink((dir + "/.ecce.status").c_str());

  uncertain("the queue command fails", "after", "echo 'No unfinished job found'; exit 1\n");
  uncertain("the queue's answer is cut off", "after", "echo 'No unfinished job found'; kill -9 $PPID; exit 0\n");
  uncertain("a job without a directory", "after", "echo 4242; exit 0\n");
  uncertain("a warning that ends in the directory", "after", "echo \"Warning $(pwd -P)\"; exit 0\n");
  uncertain("one match and a line that can't be read", "after",
            "echo \"4242 $(pwd -P)\"; echo '4243 (null)'; exit 0\n");
  uncertain("two matches", "after",
            "echo \"4242 $(pwd -P)\"; echo \"4243 $(pwd -P)\"; exit 0\n");

  r = uncertain("a job whose directory reads differently", "after",
                "echo '4242 /other/view/of/run'; exit 0\n");
  check("  and the message has its number and directory",
        r.message.find("4242") != string::npos &&
        r.message.find("/other/view/of/run") != string::npos, r.message);

  // A job of the same name that was in the queue before the submit.
  const string older = tmp + "/older";
  spit(older, "echo \"4100 $(pwd -P)\"\n");
  r = launch(slurm, dir, "after", yes);
  check("an older job for the same directory: the new one is found",
        r.ok && r.submits == 1 && r.id == "4242", r.id + " " + r.message);
  r = launch(slurm, dir, "before", yes);
  check("an older job, and the submit was lost before it: not adopted, marked",
        !r.ok && r.submits == 0 && r.id.empty() && !r.uncertain.empty(), r.id + " " + r.message);
  check("  and the message has its number and directory",
        r.uncertain.find("4100") != string::npos && r.uncertain.find(dir) != string::npos &&
        r.message.find("not in it") == string::npos, r.message);
  spit(q, "echo \"4100 $(pwd -P)\"; exit 0\n");
  r = launch(slurm, dir, "after", yes);
  check("only an older job after the submit: not adopted, marked",
        !r.ok && r.id.empty() && r.uncertain.find("4100") != string::npos, r.id + " " + r.message);
  unlink(older.c_str());
  r = launch(slurm, dir, "after", yes, true, "4100");
  check("the calculation's own last job: not adopted, marked",
        !r.ok && r.id.empty() && r.uncertain.find("4100") != string::npos, r.id + " " + r.message);
  unlink(q.c_str());
  spit(older, "[ -e '" + jobs + "' ] && echo \"4100_1 $(pwd -P)\" || echo \"4100_[1-9] $(pwd -P)\"\n");
  r = launch(slurm, dir, "after", yes);
  check("an older array job listed by its first task later: the new one is found",
        r.ok && r.id == "4242", r.id + " " + r.message);
  spit(older, "[ -e '" + jobs + "' ] || exit 1\n");
  r = launch(slurm, dir, "after", yes);
  check("the queue did not answer before the submit: marked",
        !r.ok && r.id.empty() && !r.uncertain.empty() &&
        r.message.find("4242") != string::npos, r.id + " " + r.message);
  spit(older, "[ -e '" + jobs + "' ] || [ -e '" + tmp + "/late' ] || { : > '" + tmp + "/late'; sleep 4; }\n");
  spit(alone, "");
  r = launch(slurm, dir, "", yes);
  unlink(alone.c_str());
  check("the queue is slow and the submit has not gone yet: marked or found",
        !r.message.empty() ? !r.uncertain.empty() : r.id == "4242", r.id + " " + r.message);
  // The list of an earlier submit proves nothing for this one.
  chmod((dir + "/.ecce.queued").c_str(), 0444);
  chmod(dir.c_str(), 0555);
  r = launch(slurm, dir, "after", yes);
  chmod(dir.c_str(), 0755);
  check("no list could be written: marked", geteuid() == 0 || !r.ok && r.id.empty() && !r.uncertain.empty(),
        r.id + " " + r.message);
  unlink(older.c_str());

  const string script = slurp(dir + "/submit__water");
  spit(dir + "/submit__water", "#!/bin/sh\n#SBATCH --job-name=mine\n", 0755);
  r = uncertain("a script that names the job otherwise", "after", "exit 0\n");
  check("  and the message shows its line", r.message.find("--job-name=mine") != string::npos, r.message);
  spit(dir + "/submit__water", "#!/bin/sh\n#SBATCH -J submit__water\n", 0755);
  spit(alone, "");
  r = launch(slurm, dir, "before", yes);
  unlink(alone.c_str());
  check("a script with ECCE's own name: not marked", !r.ok && r.uncertain.empty(), r.message);
  spit(dir + "/submit__water", script, 0755);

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

  auto pidLives = [](const string& id) { return !id.empty() && id != "31337" && id != "12"; };
  r = launch(shell, dir, "number", yes);
  sleep(1);
  check("numbers of the login shell before the process id: the right one",
        r.ok && pidLives(r.id) && lines(jobs) == 1, r.id + " " + r.message);
  r = launch(shell, dir, "nopid", yes);
  sleep(1);
  check("no process id in the answer: started once, and marked",
        !r.ok && lines(jobs) == 1 && r.id.empty() && !r.uncertain.empty(), r.id + " " + r.message);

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
