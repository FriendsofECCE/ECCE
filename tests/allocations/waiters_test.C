// Two windows ask for the same allocation while one query runs: both must be
// told when the answer is there.
//   waiters_test <empty folder for the user's files>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <thread>

#include "comm/AllocationQuery.H"
#include "util/Filesystem.H"

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  const std::string home = argv[1], ecce = home + "/.ECCE";
  ecce::fs::create_directories(ecce);
  setenv("ECCE_REALUSERHOME", home.c_str(), 1);
  setenv("HOME", home.c_str(), 1);
  setenv("ECCE_TEST_BACKGROUND_MS", "800", 1);
  std::ofstream(ecce + "/MyMachines") << "alloc\talloc.invalid\tLinux\tx86_64\ttest\t4:1\tssh\t:NWChem\tMN:RD:SD:UN:AA\n";
  std::ofstream(ecce + "/MachPrefs") << "alloc:\tbashuser|ssh||/home/bashuser/ecce||acct-1|1|1|60|0|0|1\n";
  std::ofstream(ecce + "/CONFIG.alloc") << "allocationCommand: true\n";

  std::atomic<int> closed(0), open(0);
  AllocationQuery::Target t;
  t.machine = "alloc";
  t.account = "acct-1";
  const auto first = AllocationQuery::check(t, false, [&closed]() { ++closed; });
  const auto second = AllocationQuery::check(t, false, [&open]() { ++open; });
  const bool busy = first.state == AllocationQuery::Result::Checking &&
                    second.state == AllocationQuery::Result::Checking;
  for (int i = 0; i < 100 && !(closed && open); i++)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  const auto after = AllocationQuery::check(t, false, []() {});
  printf("%s both windows show the check\n", busy ? "ok  " : "FAIL");
  printf("%s told: first window %d, second window %d\n", closed == 1 && open == 1 ? "ok  " : "FAIL",
         closed.load(), open.load());
  printf("%s the answer is there: %s\n", after.state == AllocationQuery::Result::NotLoggedIn ? "ok  " : "FAIL",
         after.why.c_str());
  return busy && closed == 1 && open == 1 && after.state == AllocationQuery::Result::NotLoggedIn ? 0 : 1;
}
