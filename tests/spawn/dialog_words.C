// The sign-in and job-id dialogs get a server's prompt as one word each,
// whatever it holds, also with ECCE in a folder whose name a shell would
// expand (#415).  dialog_words SCRATCH: makes ECCE_HOME below SCRATCH with a
// msgdialog that prints its arguments, one per line in [ ].
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include <sys/stat.h>

#include "comm/RCommand.H"
#include "util/Filesystem.H"

using std::string;
using std::vector;
namespace fs = ecce::fs;

static int failures = 0;

static bool check(bool ok, const string& what)
{
  std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
  if (!ok) failures++;
  return ok;
}

int main(int argc, char** argv)
{
  if (argc < 2) {
    std::cerr << "usage: dialog_words SCRATCH" << std::endl;
    return 2;
  }
  const fs::path home = fs::path(argv[1]) / "ECCE $HOME \"q\" it's `x`";
  fs::remove_all(argv[1]);
  fs::create_directories(home / "bin");
  const string dialog = (home / "bin" / "msgdialog").string();
  {
    std::ofstream f(dialog.c_str());
    f << "#!/bin/sh\nfor a in \"$@\"; do printf '[%s]\\n' \"$a\"; done\nexit 3\n";
  }
  chmod(dialog.c_str(), 0755);
  setenv("ECCE_HOME", home.string().c_str(), 1);

  const string prompt = "Password for it's \"me\" $HOME `id`; a  b\\c *";
  string out;
  int st = RCommand::runDialog("msgdialog", {"pass", "Remote SSH authentication",
                                             prompt, "~", "~/x"}, out);
  check(st == 3, "the exit status comes back (" + std::to_string(st) + ")");
  check(out == "[pass]\n[Remote SSH authentication]\n[" + prompt + "]\n[~]\n[~/x]\n",
        "each word arrives as it is: " + out);

  st = RCommand::runDialog("nosuchdialog", {"prompt"}, out);
  check(st == 127 && out.empty(),
        "a missing program is 127 with no answer (" + std::to_string(st) + ")");

  fs::remove_all(argv[1]);
  std::cout << (failures ? "FAILED" : "PASSED") << std::endl;
  return failures ? 1 : 0;
}
