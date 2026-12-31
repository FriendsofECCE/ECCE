// The words Launch starts eccejobmaster with: a leading ~ or ~/ in a folder
// becomes $HOME as the local sh made it, for -importDir and for -remoteDir
// alike; everything else, the job id included, goes as it is (#415).
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "comm/Launch.H"
#include "comm/RCommand.H"

using std::string;
using std::vector;

static int failures = 0;

static bool check(bool ok, const string& what)
{
  std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
  if (!ok) failures++;
  return ok;
}

static string join(const vector<string>& w)
{
  string s;
  for (size_t i = 0; i < w.size(); i++) s += "[" + w[i] + "]";
  return s;
}

int main()
{
  const string home = "/h o/me $x";
  setenv("HOME", home.c_str(), 1);

  check(RCommand::localTilde("~") == home, "~ alone is $HOME");
  check(RCommand::localTilde("~/a b/$c") == home + "/a b/$c",
        "~/... is $HOME/...: " + RCommand::localTilde("~/a b/$c"));
  check(RCommand::localTilde("~user/x") == "~user/x",
        "~user/x stays (quotePath quoted it whole)");
  check(RCommand::localTilde("~x") == "~x", "~x stays");
  check(RCommand::localTilde("/a/~/b") == "/a/~/b", "a ~ further in stays");
  check(RCommand::localTilde("") == "", "an empty word stays");

  // An import: the local folder the files are read from.
  vector<string> w = Launch::jobMasterWords("/p", true, "~/imp $x", "http://h/c",
                                            "0", "", "~/cache/eccejobstore.conf");
  check(w.size() == 12 && w[0] == "nohup", "nohup, the program and 10 words: " + join(w));
  check(w.size() > 5 && w[4] == "-importDir" && w[5] == home + "/imp $x",
        "-importDir ~/... is expanded locally: " + join(w));
  check(w.size() == 12 && w[10] == "-configFile" &&
        w[11] == home + "/cache/eccejobstore.conf", "so is -configFile: " + join(w));

  // A remote run folder: the old sh line expanded it locally as well.
  w = Launch::jobMasterWords("/p", false, "~/run 1", "http://h/c", "1",
                             "~/1 \"q\" $(x) `y`", "/c/eccejobstore.conf");
  check(w.size() > 5 && w[4] == "-remoteDir" && w[5] == home + "/run 1",
        "-remoteDir ~/... gets what the local sh gave it: " + join(w));
  check(w.size() == 14 && w[10] == "-jobId" && w[11] == "~/1 \"q\" $(x) `y`",
        "the job id goes as it is: " + join(w));
  w = Launch::jobMasterWords("/p", false, "/abs/run", "http://h/c", "1", "",
                             "/c/eccejobstore.conf");
  check(w.size() > 5 && w[5] == "/abs/run", "an absolute folder stays: " + join(w));
  w = Launch::jobMasterWords("/p", false, "~", "http://h/c", "1", "",
                             "/c/eccejobstore.conf");
  check(w.size() > 5 && w[5] == home, "-remoteDir ~ is $HOME: " + join(w));

  // dash leaves ~ as it is when HOME is empty or unset.
  setenv("HOME", "", 1);
  check(RCommand::localTilde("~/x") == "~/x", "HOME empty: ~/x stays");
  unsetenv("HOME");
  w = Launch::jobMasterWords("/p", true, "~/imp", "u", "0", "", "/c");
  check(w.size() > 5 && w[5] == "~/imp", "HOME unset: ~/imp stays: " + join(w));

  std::cout << (failures ? "FAILED" : "PASSED") << std::endl;
  return failures ? 1 : 0;
}
