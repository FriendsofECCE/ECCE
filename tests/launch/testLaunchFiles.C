// What an earlier run left in the run directory is gone before a job starts,
// or the job does not start; and what the jobs of a batch keep about a
// machine is asked again after one of them fails: Launch over
// OpenSshTransport, with a stand-in ssh that runs its commands here.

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

// A calculation without a data server.
class FakeJob : public TaskJob {
public:
  FakeJob() : TaskJob() {}
  string getName() const override { return "water"; }
  bool addProp(const string& k, const string& v) override { props[k] = v; return true; }
  bool jobdata(Jobdata j) override { data = j; return true; }
  Jobdata jobdata() const override { return data; }
  string import(const string&, const string&) override { return ""; }
  bool setRerun(const bool& r) override { rerun = r; return true; }
  bool getRerun() const override { return rerun; }
  bool rerun = false;
  map<string, string> props;
  Jobdata data;
};

static string tmp;


static RefQueueManager* mgr;

// A launch that stands before the check of the run directory.
struct Start {
  FakeJob job;
  CalcInfo info;
  EcceMap options;
  Launch* l;

  Start(const string& runDir, bool rerun)
  {
    OpenSshTransport* t = new OpenSshTransport("cluster", 0, "u");
    t->setSshProgram(tmp + "/ssh");
    t->setConfigFile(tmp + "/empty.cfg");
    string error;
    if (!t->connect(error)) cout << "no connection: " << error << endl;
    RCommand* rc = new RCommand();
    rc->p_transport = t;
    rc->p_ssh = true;
    rc->p_connected = true;
    rc->p_machine = "cluster";

    job.rerun = rerun;
    info.mgr = mgr;
    info.scriptName = "submit__water";
    info.machineName = "cluster";
    info.userName = "u";
    info.remoteShell = "ssh";
    info.remoteDir = runDir;
    options["##parse##"] = "ecce.out";
    options["##output##"] = "ecce.out";
    options["##property##"] = "ecce.prop";
    options["##auxiliary##"] = "ecce.aux";

    // The constructor wants a stored calculation and a registered machine.
    l = static_cast<Launch*>(calloc(1, sizeof(Launch)));
    new (&l->p_lastMessage) string();
    new (&l->p_infoMessage) string();
    new (&l->p_launchWarning) string();
    l->p_taskjob = &job;
    l->p_cache = &info;
    l->p_options = &options;
    l->p_connection = rc;
  }
};

static string dir;
static void fill()
{
  (void)!system(("/bin/rm -rf '" + dir + "' && mkdir -p '" + dir + "/kept.desc'").c_str());
  for (const char* f : {"ecce.out", "ecce.prop", "ecce.aux", "a.desc", "it's b.desc", "old.chk", ".hidden"})
    spit(dir + "/" + f, "old\n");
  spit(dir + "/.ecce.status", "old\n");
}
static bool there(const string& f) { return access((dir + "/" + f).c_str(), F_OK) == 0; }

