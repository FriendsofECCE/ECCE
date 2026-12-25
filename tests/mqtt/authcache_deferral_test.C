// A login on another thread hands eccesshmaster the passwords as they were
// when it was started, with what it has learned since, and does not read the
// AuthCache of the window's thread (#780).
//
//   authcache_deferral_test <source dir>

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <fstream>
#include <iostream>
#include <string>
#include <thread>

#include "comm/RCommand.H"
#include "tdat/AuthCache.H"

using namespace std;

static int g_fail = 0;
static void check(bool ok, const string& what)
{
  cout << (ok ? "PASS  " : "FAIL  ") << what << endl;
  if (!ok) g_fail++;
}

int main(int argc, char** argv)
{
  char dir[] = "/tmp/authcache-deferral-XXXXXX";
  if (!mkdtemp(dir)) return 1;
  setenv("HOME", dir, 1);
  setenv("ECCE_REALUSERHOME", dir, 1);
  if (argc >= 2) setenv("ECCE_HOME", argv[1], 1);
  setenv("ECCE_NO_MESSAGING", "1", 1);
  setenv("ECCE_AUTHCACHE_NO_BROADCAST", "1", 1);
  setenv("ECCE_TEST_AUTHCACHE_THREAD", "1", 1);
  unsetenv("ECCE_SESSION_ID");

  AuthCache& c = AuthCache::getCache();
  c.flushCache();
  c.addAuthentication("ssh://hosta.example.org", "alice", "old-a", "", false);
  c.addAuthentication("ssh://hostb.example.org", "alice", "pw|b", "", false);
  c.addAuthentication("ssh://hostc.example.org", "alice", "pw-c", "", false);
  check(RCommand::masterPassData() == c.pipeData(),
        "without a deferral: the cache as it is");

  RCommand::PassCacheDeferral d;
  RCommand::prefetchPassCache(d, "ssh", "hosta.example.org", "alice");
  c.addAuthentication("ssh://later.example.org", "alice", "pw-later", "", false);
  string data;
  std::thread login([&]() {
    RCommand::deferPassCache(&d);
    d.known["ssh://hosta.example.org\talice"] = "new-a";   // as setPassCache does
    d.known["ssh://hostd.example.org\talice"] = "pw-d";   // as setPassCache does
    d.known["ssh://hostc.example.org\talice"] = "";       // as forgetPassCache does
    data = RCommand::masterPassData();
    RCommand::deferPassCache(0);
  });
  login.join();
  auto has = [&data](const string& row) {
    return data.find("\n" + row + "\n") != string::npos;
  };
  check(data.compare(0, 2, "3\n") == 0, "three entries are handed over");
  check(has("ssh://hosta.example.org/|alice|new-a") &&
        data.find("old-a") == string::npos, "a newer password replaces the old one");
  check(has("ssh://hostd.example.org/|alice|pw-d"), "a learned password is there");
  check(has("ssh://hostb.example.org/|alice|pw|b"), "one that was not used is kept");
  check(data.find("hostc") == string::npos, "a forgotten one is left out");
  check(data.find("later") == string::npos, "the live cache is not read");

  //  Work given to another thread through offThread: a stored password is
  //  used, and the cache itself is not (its watch would say so on stderr).
  const string said = string(dir) + "/stderr";
  const int keep = dup(2);
  if (!freopen(said.c_str(), "w", stderr)) return 1;
  bool threw = false;
  std::thread worker([&threw, job = RCommand::offThread({"ssh"},
      {"hostb.example.org", ""}, "alice", [&data]() {
        data = RCommand::masterPassData();
        throw 1;
      })]() {
    try { job(); } catch (int) { threw = true; }
  });
  worker.join();
  fflush(stderr);
  dup2(keep, 2);
  check(threw && has("ssh://hostb.example.org/|alice|pw|b"),
        "offThread: the work has the stored passwords, and its throw arrives");
  string word;
  std::ifstream in(said);
  check(!(in >> word), "offThread: the live cache is not used");
  unlink(said.c_str());
  c.flushCache();
  rmdir(dir);
  return g_fail ? 1 : 0;
}
