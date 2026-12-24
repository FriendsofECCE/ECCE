// The client side of shared_login_test.sh: programs that use ECCE's shared
// login through eccesshmaster, as the Launcher and the job stores do (#546).
//   testSharedLogin rule                       the lifetime rule, no server
//   testSharedLogin run HOST PORT USER         one command, "ok" or the error
//   testSharedLogin hold HOST PORT USER N      N streams at once, one line
//     each; a line on stdin writes through all of them; ends with stdin
#include "comm/RCommand.H"
#include "comm/SshMaster.H"
#include "comm/SshTransport.H"

#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

static int rule()
{
  int bad = 0;
  auto is = [&bad](bool want, bool got, const char* what) {
    printf("%s: %s\n", want == got ? "ok" : "FAILED", what);
    if (want != got) bad++;
  };
  using SshMaster::loginOver;
  is(false, loginOver(true, true, 36000, 0, false, 300), "ECCE open, ten hours unused: stays");
  is(true, loginOver(true, true, 700, 0, true, 600), "a set idle time holds with ECCE open");
  is(false, loginOver(false, true, 5, 5, false, 300), "just closed: a starting job store has time");
  is(true, loginOver(false, true, 40, 40, false, 300), "closed: ends");
  is(false, loginOver(false, true, 5, 4000, false, 300), "closed, the watched job ended just now");
  is(true, loginOver(false, true, 40, 40, true, 28800), "a long idle time does not outlive ECCE");
  is(false, loginOver(false, false, 200, 0, false, 300), "a script: the idle time");
  is(true, loginOver(false, false, 300, 0, false, 300), "a script: its end");
  return bad ? 1 : 0;
}

static std::string readFor(int fd, size_t want)
{
  std::string s;
  char b[256];
  while (s.size() < want) {
    ssize_t n = read(fd, b, sizeof b);
    if (n <= 0) break;
    s.append(b, n);
  }
  return s;
}

int main(int argc, char** argv)
{
  const std::string mode = argc > 1 ? argv[1] : "";
  if (mode == "rule") return rule();
  if (argc < 5) return 2;
  RCommand rc(argv[2], "ssh", "bash", argv[4], "", "", "", "", "", "",
              atoi(argv[3]), true);
  if (!rc.isOpen()) {
    std::cout << "login failed:" << (rc.loginCancelled() ? " cancelled" : "")
              << (rc.loginRefused() ? " refused" : "")
              << (rc.loginUnreachable() ? " unreachable" : "") << " "
              << rc.commError() << std::endl;
    return 1;
  }
  SshTransport* t = rc.libsshTransport();
  if (!t || !t->viaMaster()) { std::cout << "not shared" << std::endl; return 1; }
  if (mode == "run") {
    TransportResult r = t->run("echo ok\n", 60);
    std::cout << (r.status == 0 ? r.out : "failed: " + r.error + "\n") << std::flush;
    return r.status == 0 ? 0 : 1;
  }
  const int n = argc > 5 ? atoi(argv[5]) : 1;
  std::vector<int> fds;
  for (int i = 0; i < n; i++) {
    int fd = -1;
    std::string err;
    RemoteStream* s = t->openStream("echo up; exec cat", fd, err);
    if (s && readFor(fd, 3) == "up\n") { std::cout << "up" << std::endl; fds.push_back(fd); }
    else std::cout << "failed: " << err << std::endl;
  }
  std::cout << "held " << fds.size() << std::endl;
  std::string line;
  while (std::getline(std::cin, line)) {
    size_t good = 0;
    for (size_t i = 0; i < fds.size(); i++)
      if (write(fds[i], "ping\n", 5) == 5 && readFor(fds[i], 5) == "ping\n") good++;
    std::cout << "alive " << good << std::endl;
  }
  _exit(0);
}