int main(int argc, char** argv)
{
  // The user's folder is read once, before main(): it must be in the
  // environment the program starts with, or the machine is not registered.
  if (argc < 2) {
    char tmpl[] = "/tmp/testLaunchFilesXXXXXX";
    if (!mkdtemp(tmpl)) return 1;
    setenv("ECCE_REALUSERHOME", (string(tmpl) + "/home").c_str(), 1);
    unsetenv("ECCE_MACHINE_PROFILE_DIR");
    execl(argv[0], argv[0], tmpl, (char*)0);
    return 1;
  }
  tmp = argv[1];
  dir = tmp + "/run dir";
  mkdir((tmp + "/bin").c_str(), 0755);
  mkdir((tmp + "/cd").c_str(), 0700);
  mkdir((tmp + "/home").c_str(), 0755);
  mkdir((tmp + "/home/.ECCE").c_str(), 0755);
  spit(tmp + "/home/.ECCE/MyMachines", "cluster\tcluster\tt\tt\tt\t1:1\tssh\tna\tna\n");
  spit(tmp + "/empty.cfg", "");
  spit(tmp + "/log", "");
  // The shared connection is the file at ControlPath, always there.
  spit(tmp + "/ssh",
    "#!/bin/sh\n"
    "for a; do case $a in ControlPath=*) [ -e \"${a#*=}\" ] || : > \"${a#*=}\";; -O|-N) exit 0;; esac; done\n"
    "for last; do :; done\n"
    "echo x >> '" + tmp + "/log'\n"
    "exec sh -c \"$last\"\n", 0755);
  // A file whose name is in $tmp/stuck cannot be removed.
  spit(tmp + "/bin/rm",
    "#!/bin/sh\n"
    "stuck=$(cat '" + tmp + "/stuck' 2>/dev/null); s=0\n"
    "for f; do case $f in -*) continue;; esac\n"
    "if [ -n \"$stuck\" ] && [ \"${f##*/}\" = \"$stuck\" ]; then\n"
    "echo \"rm: cannot remove $f\" >&2; s=1; else /bin/rm -f \"$f\" || s=1; fi; done\nexit $s\n", 0755);
  const string path = getenv("PATH");
  setenv("PATH", (tmp + "/bin:" + path).c_str(), 1);
  setenv("ECCE_SSH_CONTROL_DIR", (tmp + "/cd").c_str(), 1);
  mgr = new RefQueueManager("Slurm");

  auto stuck = [&](const string& f) { spit(tmp + "/stuck", f); };

  // Reset for Rerun: the folder is emptied, or the job does not start.
  {
    fill(); stuck("");
    Start s(dir, true);
    const bool ok = s.l->validateRemoteDir();
    check("rerun: the old files are gone, folders and dot files stay",
          ok && !there("ecce.out") && !there("old.chk") && !there("a.desc") && !there("it's b.desc") &&
          there("kept.desc") && there(".hidden") && !there(".ecce.status") && !s.job.rerun, s.l->p_lastMessage);
  }
  {
    fill(); stuck("old.chk");
    Start s(dir, true);
    const bool ok = s.l->validateRemoteDir();
    check("rerun: a file that cannot be removed stops the launch", !ok);
    check("  the message names it", s.l->p_lastMessage.find("old.chk") != string::npos, s.l->p_lastMessage);
    check("  and the next launch clears again", s.job.rerun);
  }

  // Without a reset the results go, the output is kept as .old.
  {
    fill(); stuck("");
    Start s(dir, false);
    const bool ok = s.l->validateRemoteDir();
    check("no reset: results of the earlier run are gone, the rest stays",
          ok && !there("ecce.prop") && !there("ecce.aux") && !there("a.desc") && !there("it's b.desc") &&
          there("kept.desc") && there("old.chk") && there("ecce.out.old"), s.l->p_lastMessage);
  }
  // The output cannot be added to its .old file (as on a full disk): nothing
  // of the earlier run is gone.
  {
    fill();
    mkdir((dir + "/ecce.out.old").c_str(), 0755);
    spit(dir + "/.ecce.job", "4711\n");
    Start s(dir, false);
    const bool ok = s.l->validateRemoteDir();
    check("no reset: output that cannot be kept stops the launch",
          !ok && s.l->p_lastMessage.find("could not be added") != string::npos, s.l->p_lastMessage);
    check("  and the earlier run is whole", there("ecce.out") && there("ecce.prop") && there("ecce.aux") &&
          there("a.desc") && there("it's b.desc") && there(".ecce.status") &&
          slurp(dir + "/.ecce.job") == "4711\n");
  }
  // No output there: cleared in one session.
  {
    fill();
    unlink((dir + "/ecce.out").c_str());
    Start s(dir, false);
    s.l->validateRemoteDir();
    check("no output there: the rest is cleared", !there("ecce.prop") && !there("a.desc") &&
          !there(".ecce.status") && !there("ecce.out.old"), s.l->p_lastMessage);
  }
  for (const string f : {"ecce.prop", "ecce.aux", "a.desc"}) {
    fill(); stuck(f);
    Start s(dir, false);
    const bool ok = s.l->validateRemoteDir();
    check("no reset: " + f + " that cannot be removed stops the launch",
          !ok && s.l->p_lastMessage.find("could not be removed") != string::npos, s.l->p_lastMessage);
  }
  stuck("");

  // find is another program on Windows: the files go all the same.
  {
    fill();
    spit(tmp + "/bin/find", "#!/bin/sh\necho 'FIND: Parameter format not correct' >&2\nexit 2\n", 0755);
    Start s(dir, true);
    check("rerun without a usable find", s.l->validateRemoteDir() && !there("old.chk") && !there("a.desc"),
          s.l->p_lastMessage);
    unlink((tmp + "/bin/find").c_str());
  }

  // What a batch keeps about the machine, and what drops it.
  {
    RefMachine* m = RefMachine::refLookup("cluster");
    check("the machine is registered", m != 0);
    delete m;
    map<string, string> kept;
    Start s(dir, false);
    s.l->shareHostChecks(&kept);
    string a;
    const string ask = "[ -e '" + tmp + "/gone' ] || echo yes";
    const bool first = s.l->hostAnswer(ask, "yes", a) && a == "yes" && kept.size() == 1;
    spit(tmp + "/gone", "");
    check("the answer is kept for the next job", first && s.l->hostAnswer(ask, "yes", a) && a == "yes");
    Start t(dir, false);
    t.l->shareHostChecks(&kept);
    t.l->p_valid = true;
    t.l->p_ops = Launch::p_opData;
    t.l->p_numOps = sizeof(Launch::p_opData) / sizeof(LaunchData);
    fill(); stuck("a.desc");
    size_t op = 0;
    while (op < t.l->p_numOps && t.l->p_ops[op].operation != (launchOperation)&Launch::validateRemoteDir) op++;
    t.l->p_curOp = op;
    check("a job that fails at the start", op < t.l->p_numOps && !t.l->nextOperation());
    check("  after it the machine is asked again", s.l->hostAnswer(ask, "yes", a) && a != "yes", a);
    stuck("");
  }

  setenv("PATH", path.c_str(), 1);
  (void)!system(("/bin/rm -rf '" + tmp + "'").c_str());
  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
