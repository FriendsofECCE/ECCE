#include <algorithm>
#include <fstream>
#include <map>
#include <cstdlib>
// OutputCopyCheck: what the job store makes of the outputs it copied back
// (#732): the host size on the monitor's count token, a short or missing
// copy, the normal-end line, and the reason the state then gives.

#include <cstdio>
#include <iostream>
#include <string>
#include <unistd.h>

#include "comm/OutputCopyCheck.H"

using namespace std;
using namespace OutputCopyCheck;

static int failures = 0;
static void check(const string& name, bool ok)
{
  cout << (ok ? "ok   " : "FAIL ") << name << endl;
  if (!ok) failures++;
}

static string writeFile(const string& text)
{
  char tmpl[] = "/tmp/ecce-occ.XXXXXX";
  int fd = mkstemp(tmpl);
  if (fd >= 0) {
    if (!text.empty() && write(fd, text.data(), text.size()) < 0) {}
    close(fd);
  }
  return tmpl;
}

int main()
{
  long long host;
  check("old count token: count 1", parseCountToken("1", host) == 1);
  check("old count token: no size", host == -1);
  check("new count token: count 1", parseCountToken("1:59941305", host) == 1);
  check("new count token: size", host == 59941305LL);
  check("count token with a zero size", parseCountToken("1:0", host) == 1 && host == 0);
  check("empty count token", parseCountToken("", host) == 0 && host == -1);

  check("missing copy is short, host unknown", copyIsShort(-1, -1));
  check("empty copy of a 60 MB file is short", copyIsShort(0, 59941305));
  check("partial copy is short", copyIsShort(1000, 2000));
  check("whole copy is not short", !copyIsShort(2000, 2000));
  check("empty copy, host unknown: not short", !copyIsShort(0, -1));
  check("empty file on the host too: not short", !copyIsShort(0, 0));
  check("a finished job's larger copy is damaged", copyIsNotWhole(2001, 2000, true));
  check("a larger copy while the job runs is fine", !copyIsNotWhole(2001, 2000, false));
  check("a whole copy of a finished job", !copyIsNotWhole(2000, 2000, true));
  check("a short copy either way", copyIsNotWhole(1999, 2000, true) &&
                                   copyIsNotWhole(1999, 2000, false));
  check("a larger copy, host unknown", !copyIsNotWhole(2001, -1, true));
  check("larger: says so", notWholeText(2001, 2000) ==
        "arrived damaged: 2001 bytes, the compute host has 2000");
  check("short: says so", notWholeText(10, 2000) == "arrived short: 10 of 2000 bytes");
  check("missing: says so", notWholeText(-1, 2000) == "did not arrive");
  check("grown during the second copy: whole", sizeAfterRecopy(150, 100, 200) == 150);
  check("still larger after the second copy", sizeAfterRecopy(150, 100, 100) == 100);

  check("ORCA marker", normalTerminationMarker("ORCA") == "ORCA TERMINATED NORMALLY");
  check("CP2K marker", normalTerminationMarker("CP2K") == "PROGRAM ENDED AT");
  check("NWChem has none", normalTerminationMarker("NWChem").empty());

  string good = writeFile(string(5 * 1024 * 1024, 'x') +
                          "\n                             ****ORCA TERMINATED NORMALLY****\n");
  string cut = writeFile("ORCA output cut off at the optimisation cycle limit\n");
  string empty = writeFile("");
  check("marker found at the end of a 5 MB output",
        hasMarker(good, "ORCA TERMINATED NORMALLY"));
  check("no marker in a cut-off output", !hasMarker(cut, "ORCA TERMINATED NORMALLY"));
  check("no marker in an empty output", !hasMarker(empty, "ORCA TERMINATED NORMALLY"));
  check("no marker in a missing output",
        !hasMarker("/nonexistent/orca.orcaout", "ORCA TERMINATED NORMALLY"));
  check("a code without a marker always passes", hasMarker(empty, ""));
  check("localSize of an empty file", localSize(empty) == 0);
  check("localSize of a missing file", localSize("/nonexistent/x") == -1);
  unlink(good.c_str());
  unlink(cut.c_str());
  unlink(empty.c_str());

  string r = incompleteOutputReason("orca.orcaout", "ORCA TERMINATED NORMALLY",
                                    0, 59941305);
  check("empty copy reason: " + r,
        r.find("orca.orcaout arrived empty") != string::npos &&
        r.find("57 MB in the run directory") != string::npos &&
        r.find("ecce-fetch") != string::npos);
  r = incompleteOutputReason("cp2k.cp2kout", "", 1000 * 1024, 2000 * 1024);
  check("short copy reason: " + r, r.find("has 1000 KB of 2000 KB") != string::npos);
  r = incompleteOutputReason("orca.orcaout", "ORCA TERMINATED NORMALLY", 500, -1);
  check("no-marker reason: " + r,
        r.find("has no 'ORCA TERMINATED NORMALLY'") != string::npos);
  r = incompleteOutputReason("orca.orcaout", "", -1, -1);
  check("missing copy reason: " + r, r.find("did not arrive") != string::npos);

  check("a failed reconnect login is a contact reason",
        isContactReason("Could not reconnect to the job (The login to "
                        "kebnekaise.hpc2n.umu.se was cancelled or not "
                        "answered.); ECCE tries again"));
  check("the code's reason is not",
        !isContactReason("the code stopped without converging (exit code 241)"));

  check("a restart file that ECCE doesn't store is not missed",
        !storedByPattern("md2.rst", false, false) && storedByPattern("md2.rst", true, false) &&
        !storedByPattern("a.movecs", false, false) && storedByPattern("a.movecs", false, true) &&
        storedByPattern("a.cube", false, false) && storedByPattern("results.h5", false, false));
  {
    const std::map<string, string> m = {{"out", "nwout"}, {"log", "nwout"}, {"top", "nwtop"}};
    check("the stored name follows the suffix mapping",
          storedName("a.b.log", m) == "a.b.nwout" && storedName("a.gro", m) == "a.gro" &&
          storedName("noend", m) == "noend");
    const std::vector<string> n = hostNames("a.nwout", m);
    auto has = [&](const char* s) { return std::find(n.begin(), n.end(), s) != n.end(); };
    check("all names it can have on the host", n[0] == "a.nwout" && n.size() == 6 &&
          has("a.out") && has("a.log") && has("a???.out"));
  }

  //  The sizes read from the run folder after the job.
  {
    char tmpl[] = "/tmp/ecce sizes XXXXXX";
    const string dir = mkdtemp(tmpl) ? tmpl : "";
    std::ofstream(dir + "/a.cube") << "12345";
    std::ofstream(dir + "/my file.cube") << "123";
    std::ofstream(dir + "/other.log") << "1";
    const string script = sizesScript("'" + dir + "'", "*'.cube' 'none.out'");
    std::ofstream(dir + "/s.sh") << script << "\n";
    string out;
    char buf[512];
    FILE* p = popen(("sh '" + dir + "/s.sh'").c_str(), "r");
    while (p && fgets(buf, sizeof buf, p)) out += buf;
    if (p) pclose(p);
    std::map<string, long long> sizes;
    check("sizes are read", readSizes(out, sizes));
    check("two files, one with a space", sizes.size() == 2 &&
          sizes["a.cube"] == 5 && sizes["my file.cube"] == 3);
    sizes.clear();
    check("a list that was cut off is not used",
          !readSizes("5 a.cube\r\n3 my f", sizes) && sizes.empty());
    auto sh = [&](const string& text) {
      std::ofstream(dir + "/s.sh") << text << "\n";
      string got;
      FILE* q = popen(("sh '" + dir + "/s.sh'").c_str(), "r");
      while (q && fgets(buf, sizeof buf, q)) got += buf;
      if (q) pclose(q);
      return got;
    };
    const string q = "'" + dir + "'";
    sh("sleep 0.1; " + listEarlierScript(q) + "; sleep 0.1");
    std::ofstream(dir + "/a.cube") << "54321";
    std::ofstream(dir + "/new.cube") << "1";
    check("only the file the job left alone is of an earlier run",
          readSizes(sh(earlierScript(q, "*'.cube'")), sizes) &&
          sizes.size() == 1 && sizes.count("my file.cube") == 1);
    std::ofstream(dir + "/my file.cube") << "321";
    check("a file written again with the same size is this job's",
          readSizes(sh(earlierScript(q, "*'.cube'")), sizes) && sizes.empty());
    sh(listEarlierScript(q) + "; rm new.cube a.cube; sleep 0.1; echo 1 > new.cube; echo 1 > a.cube");
    sh("cd " + q + "; touch -t 200001010000 new.cube a.cube");
    check("a file with an old time that was not there is this job's",
          readSizes(sh(earlierScript(q, "*'.cube'")), sizes) &&
          sizes.size() == 1);
    std::remove((dir + "/.ecce.before").c_str());
    sh("mkdir " + q + "/dir.cube; chmod 000 " + q + "/a.cube");
    check("a folder is no output, a file that may not be read is",
          readSizes(sh(sizesScript(q, "*'.cube'")), sizes) && sizes.size() == 3 &&
          sizes.count("a.cube") == 1);
    sh("rmdir " + q + "/dir.cube");
    // Neither stat nor its options: the slow way gives the same.
    std::map<string, long long> slow;
    check("without stat the sizes are the same",
          readSizes(sh("mkdir " + q + "/b; for c in ls sed; do ln -s \"$(command -v $c)\" " +
                       q + "/b/; done; PATH=" + q + "/b\n" +
                       sizesScript(q, "*'.cube'")), slow) && slow == sizes);
    sh("rm -r " + q + "/b");
    check("without the list every file is this job's",
          readSizes(sh(earlierScript(q, "*'.cube'")), sizes) && sizes.empty());
    std::remove((dir + "/new.cube").c_str());
    for (const char* n : {"/a.cube", "/my file.cube", "/other.log", "/s.sh"})
      unlink((dir + n).c_str());
    rmdir(dir.c_str());
  }

  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
