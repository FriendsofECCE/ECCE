// OpenSshTransport without a network: a stand-in `ssh` script applies the
// client's argument rules and runs the remote command here, so the process
// handling, file copies, streams and the error messages are checked against
// a real /bin/sh.  The backend choice is checked against the real `ssh -G`
// with private config files.

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <dirent.h>
#include <sys/select.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <unistd.h>

#include "comm/OpenSshTransport.H"
#include "comm/SendFile.H"

using std::string;

static int failures = 0;

static void check(const string& name, bool ok, const string& why = "")
{
  std::cout << (ok ? "ok   " : "FAIL ") << name;
  if (!ok && !why.empty()) std::cout << "  (" << why << ")";
  std::cout << std::endl;
  if (!ok) failures++;
}

static double now()
{
  return std::chrono::duration<double>(
    std::chrono::steady_clock::now().time_since_epoch()).count();
}

static string slurp(const string& f)
{
  std::ifstream in(f.c_str(), std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

static void spit(const string& f, const string& data, mode_t mode = 0644)
{
  std::ofstream(f.c_str(), std::ios::binary) << data;
  chmod(f.c_str(), mode);
}

static int sh(const string& cmd) { return system(cmd.c_str()); }

static string readFor(int fd, const string& want, int ms)
{
  string got;
  for (int waited = 0; waited < ms && got.find(want) == string::npos;) {
    fd_set f; FD_ZERO(&f); FD_SET(fd, &f);
    struct timeval tv = { 0, 100000 };
    if (select(fd + 1, &f, 0, 0, &tv) > 0) {
      char b[65536];
      ssize_t n = read(fd, b, sizeof b);
      if (n <= 0) break;
      got.append(b, n);
    } else waited += 100;
  }
  return got;
}

int main()
{
  check("network failures are unreachable, a refusal is not",
        OpenSshTransport::hostDidNotAnswer("ssh: connect to host h port 22: Network is unreachable") &&
        OpenSshTransport::hostDidNotAnswer("Connection timed out during banner exchange") &&
        OpenSshTransport::hostDidNotAnswer("ssh: Could not resolve hostname h") &&
        !OpenSshTransport::hostDidNotAnswer("Permission denied (publickey,password).") &&
        !OpenSshTransport::hostDidNotAnswer(""));
  char tmpl[] = "/tmp/testOpenSshXXXXXX";
  const string tmp = mkdtemp(tmpl);
  const string stub = tmp + "/ssh", log = tmp + "/ssh.log";
  spit(stub,
    "#!/bin/sh\n"
    "echo \"$@\" >> \"$STUB_LOG\"\n"
    "op=; master=; cp=\n"
    "while [ $# -gt 0 ]; do case \"$1\" in\n"
    "  -T|-x) shift;; -f|-N) master=1; shift;; -O) op=$2; shift 2;;\n"
    "  -o) case \"$2\" in ControlPath=*) cp=${2#ControlPath=};; esac; shift 2;;\n"
    "  -F|-p|-l|-J) shift 2;; --) shift; break;; *) break;; esac; done\n"
    "host=$1; shift\n"
    "case \"$host\" in\n"
    // A host with a shared connection that has to be opened by a login: -O
    // check and the command see the master file, -f -N makes it after
    // askpass has answered "secret".
    "  needmaster)\n"
    "    deny() { echo \"u@needmaster: Permission denied (publickey,password).\" >&2; exit 255; }\n"
    "    if [ -n \"$op\" ]; then [ -e \"$STUB_MASTER\" ] && exit 0\n"
    "      echo \"Control socket connect($STUB_MASTER): No such file or directory\" >&2; exit 255; fi\n"
    "    if [ -n \"$master\" ]; then\n"
    "      echo \"env: $SSH_ASKPASS_REQUIRE $ECCE_ASKPASS_HOST $ECCE_ASKPASS_USER\" >> \"$STUB_LOG\"\n"
    "      ans=$(\"$SSH_ASKPASS\" \"u@needmaster's password: \") || deny\n"
    "      [ \"$ans\" = secret ] || deny\n"
    "      : > \"$STUB_MASTER\"; exit 0; fi\n"
    "    [ -e \"$STUB_MASTER\" ] || deny;;\n"
    // ECCE's own master (ECCE_SSH_CONTROL_DIR): the master is the file at
    // ControlPath; ownfull also refuses sessions on every master but -1.
    "  ownm|ownfull)\n"
    "    if [ -n \"$op\" ]; then [ -e \"$cp\" ] && exit 0\n"
    "      echo \"Control socket connect($cp): No such file or directory\" >&2; exit 255; fi\n"
    "    if [ -n \"$master\" ]; then\n"
    "      ans=$(\"$SSH_ASKPASS\" \"u@$host's password: \") ||\n"
    "        { echo \"u@$host: Permission denied (publickey,password).\" >&2; exit 255; }\n"
    "      [ \"$ans\" = secret ] || { echo \"u@$host: Permission denied (publickey,password).\" >&2; exit 255; }\n"
    "      : > \"$cp\"; exit 0; fi\n"
    "    [ -e \"$cp\" ] || { echo \"u@$host: Permission denied (publickey,password).\" >&2; exit 255; }\n"
    "    if [ \"$host\" = ownfull ]; then case \"$cp\" in *-1) ;; *)\n"
    "      echo \"channel 2: open failed: administratively prohibited: open failed\" >&2; exit 255;; esac; fi;;\n"
    // ownroom: as ownm, but a master with a file <cp>.full refuses sessions,
    // and ssh's own login after that is denied (BatchMode, password only);
    // with "key" in that file it says nothing more.  <cp>.after-check,
    // .after-full and .after-run become the index file right after that step:
    // another process moved the index on just then.
    "  ownroom)\n"
    "    moved() { [ ! -e \"$cp.after-$1\" ] || mv \"$cp.after-$1\" \"${cp%-[0-9]}.idx\"; }\n"
    "    deny() { echo \"u@$host: Permission denied (publickey,password).\" >&2; exit 255; }\n"
    "    if [ -n \"$op\" ]; then [ -e \"$cp\" ] && { moved check; exit 0; }\n"
    "      echo \"Control socket connect($cp): No such file or directory\" >&2; exit 255; fi\n"
    "    if [ -n \"$master\" ]; then\n"
    "      ans=$(\"$SSH_ASKPASS\" \"u@$host's password: \") || deny\n"
    "      [ \"$ans\" = secret ] || deny\n"
    "      : > \"$cp\"; exit 0; fi\n"
    "    if [ -e \"$cp.full\" ]; then\n"
    "      echo \"channel 2: open failed: administratively prohibited: open failed\" >&2\n"
    "      moved full; [ -s \"$cp.full\" ] && exit 255; deny; fi\n"
    "    [ -e \"$cp\" ] || deny\n"
    "    moved run;;\n"
    "  noauth) echo \"u@noauth: Permission denied (publickey,password).\" >&2; exit 255;;\n"
    // MaxSessions: the first master is full, the overflow one (-1) is not.
    "  full)\n"
    "    [ -n \"$op\" ] && exit 0\n"
    "    case \"$cp\" in *-1) ;; *) echo \"channel 2: open failed: administratively prohibited: open failed\" >&2; exit 255;; esac;;\n"
    "  fwd)\n"
    "    [ -n \"$op\" ] && { echo \"Control socket connect($STUB_MASTER): No such file or directory\" >&2; exit 255; }\n"
    "    echo \"channel 0: open failed: administratively prohibited: open failed\" >&2\n"
    "    echo \"stdio forwarding failed\" >&2; exit 255;;\n"
    "  badkey) echo \"Host key verification failed.\" >&2; exit 255;;\n"
    "  down) echo \"ssh: connect to host down port 22: Connection refused\" >&2; exit 255;;\n"
    "  mux) echo \"mux_client_request_session: read from master failed: Broken pipe\" >&2; exit 255;;\n"
    "esac\n"
    // STUB_DATA filters what follows the script line on the way over.
    "[ -z \"$STUB_DATA\" ] || { { IFS= read -r l; printf '%s\\n' \"$l\"; eval \"$STUB_DATA\"; } |\n"
    "  sh -c \"$1\"; exit; }\n"
    "exec sh -c \"$1\"\n", 0755);
  setenv("STUB_LOG", log.c_str(), 1);
  unsetenv("ECCE_SSH_KEEPALIVE");

  auto make = [&](const string& host, const string& user = "") {
    OpenSshTransport* t = new OpenSshTransport(host, 0, user);
    t->setSshProgram(stub);
    return t;
  };

  // ---- the command line ----
  {
    sh("rm -f " + log);
    OpenSshTransport* t = make("node1", "alice");
    t->setJumpHost("front", 2200, "bob");
    t->setConnectTimeout(7);
    string err;
    bool ok = t->connect(err);
    string args = slurp(log);
    check("connect through the stand-in", ok && t->connected(), err);
    check("batch mode, no tty, no X",
          args.find("-T -x ") != string::npos &&
          args.find("-o BatchMode=yes") != string::npos &&
          args.find("-o ConnectTimeout=7") != string::npos, args);
    check("user and front end map to -l and -J",
          args.find("-l alice") != string::npos &&
          args.find("-J bob@front:2200") != string::npos &&
          args.find(" -- node1 sh -c ") != string::npos, args);
    check("front end reported as forwarded", t->jumpHost() == "front" && !t->nested());
    delete t;
  }

  OpenSshTransport* t = make("localhost");
  string err;
  check("connect", t->connect(err), err);

  // ---- running scripts, as in testTransport ----
  {
    TransportResult r0 = t->run("exit 0"), r3 = t->run("exit 3"),
                    rk = t->run("kill -TERM $$");
    check("exit status", r0.status == 0 && r3.status == 3 && rk.status == 143,
          std::to_string(r0.status) + "," + std::to_string(r3.status) + "," +
          std::to_string(rk.status));
  }
  {
    TransportResult r = t->run("echo out; echo err >&2");
    check("stdout and stderr stay separate", r.out == "out\n" && r.err == "err\n");
  }
  {
    TransportResult r = t->run(
      "head -c 3000000 /dev/zero & head -c 3000000 /dev/zero >&2; wait", 60);
    check("3 MB on both streams", r.status == 0 && r.out.size() == 3000000 &&
          r.err.size() == 3000000 && !r.timedOut);
  }
  {
    string s = "exit 7\n";
    while (s.size() < 1048576) s += "# padding padding padding padding padding\n";
    TransportResult r = t->run(s, 60);
    check("1 MB script", r.status == 7 && !r.timedOut, std::to_string(r.status));
  }
  {
    string s =
      "echo 'a!b'; echo \"`echo hi`\"; echo x >&2 2>&1\n"
      "cat <<'EOT'\nline ! `not run` $nothing\nEOT\n";
    TransportResult r = t->run(s);
    check("csh-hostile script verbatim", r.status == 0 &&
          r.out == "a!b\nhi\nline ! `not run` $nothing\n", r.out);
  }
  {
    TransportResult r = t->run("cat\necho after\nread x; echo \"got:$x\"\n", 5);
    check("script cannot read its own stdin",
          r.status == 0 && !r.timedOut && r.out == "after\ngot:\n", r.out);
  }
  {
    OpenSshTransport* d = make("localhost");
    string v = "a b 'c' \"d\" $HOME ! \\n `x`\nsecond line";
    d->setEnv("TT_VAL", v);
    setenv("TT_INHERITED", "yes", 1);
    d->unsetEnv("TT_INHERITED");
    d->setDir("/tmp");
    TransportResult r = d->run("printf %s \"$TT_VAL\"; echo; pwd; echo \"[${TT_INHERITED+set}]\"");
    check("setEnv, unsetEnv and setDir", r.out == v + "\n/tmp\n[]\n", r.out + r.err);
    d->setDir("/nonexistent/it's here");
    TransportResult m = d->run("echo unreachable");
    check("missing directory gives 97", m.status == 97 && m.out.empty(),
          std::to_string(m.status));
    delete d;
  }
  {
    double t0 = now();
    TransportResult r = t->run("sleep 30", 1);
    check("idle timeout", r.timedOut && now() - t0 < 4 && !r.error.empty(),
          std::to_string(now() - t0));
    double t1 = now();
    TransportResult s = t->run(
      "i=0; while [ $i -lt 8 ]; do echo line$i; i=$((i+1)); sleep 0.3; done", 1);
    check("steady output outlives the timeout",
          !s.timedOut && s.status == 0 && now() - t1 > 2.0, s.out + s.error);
  }
  {
    string marker = tmp + "/marker", e;
    double t0 = now();
    long pid = t->spawnDetached("sleep 1; echo done > '" + marker + "'", e);
    check("spawnDetached returns fast", pid > 0 && now() - t0 < 3, e);
    sleep(2);
    check("spawnDetached ran the script", slurp(marker) == "done\n");
    string lg = tmp + "/dlog";
    long p2 = t->spawnDetached("echo hello; echo oops >&2", e, lg);
    sleep(1);
    check("spawnDetached log file", p2 > 0 && slurp(lg) == "hello\noops\n", slurp(lg));
  }

  // ---- the messages users see ----
  {
    const string interactive = "ssh to noauth needs an interactive login; "
      "log in once with 'ssh noauth' (your connection sharing / two-factor), "
      "then try again.";
    // ssh -G must see a config of ours, not the tester's own.
    spit(tmp + "/empty.cfg", "");
    spit(tmp + "/shared.cfg", "Host noauth\n  ControlMaster auto\n  ControlPath " +
         tmp + "/cm-%C\n");
    OpenSshTransport* n = make("noauth");
    n->setConfigFile(tmp + "/empty.cfg");
    string e;
    bool ok = n->connect(e);
    check("refused login: the interactive-login message", !ok && e == interactive, e);
    TransportResult r = n->run("echo hi");
    check("refused login on a command: status -1, same message, mentions the connection",
          r.status == -1 && r.error == interactive &&
          r.error.find("connection") != string::npos, r.error);
    delete n;

    OpenSshTransport* sh1 = make("noauth", "u");
    sh1->setConfigFile(tmp + "/shared.cfg");
    ok = sh1->connect(e);
    const string noMaster = "No shared ssh connection to noauth is open. Run "
      "\"ssh noauth\" once in a terminal (that opens it), then try again.";
    check("shared host, no master: says no shared connection is open",
          !ok && e == noMaster && e.find("password") == string::npos, e);
    TransportResult sr = sh1->run("echo hi");
    check("the same on a command", sr.status == -1 && sr.error == noMaster,
          sr.error);
    delete sh1;

    OpenSshTransport* k = make("badkey");
    ok = k->connect(e);
    check("unknown host key: tells the user to ssh once",
          !ok && e.find("host key of badkey") != string::npos &&
          e.find("\"ssh badkey\"") != string::npos, e);
    delete k;

    OpenSshTransport* d = make("down");
    ok = d->connect(e);
    check("refused connection", !ok && e.find("ssh connection to down failed: "
          "ssh: connect to host down port 22: Connection refused") == 0, e);
    delete d;

    OpenSshTransport* m = make("mux");
    TransportResult mr = m->run("true");
    check("shared connection killed mid-way", mr.status == -1 &&
          mr.error.find("ssh connection to mux failed") == 0 &&
          mr.error.find("connection") != string::npos, mr.error);
    delete m;

    OpenSshTransport* x = new OpenSshTransport("localhost");
    x->setSshProgram("/nonexistent/ssh");
    TransportResult xr = x->run("true");
    check("no ssh client", xr.status == -1 && !xr.error.empty(), xr.error);
    delete x;

    check("explainFailure ignores ordinary text",
          OpenSshTransport::explainFailure("h", "ls: cannot access x\n").empty());
  }

  // ---- opening the shared connection through askpass ----
  {
    const string master = tmp + "/master", asklog = tmp + "/ask.log";
    setenv("STUB_MASTER", master.c_str(), 1);
    setenv("STUB_ASKLOG", asklog.c_str(), 1);
    const string ok = tmp + "/askpass-ok", cancel = tmp + "/askpass-cancel",
                 slow = tmp + "/askpass-slow";
    spit(ok, "#!/bin/sh\necho \"$1\" >> \"$STUB_ASKLOG\"\n[ -z \"$ECCE_ASKPASS_ANSWER\" ] || : > \"${ECCE_ASKPASS_ANSWER%/*}/asked\"\necho secret\n", 0755);
    spit(cancel, "#!/bin/sh\necho \"$1\" >> \"$STUB_ASKLOG\"\n[ -z \"$ECCE_ASKPASS_ANSWER\" ] || : > \"${ECCE_ASKPASS_ANSWER%/*}/asked\"\nexit 1\n", 0755);
    spit(slow, "#!/bin/sh\necho \"$1\" >> \"$STUB_ASKLOG\"\n[ -z \"$ECCE_ASKPASS_ANSWER\" ] || : > \"${ECCE_ASKPASS_ANSWER%/*}/asked\"\nsleep 30\necho secret\n", 0755);
    spit(tmp + "/shared.cfg", "Host noauth needmaster\n  ControlMaster auto\n  ControlPath " +
         tmp + "/cm-%C\n");
    const string noMaster = "No shared ssh connection to needmaster is open. Run "
      "\"ssh needmaster\" once in a terminal (that opens it), then try again.";
    auto asked = [&]() {
      string s = slurp(asklog);
      int n = 0;
      for (size_t i = 0; i < s.size(); i++) n += s[i] == '\n';
      return n;
    };
    auto mk = [&](const string& askpass) {
      OpenSshTransport* x = make("needmaster", "u");
      x->setConfigFile(tmp + "/shared.cfg");
      if (!askpass.empty()) x->setAskpass(askpass);
      return x;
    };
    string e;

    OpenSshTransport::forgetMasterAttempts();
    sh("rm -f " + master + " " + asklog);
    sh("rm -f " + log);
    OpenSshTransport* a = mk(ok);
    bool c = a->connect(e);
    check("no master: askpass answers and the connection is made", c, e);
    check("the master exists and askpass was asked once, with the prompt",
          slurp(master) == "" && access(master.c_str(), F_OK) == 0 && asked() == 1 &&
          slurp(asklog) == "u@needmaster's password: \n", slurp(asklog));
    string args = slurp(log);
    check("opened with -f -N, not in batch mode, askpass forced for that host and user",
          args.find("-f -N ") != string::npos && args.find("BatchMode=no") != string::npos &&
          args.find("env: force needmaster u") != string::npos, args);
    TransportResult r = a->run("echo hi");
    check("the command runs, and nothing more is asked",
          r.status == 0 && r.out == "hi\n" && asked() == 1, r.out + r.error);
    delete a;

    sh("rm -f " + master + " " + asklog);
    OpenSshTransport::forgetMasterAttempts();
    OpenSshTransport* b = mk(cancel);
    c = b->connect(e);
    check("cancelled: the no-shared-connection message", !c && e == noMaster, e);
    check("cancelled: asked once", asked() == 1);
    c = b->connect(e);
    check("not asked again straight away", !c && e == noMaster && asked() == 1,
          std::to_string(asked()));
    OpenSshTransport* b2 = mk(ok);
    c = b2->connect(e);
    check("nor by another connection to the same host", !c && e == noMaster && asked() == 1);
    // The user opened it by hand in the meantime.
    spit(master, "");
    c = b2->connect(e);
    check("a master opened by hand is used without asking", c && asked() == 1, e);
    delete b; delete b2;

    sh("rm -f " + master + " " + asklog);
    OpenSshTransport::forgetMasterAttempts();
    OpenSshTransport* n = mk("");
    sh("rm -f " + log);
    c = n->connect(e);
    check("no askpass: the message, and no attempt to open one",
          !c && e == noMaster && slurp(log).find("-f -N") == string::npos, e);
    delete n;

    OpenSshTransport::forgetMasterAttempts();
    OpenSshTransport* s = mk(slow);
    s->setAskTimeout(2);
    double t0 = now();
    c = s->connect(e);
    check("an unanswered prompt gives up", !c && e == noMaster && now() - t0 < 8 &&
          access(master.c_str(), F_OK) != 0, e + " after " + std::to_string(now() - t0));
    delete s;

    OpenSshTransport::forgetMasterAttempts();
    sh("rm -f " + asklog);
    OpenSshTransport* u = make("noauth", "u");
    u->setConfigFile(tmp + "/empty.cfg");
    u->setAskpass(ok);
    c = u->connect(e);
    check("a host that does not share connections is never asked about",
          !c && e.find("interactive login") != string::npos && asked() == 0, e);
    delete u;
  }

  // ---- ECCE's own master: processes that lose it together share one login ----
  {
    const string cd = tmp + "/cd";
    mkdir(cd.c_str(), 0700);
    setenv("ECCE_SSH_CONTROL_DIR", cd.c_str(), 1);
    spit(tmp + "/empty.cfg", "");
    const string asklog = tmp + "/own-ask.log";
    setenv("STUB_ASKLOG", asklog.c_str(), 1);
    const string ans = tmp + "/own-answer", cancel = tmp + "/own-cancel",
                 hang = tmp + "/own-hang";
    spit(ans, "#!/bin/sh\necho \"$1\" >> \"$STUB_ASKLOG\"\n[ -z \"$ECCE_ASKPASS_ANSWER\" ] || : > \"${ECCE_ASKPASS_ANSWER%/*}/asked\"\nsleep 1\necho secret\n", 0755);
    spit(cancel, "#!/bin/sh\necho \"$1\" >> \"$STUB_ASKLOG\"\n[ -z \"$ECCE_ASKPASS_ANSWER\" ] || : > \"${ECCE_ASKPASS_ANSWER%/*}/asked\"\nsleep 1\n"
         ": > \"$ECCE_ASKPASS_STATE\"\nexit 1\n", 0755);
    spit(hang, "#!/bin/sh\necho \"$1\" >> \"$STUB_ASKLOG\"\n[ -z \"$ECCE_ASKPASS_ANSWER\" ] || : > \"${ECCE_ASKPASS_ANSWER%/*}/asked\"\nsleep 30\necho secret\n", 0755);

    auto lines = [&](const string& f) {
      string x = slurp(f);
      int n = 0;
      for (size_t i = 0; i < x.size(); i++) n += x[i] == '\n';
      return n;
    };
    auto mk = [&](const string& host, const string& askpass) {
      OpenSshTransport* x = make(host, "u");
      x->setConfigFile(tmp + "/empty.cfg");
      x->setAskpass(askpass);
      x->setAskTimeout(2);
      return x;
    };
    // N processes, each with a transport of its own; one status byte each:
    // 1 connected, 2 cancelled or not answered, 4 refused, 8 asked.
    auto openers = [&](int n, const string& host, const string& askpass, bool run) {
      std::vector<int> codes;
      std::vector<pid_t> pids;
      std::vector<int> fds;
      for (int i = 0; i < n; i++) {
        int pp[2];
        if (pipe(pp) != 0) return codes;
        pid_t pid = fork();
        if (pid == 0) {
          close(pp[0]);
          OpenSshTransport* x = mk(host, askpass);
          string e;
          bool ok = run ? x->run("true").status == 0 : x->connect(e);
          char c = (ok ? 1 : 0) | (x->loginCancelled() ? 2 : 0) |
                   (x->loginRefused() ? 4 : 0) | (x->loginPrompted() ? 8 : 0);
          if (write(pp[1], &c, 1) != 1) _exit(1);
          _exit(0);
        }
        close(pp[1]);
        pids.push_back(pid);
        fds.push_back(pp[0]);
      }
      for (int i = 0; i < n; i++) {
        char c = 0;
        if (read(fds[i], &c, 1) != 1) c = -1;
        close(fds[i]);
        waitpid(pids[i], 0, 0);
        codes.push_back(c);
      }
      return codes;
    };
    auto count = [&](const std::vector<int>& v, int bit) {
      int k = 0;
      for (size_t i = 0; i < v.size(); i++) k += (v[i] & bit) != 0;
      return k;
    };
    auto fresh = [&]() { sh("rm -rf " + cd + "/* " + asklog); };
    const int N = 5;

    fresh();
    std::vector<int> v = openers(N, "ownm", ans, false);
    check("lost master, 5 processes, answered: all connect, one dialog",
          count(v, 1) == N && lines(asklog) == 1 && count(v, 8) == 1,
          std::to_string(count(v, 1)) + " ok, " + std::to_string(lines(asklog)) + " dialogs");

    fresh();
    v = openers(N, "ownm", cancel, false);
    check("cancelled: one dialog, nobody connects, all see a cancel",
          count(v, 1) == 0 && count(v, 2) == N && lines(asklog) == 1 && count(v, 8) == 1,
          std::to_string(lines(asklog)) + " dialogs, " + std::to_string(count(v, 2)) + " cancelled");
    check("cancelled: nobody is told the password was refused", count(v, 4) == 0);
    {
      OpenSshTransport* x = mk("ownm", ans);
      string o = slurp(x->controlSocketPath() + ".outcome");
      delete x;
      check("cancelled: the outcome is recorded", o.find(" cancelled\n") != string::npos, o);
    }
    // The next, later caller is held off by the recorded outcome too.
    v = openers(2, "ownm", ans, false);
    check("a later caller inside the window is not asked either",
          count(v, 1) == 0 && count(v, 2) == 2 && lines(asklog) == 1, std::to_string(lines(asklog)));

    fresh();
    double t0 = now();
    v = openers(N, "ownm", hang, false);
    check("no answer in time: one dialog, one wait, all see it as not answered",
          count(v, 1) == 0 && count(v, 2) == N && lines(asklog) == 1 && now() - t0 < 12,
          std::to_string(lines(asklog)) + " dialogs after " + std::to_string(now() - t0) + " s");

    // MaxSessions: five processes meet the refusal; the index moves once.
    fresh();
    {
      OpenSshTransport* x = mk("ownfull", ans);
      spit(x->controlSocketPath(), "");   // the first master is up, and full
      delete x;
    }
    v = openers(N, "ownfull", ans, true);
    string idxFile;
    {
      OpenSshTransport* x = mk("ownfull", ans);
      string f = x->controlSocketPath();
      delete x;
      // The index is kept next to the sockets, once per host.
      DIR* d = opendir(cd.c_str());
      while (struct dirent* en = readdir(d)) {
        string nm = en->d_name;
        if (nm.size() > 4 && nm.compare(nm.size() - 4, 4, ".idx") == 0) idxFile = cd + "/" + nm;
      }
      closedir(d);
    }
    check("overflow: every process gets through, one dialog for the new master",
          count(v, 1) == N && lines(asklog) == 1,
          std::to_string(count(v, 1)) + " ok, " + std::to_string(lines(asklog)) + " dialogs");
    check("overflow: the shared index moved exactly once", slurp(idxFile) == "1\n", slurp(idxFile));

    // #684: the index is at the last master, which is full, and the first
    // master died with the network.  The index comes round to it and one
    // shared login opens it; nobody is told a password was refused.
    string base;
    {
      OpenSshTransport* x = mk("ownroom", ans);
      sh("rm -rf " + cd + "/* " + asklog);
      base = x->controlSocketPath();
      delete x;
    }
    auto fullMasters = [&](int from) {
      sh("rm -rf " + cd + "/* " + asklog);
      for (int i = from; i <= 8; i++) {
        string m = i ? base + "-" + std::to_string(i) : base;
        spit(m, "");
        spit(m + ".full", "");
      }
      spit(base + ".idx", "8\n");
    };
    fullMasters(5);
    v = openers(N, "ownroom", ans, false);
    check("#684 last master full, first dead: all connect, one dialog",
          count(v, 1) == N && lines(asklog) == 1 && count(v, 4) == 0,
          std::to_string(count(v, 1)) + " ok, " + std::to_string(lines(asklog)) + " dialogs");
    check("#684 the index came round to the first master", slurp(base + ".idx") == "0\n",
          slurp(base + ".idx"));

    // The same race one step at a time: another process moves the index
    // between two steps of this one.  Nobody may be left on a master that
    // is not open, nor move the index a second time.
    auto alone = [&](const string& name, int dialogs, const string& idx,
                     RemoteTransport::Send how) {
      OpenSshTransport* x = mk("ownroom", ans);
      TransportResult r = x->run("echo here", 60, how);
      check(name, r.status == 0 && r.out == "here\n" && lines(asklog) == dialogs &&
            slurp(base + ".idx") == idx, r.error + r.err + " " +
            std::to_string(lines(asklog)) + " dialogs, index " + slurp(base + ".idx"));
      delete x;
    };
    fullMasters(8);
    spit(base + "-8.after-check", "0\n");
    alone("#684 the index moves on while the full master is checked", 1, "0\n",
          RemoteTransport::MayRepeat);
    fullMasters(8);
    spit(base, "");
    spit(base + "-8.full", "key");
    spit(base + "-8.after-full", "0\n");
    alone("#684 the index moved on already: joined, not moved again", 0, "0\n",
          RemoteTransport::MayRepeat);
    sh("rm -rf " + cd + "/* " + asklog);
    spit(base + ".after-check", "1\n");
    alone("#684 the index moves on after the login: the opened master is used",
          1, "1\n", RemoteTransport::MayRepeat);
    sh("rm -rf " + cd + "/* " + asklog);
    spit(base, "");
    spit(base + ".after-run", "1\n");
    alone("#684 the index moves on before the one sending: same master", 0,
          "1\n", RemoteTransport::Once);

    // Every master full: no dialog, no "refused", and the caller is told so
    // (RCommand then neither falls back to libssh nor parks it as a login).
    fullMasters(0);
    {
      OpenSshTransport* x = mk("ownroom", ans);
      string e;
      bool ok = x->connect(e);
      check("#684 all masters full: not connected, sessions full, not refused",
            !ok && x->sessionsFull() && !x->loginRefused() && !x->loginCancelled() &&
            e.find("session limit") != string::npos && lines(asklog) == 0, e);
      delete x;
    }
    unsetenv("ECCE_SSH_CONTROL_DIR");
  }

  // ---- files ----
  {
    string src = tmp + "/src.bin", dst = tmp + "/dst.bin", back = tmp + "/back.bin";
    string data;
    for (int i = 0; i < 3 * 1024 * 1024 + 17; i++) data += (char)(i * 31 + i / 251);
    data[100] = 0; data[200] = '\n';
    spit(src, data, 0750);
    string e;
    bool p = t->put(src, dst, e);
    struct stat sb;
    stat(dst.c_str(), &sb);
    check("put: bytes and mode", p && slurp(dst) == data && (sb.st_mode & 07777) == 0750, e);
    bool g = t->get(dst, back, e);
    stat(back.c_str(), &sb);
    check("get: bytes and mode", g && slurp(back) == data && (sb.st_mode & 07777) == 0750, e);
    check("get of a missing file fails with a message",
          !t->get(tmp + "/nonexistent", tmp + "/x", e) && !e.empty(), e);
    check("put into a missing directory fails with a message",
          !t->put(src, tmp + "/nodir/f", e) && !e.empty(), e);
    string weird = tmp + "/it's a \"file\" $x";
    check("a name that needs quoting", t->put(src, weird, e) && slurp(weird) == data, e);
    setenv("STUB_DATA", "head -c 100000", 1);
    check("put: what arrives short is no file", !t->put(src, tmp + "/short", e) &&
          access((tmp + "/short").c_str(), F_OK) != 0 && !e.empty(), e);
    unsetenv("STUB_DATA");
    // As on Windows: text gets the line ends of the other side, a file with a
    // NUL or a Ctrl-Z arrives byte for byte, and sizes are of what was sent.
    SendFile::unixLines = true;
    const string edge(65535, 'x');   // the CR LF lies across two reads
    struct { const char* name; string is, want; } kinds[] = {
      {"text", "a\r\nb\r\r\nc\rd\n\r", "a\nb\r\nc\rd\n\r"},
      {"edge", edge + "\r\n", edge + "\n"}, {"unix", "a\nb\n", "a\nb\n"},
      {"empty", "", ""}, {"binary", data, data},
      {"nul", string("a\r\n\0b\r\n", 8), string("a\r\n\0b\r\n", 8)},
      {"ctrlz", edge + "\r\n\x1a\r\n", edge + "\r\n\x1a\r\n"}};
    for (const auto& k : kinds) {
      const string from = tmp + "/win-" + k.name, to = from + ".sent";
      spit(from, k.is);
      check("put as from Windows: " + string(k.name),
            t->put(from, to, e) && slurp(to) == k.want, e);
    }
    setenv("STUB_DATA", "head -c 9", 1);
    check("put as from Windows: a short text is no file",
          !t->put(tmp + "/win-text", tmp + "/win-short", e) &&
          access((tmp + "/win-short").c_str(), F_OK) != 0, e);
    unsetenv("STUB_DATA");
    mkdir((tmp + "/folder").c_str(), 0755);
    for (const bool as : {true, false}) {
      SendFile::unixLines = as;   // a folder opens, but gives a read error
      e.clear();
      check("put: a failed read is no end of the file",
            !t->put(tmp + "/folder", tmp + "/fromfolder", e) &&
            access((tmp + "/fromfolder").c_str(), F_OK) != 0 && !e.empty(), e);
    }
    spit(tmp + "/home_marker", "m");
    setenv("HOME", tmp.c_str(), 1);
    check("~ expands on the remote side", t->put(src, "~/tilde.bin", e) &&
          slurp(tmp + "/tilde.bin") == data, e);
    check("remoteKind", t->remoteKind(tmp) == 1 && t->remoteKind(src) == 0 &&
          t->remoteKind(tmp + "/nope") == -1);
    std::vector<string> g1;
    check("remoteGlob", t->remoteGlob(tmp + "/*.bin", g1, e) && g1.size() >= 3 &&
          g1[0] == tmp + "/back.bin", e);
    check("remoteGlob without a match is an error",
          !t->remoteGlob(tmp + "/nomatch*", g1, e) && !e.empty());
  }
  {
    string e;
    sh("mkdir -p " + tmp + "/tree/sub && echo a > " + tmp + "/tree/a && "
       "echo b > " + tmp + "/tree/sub/b && chmod 755 " + tmp + "/tree/a && "
       "mkdir " + tmp + "/into");
    check("putTree into an existing directory lands inside",
          t->putTree(tmp + "/tree", tmp + "/into", e) &&
          slurp(tmp + "/into/tree/sub/b") == "b\n", e);
    struct stat sb;
    stat((tmp + "/into/tree/a").c_str(), &sb);
    check("putTree keeps modes", (sb.st_mode & 0777) == 0755);
    check("putTree to a new name", t->putTree(tmp + "/tree", tmp + "/renamed", e) &&
          slurp(tmp + "/renamed/a") == "a\n", e);
    sh("mkdir " + tmp + "/gdst");
    check("getTree into an existing directory lands inside",
          t->getTree(tmp + "/tree", tmp + "/gdst", e) &&
          slurp(tmp + "/gdst/tree/sub/b") == "b\n", e);
    check("getTree to a new name", t->getTree(tmp + "/tree", tmp + "/gnew", e) &&
          slurp(tmp + "/gnew/a") == "a\n", e);
    check("getTree of a file", t->getTree(tmp + "/tree/a", tmp + "/gfile", e) &&
          slurp(tmp + "/gfile") == "a\n", e);
    check("getTree of nothing fails", !t->getTree(tmp + "/nothing", tmp + "/gx", e));
  }

  // ---- streams ----
  {
    string e;
    t->setDir(tmp);
    int fd = -1;
    RemoteStream* s = t->openStream("pwd; echo err 1>&2; cat; echo after-eof", fd, e);
    check("stream opens", s && fd > 2, e);
    string first = readFor(fd, "err\n", 5000);
    check("stream runs in the directory with stderr merged",
          first.find(tmp + "\n") != string::npos && first.find("err\n") != string::npos);
    ssize_t w = write(fd, "ping 1\n", 7);
    check("write reaches the script", w == 7 &&
          readFor(fd, "ping 1\n", 5000).find("ping 1\n") != string::npos);
    string big(200000, 'x');
    big += "\n";
    size_t off = 0;
    string got;
    while (off < big.size() || got.size() < big.size()) {
      if (off < big.size()) {
        ssize_t n = write(fd, big.data() + off, big.size() - off);
        if (n > 0) off += n;
      }
      fd_set f; FD_ZERO(&f); FD_SET(fd, &f);
      struct timeval tv = { 0, 20000 };
      if (select(fd + 1, &f, 0, 0, &tv) > 0) {
        char b[65536];
        ssize_t n = read(fd, b, sizeof b);
        if (n <= 0) break;
        got.append(b, n);
      }
    }
    check("a large reply survives in both directions", got == big, std::to_string(got.size()));
    double t0 = now();
    t->closeStream(s, 3000);
    check("closeStream is prompt", now() - t0 < 4, std::to_string(now() - t0));
    // Nothing of the script is left running.
    check("closeStream ended the cat", sh("pgrep -f 'cat' -P 1 >/dev/null 2>&1; true") == 0);
  }
  {
    string e;
    int fd = -1;
    RemoteStream* s = t->openStream("echo up; sleep 60", fd, e);
    readFor(fd, "up\n", 5000);
    usleep(300000);   // let the script reach its sleep: a signal during fork() orphans it
    double t0 = now();
    t->interruptStream(s);
    string rest = readFor(fd, "NEVER", 3000);   // returns at EOF
    char c;
    bool eof = read(fd, &c, 1) == 0;
    check("interruptStream ends the stream", eof && now() - t0 < 3.5, std::to_string(now() - t0));
    t->closeStream(s, 500);
    int fd2 = -1;
    RemoteStream* n = make("noauth")->openStream("cat", fd2, e);
    // The stand-in exits at once, so the script cannot be delivered.
    char b[16];
    ssize_t r = n ? read(fd2, b, sizeof b) : 0;
    check("a stream that cannot connect shows EOF, not junk", !n || r == 0 || r < 0);
    if (n) make("noauth")->closeStream(n, 100);
  }
  delete t;

  // ---- choosing the backend ----
  {
    check("default config: no sharing", !OpenSshTransport::sharesConnection(
      "host x\ncontrolmaster false\ncontrolpersist no\n"));
    check("ControlMaster auto: sharing", OpenSshTransport::sharesConnection(
      "controlmaster auto\ncontrolpath /home/u/.ssh/cm-1\ncontrolpersist 600\n"));
    check("ControlMaster true: sharing", OpenSshTransport::sharesConnection("controlmaster true\n"));
    check("ControlMaster autoask: sharing", OpenSshTransport::sharesConnection("controlmaster autoask\n"));
    check("ControlPath alone: sharing (a master started by hand)",
          OpenSshTransport::sharesConnection("controlmaster false\ncontrolpath /tmp/x-u\n"));
    check("ControlPath none: no sharing", !OpenSshTransport::sharesConnection(
      "controlmaster no\ncontrolpath none\n"));
    check("empty output: no sharing", !OpenSshTransport::sharesConnection(""));
    check("case does not matter", OpenSshTransport::sharesConnection("ControlMaster Auto\n"));
    check("CRLF (Windows ssh.exe): no sharing", !OpenSshTransport::sharesConnection(
      "host x\r\ncontrolmaster false\r\nproxyusefdpass no\r\ncontrolpersist no\r\n"));
    check("CRLF: ControlMaster auto still sharing",
          OpenSshTransport::sharesConnection("controlmaster auto\r\n"));
    check("CRLF: no proxy", !OpenSshTransport::proxiesConnection(
      "host x\r\nproxyusefdpass no\r\n"));

    // The real ssh -G on private config files.
    string c1 = tmp + "/cfg_cm", c2 = tmp + "/cfg_plain", c3 = tmp + "/cfg_path",
           c4 = tmp + "/cfg_none";
    spit(c1, "Host shared\n  ControlMaster auto\n  ControlPath ~/.ssh/cm-%C\n  ControlPersist 10m\n");
    spit(c2, "Host plain\n  User nobody\n");
    spit(c3, "Host pathonly\n  ControlPath /tmp/cm-%r@%h\n");
    spit(c4, "Host off\n  ControlMaster no\n  ControlPath none\n");
    check("ssh -G: ControlMaster auto + ControlPath",
          OpenSshTransport::configSharesConnection("shared", "", c1));
    check("ssh -G: host without sharing",
          !OpenSshTransport::configSharesConnection("plain", "", c2));
    check("ssh -G: ControlPath only",
          OpenSshTransport::configSharesConnection("pathonly", "", c3));
    check("ssh -G: explicitly off",
          !OpenSshTransport::configSharesConnection("off", "", c4));
    check("ssh -G: another host of the same file is unaffected",
          !OpenSshTransport::configSharesConnection("elsewhere", "", c1));

    check("proxyjump: proxied", OpenSshTransport::proxiesConnection(
      "proxyusefdpass no\nproxyjump u@jump\n"));
    check("proxycommand: proxied", OpenSshTransport::proxiesConnection(
      "proxycommand ssh -W %h:%p jump\n"));
    check("proxyusefdpass alone: not proxied", !OpenSshTransport::proxiesConnection(
      "proxyusefdpass no\ncontrolmaster false\n"));
    check("proxyjump none: not proxied", !OpenSshTransport::proxiesConnection("proxyjump none\n"));
    string c5 = tmp + "/cfg_pj";
    spit(c5, "Host viajump\n  ProxyJump u@somewhere\nHost viacmd\n  ProxyCommand ssh -W %h:%p x\n"
             "Host pjshared\n  ProxyJump somewhere\n  ControlMaster auto\n  ControlPath ~/.ssh/cm-%C\n");
    check("ssh -G: ProxyJump", OpenSshTransport::configProxiesConnection("viajump", "", c5));
    check("ssh -G: ProxyCommand", OpenSshTransport::configProxiesConnection("viacmd", "", c5));
    check("ssh -G: no proxy", !OpenSshTransport::configProxiesConnection("direct", "", c5));

    typedef OpenSshTransport O;
    unsetenv("ECCE_SSH_BACKEND");
    check("auto: ProxyJump -> openssh", O::backendFor("viajump", "", c5) == O::BACKEND_OPENSSH);
    check("auto: ProxyCommand -> openssh", O::backendFor("viacmd", "", c5) == O::BACKEND_OPENSSH);
    check("auto: no proxy -> libssh", O::backendFor("direct", "", c5) == O::BACKEND_LIBSSH);
    check("a proxied host that shares is left alone",
          O::configSharesConnection("pjshared", "", c5) &&
          O::configProxiesConnection("pjshared", "", c5));
    check("auto: shared -> openssh", O::backendFor("shared", "", c1) == O::BACKEND_OPENSSH);
    check("auto: plain -> libssh", O::backendFor("plain", "", c2) == O::BACKEND_LIBSSH);
    setenv("ECCE_SSH_BACKEND", "libssh", 1);
    check("ECCE_SSH_BACKEND=libssh wins", O::backendFor("shared", "", c1) == O::BACKEND_LIBSSH);
    check("ECCE_SSH_BACKEND=libssh wins over a proxy", O::backendFor("viajump", "", c5) == O::BACKEND_LIBSSH);
    setenv("ECCE_SSH_BACKEND", "openssh", 1);
    check("ECCE_SSH_BACKEND=openssh wins", O::backendFor("plain", "", c2) == O::BACKEND_OPENSSH);
    setenv("ECCE_SSH_BACKEND", "auto", 1);
    check("ECCE_SSH_BACKEND=auto", O::backendFor("shared", "", c1) == O::BACKEND_OPENSSH);
    setenv("ECCE_SSH_BACKEND", "bogus", 1);
    check("an unknown value means auto", O::requestedBackend() == O::BACKEND_AUTO);
    unsetenv("ECCE_SSH_BACKEND");
  }

  // ECCE_SSH_CONTROL_DIR: an owned master for every host.
  {
    typedef OpenSshTransport O;
    unsetenv("ECCE_SSH_BACKEND");
    unsetenv("ECCE_SSH_FRONTEND");
    string plain = tmp + "/cfg_own";
    spit(plain, "Host plain\n  User x\nHost usershared\n  ControlMaster auto\n"
                "  ControlPath ~/.ssh/cm-%C\n");
    string cd = tmp + "/cdir";
    mkdir(cd.c_str(), 0700);
    chmod(cd.c_str(), 0700);

    unsetenv("ECCE_SSH_CONTROL_DIR");
    check("control dir unset: plain -> libssh", O::backendFor("plain", "", plain) == O::BACKEND_LIBSSH);
    {
      O t("plain", 0, "x");
      t.setConfigFile(plain);
      check("control dir unset: no socket", t.controlSocketPath().empty());
      check("control dir unset: no Control args", t.controlArgs().empty());
    }

    setenv("ECCE_SSH_CONTROL_DIR", cd.c_str(), 1);
#ifdef _WIN32
    check("windows: control dir ignored", O::backendFor("plain", "", plain) == O::BACKEND_LIBSSH);
#else
    check("control dir set: plain -> openssh", O::backendFor("plain", "", plain) == O::BACKEND_OPENSSH);
    check("control dir set: ECCE_SSH_BACKEND=libssh still wins",
      (setenv("ECCE_SSH_BACKEND", "libssh", 1), O::backendFor("plain", "", plain) == O::BACKEND_LIBSSH));
    unsetenv("ECCE_SSH_BACKEND");
    check("control dir set: nested front end -> libssh",
      (setenv("ECCE_SSH_FRONTEND", "nested", 1),
       O::backendFor("plain", "", plain, "front") == O::BACKEND_LIBSSH));
    check("control dir set: forward front end -> openssh",
      (setenv("ECCE_SSH_FRONTEND", "forward", 1),
       O::backendFor("plain", "", plain, "front") == O::BACKEND_OPENSSH));
    unsetenv("ECCE_SSH_FRONTEND");

    O a("plain", 0, "x");
    a.setConfigFile(plain);
    string sock = a.controlSocketPath();
    string base = sock.substr(sock.rfind('/') + 1);
    check("socket is in the control dir", sock.compare(0, cd.size() + 1, cd + "/") == 0, sock);
    check("socket name is 16 hex digits", base.size() == 16 &&
          base.find_first_not_of("0123456789abcdef") == string::npos, base);
    O a2("plain", 0, "x");
    a2.setConfigFile(plain);
    check("socket name is stable", a2.controlSocketPath() == sock);
    O b1("plain", 22, "x"), b2("plain", 0, "y"), b3("plain", 0, "x"), b4("other", 0, "x");
    b3.setJumpHost("jump");
    b1.setConfigFile(plain); b2.setConfigFile(plain);
    b3.setConfigFile(plain); b4.setConfigFile(plain);
    check("socket differs by port, user, jump host and host",
          b1.controlSocketPath() != sock && b2.controlSocketPath() != sock &&
          b3.controlSocketPath() != sock && b4.controlSocketPath() != sock);
    bool hasPath = false, hasPersist = false;
    std::vector<string> ca = a.controlArgs();
    for (size_t i = 0; i < ca.size(); i++) {
      if (ca[i] == "ControlPath=" + sock) hasPath = true;
      if (ca[i] == "ControlPersist=8h") hasPersist = true;
    }
    check("controlArgs: ControlPath and ControlPersist=8h", hasPath && hasPersist);
    setenv("ECCE_SSH_CONTROL_PERSIST", "2h", 1);
    bool p2 = false;
    ca = a.controlArgs();
    for (size_t i = 0; i < ca.size(); i++) if (ca[i] == "ControlPersist=2h") p2 = true;
    check("ECCE_SSH_CONTROL_PERSIST overrides", p2);
    unsetenv("ECCE_SSH_CONTROL_PERSIST");

    O us("usershared", 0, "x");
    us.setConfigFile(plain);
    check("user ControlMaster wins: no socket of ours", us.controlSocketPath().empty());
    check("user ControlMaster wins: no Control args", us.controlArgs().empty());

    // refused directories fall back to today's behaviour
    string wide = tmp + "/wide";
    mkdir(wide.c_str(), 0755);
    chmod(wide.c_str(), 0755);
    setenv("ECCE_SSH_CONTROL_DIR", wide.c_str(), 1);
    check("group-readable dir refused", O::ownedControlDir().empty() &&
          O::backendFor("plain", "", plain) == O::BACKEND_LIBSSH);
    string link = tmp + "/link";
    symlink(cd.c_str(), link.c_str());
    setenv("ECCE_SSH_CONTROL_DIR", link.c_str(), 1);
    check("symlinked dir refused", O::ownedControlDir().empty());
    setenv("ECCE_SSH_CONTROL_DIR", (wide + "/gone").c_str(), 1);
    check("missing dir under a shared parent refused", O::ownedControlDir().empty());
    // #666: a reaper removed it after ecce set it up; made again, reapable.
    {
      string priv = tmp + "/priv", gone = priv + "/gone";
      mkdir(priv.c_str(), 0700);
      setenv("ECCE_SSH_CONTROL_DIR", gone.c_str(), 1);
      struct stat gs;
      check("missing dir in a private parent made again",
            O::ownedControlDir() == gone && lstat(gone.c_str(), &gs) == 0 &&
            (gs.st_mode & 0777) == 0700 &&
            access((gone + "/.state").c_str(), F_OK) == 0 &&
            access((gone + "/.home").c_str(), F_OK) == 0);
    }
    string longd = tmp + "/" + string(90, 'd');
    mkdir(longd.c_str(), 0700);
    setenv("ECCE_SSH_CONTROL_DIR", longd.c_str(), 1);
    check("too long for a socket name: refused", O::ownedControlDir().empty() &&
          O::backendFor("plain", "", plain) == O::BACKEND_LIBSSH);
    // the longest directory that still fits: 104 - 1 - 19 - 17
    string fit = tmp.size() < 66 ? tmp + "/" + string(66 - tmp.size() - 1, 'f') : "";
    if (!fit.empty()) {
      mkdir(fit.c_str(), 0700);
      setenv("ECCE_SSH_CONTROL_DIR", fit.c_str(), 1);
      check("longest fitting dir accepted", O::ownedControlDir() == fit);
    }
    // MaxSessions overflow: the refused command moves to master -1 and stays there.
    setenv("ECCE_SSH_CONTROL_DIR", cd.c_str(), 1);
    setenv("ECCE_SSH_BACKEND", "openssh", 1);
    {
      OpenSshTransport* f = make("full", "x");
      f->setConfigFile(plain);
      TransportResult fr = f->run("echo hi");
      check("overflow: command runs on the next master", fr.status == 0 &&
            fr.out == "hi\n", fr.out + fr.err + fr.error);
      string lg = slurp(log);
      check("overflow: second master socket named <hash>-1",
            lg.find(f->controlSocketPath()) != string::npos &&
            f->controlSocketPath().size() > 2 &&
            f->controlSocketPath().compare(f->controlSocketPath().size() - 2, 2, "-1") == 0,
            f->controlSocketPath());
      sh(": > '" + log + "'");
      f->run("echo again");
      lg = slurp(log);
      check("overflow: later commands go straight to it",
            lg.find("administratively") == string::npos &&
            lg.find("-1 ") != string::npos, lg);
      delete f;
    }
    // A front end that refuses forwarding: that host moves to libssh.
    {
      unsetenv("ECCE_SSH_BACKEND");
      O::Backend before = O::backendFor("fwd", "x", "", "front");
      OpenSshTransport* f = make("fwd", "x");
      f->setConfigFile(plain);
      f->setJumpHost("front");
      TransportResult fr = f->run("echo hi");
      delete f;
      check("forwarding refused: openssh first", before == O::BACKEND_OPENSSH);
      check("forwarding refused: command failed", fr.status != 0);
      check("forwarding refused: host now on libssh",
            O::forwardingRefused("fwd", "front") &&
            O::backendFor("fwd", "x", "", "front") == O::BACKEND_LIBSSH);
      check("forwarding refused: other routes unchanged",
            O::backendFor("fwd", "x", "", "other") == O::BACKEND_OPENSSH);
    }
    unsetenv("ECCE_SSH_BACKEND");
    unsetenv("ECCE_SSH_CONTROL_DIR");
#endif
  }

  sh("rm -rf '" + tmp + "'");
  std::cout << (failures ? "FAILED" : "all passed") << std::endl;
  return failures ? 1 : 0;
}
