// The pipe with the logins exists before the program that reads it is
// started (#546): a name that is free until then could be taken by somebody
// else.  Two callers that fork, RCommand::bgcommand and eccejobmaster
// (argv[1]), each with a stand-in for the program they start; CTest preloads
// slow_mkfifo on Linux.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

#include <sys/stat.h>
#include <unistd.h>

#include "comm/RCommand.H"
#include "tdat/AuthCache.H"

using namespace std;

static int failures = 0;

static void check(bool ok, const string& name)
{
  cout << (ok ? "ok   " : "FAIL ") << name << endl;
  if (!ok) failures++;
}

static string firstLine(const string& path)
{
  string s;
  ifstream f(path.c_str());
  getline(f, s);
  return s;
}

int main(int argc, char** argv)
{
  char dir[] = "/tmp/pipe-first-XXXXXX";
  if (argc < 2 || !mkdtemp(dir)) return 1;
  const string d = dir, bin = d + "/bin";
  mkdir(bin.c_str(), 0700);
  for (const char* v : {"HOME", "ECCE_HOME", "ECCE_REALUSERHOME", "ECCE_TMPDIR"})
    setenv(v, dir, 1);
  setenv("ECCE_NO_MESSAGING", "1", 1);
  setenv("ECCE_JOB_LOGMODE", "yes", 1);        // eccejobmaster keeps its folder

  // Notes whether its -pipe was there at the start, then reads it.
  for (const char* prog : {"ecmd", "eccejobstore"}) {
    const string p = bin + "/" + prog;
    ofstream f(p.c_str());
    f << "#!/bin/sh\n"
         "while [ $# -gt 0 ] && [ \"$1\" != -pipe ]; do shift; done\n"
         "if [ -p \"$2\" ]; then r=there; else r=missing; sleep 2; fi\n"
         "n=$(grep -c dummy \"$2\"); rm -f \"$2\"\n"
         "echo \"$r $n\" > " << d << "/" << prog << ".tmp\n"
         "mv " << d << "/" << prog << ".tmp " << d << "/" << prog << ".saw\n";
    f.close();
    chmod(p.c_str(), 0700);
  }
  AuthCache::getCache().addAuthentication("http://localhost:1/Ecce/", "alice",
                                          "dummy", "", false);

  string err;
  check(RCommand::bgcommand("true", err, "localhost", "ssh", "alice", ""),
        "bgcommand starts " + err);
  for (int i = 0; i < 100 && access((d + "/ecmd.saw").c_str(), F_OK) != 0; i++)
    usleep(100000);
  string saw = firstLine(d + "/ecmd.saw");
  check(saw == "there 1", "ecmd: the pipe was there, with one login (" + saw + ")");

  const string job = d + "/job", in = d + "/in";
  mkdir(job.c_str(), 0700);
  { ofstream f((job + "/store.conf").c_str()); f << "\n"; }
  {
    AuthHandOver h(in, "1\nhttp://localhost:1/Ecce/|alice|dummy\n");
    const string cmd = string("'") + argv[1] + "' -pipe " + in +
      " a b c http://localhost:1/Ecce/x d 1 " + job + "/store.conf >/dev/null 2>&1";
    if (system(cmd.c_str()) == -1) failures++;
    h.giveUp();
    h.wait();
  }
  saw = firstLine(d + "/eccejobstore.saw");
  check(saw == "there 1", "eccejobstore: the pipe was there, with one login (" + saw + ")");

  if (system(("rm -rf '" + d + "'").c_str()) != 0) failures++;
  return failures ? 1 : 0;
}
