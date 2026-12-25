// The Details dialog's command from a code's description: a list of words,
// whatever the ECCE folder and the calculation are called, that starts the
// script with those words; and a program that is not there is reported.
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "dsm/CodeFactory.H"
#include "dsm/JCode.H"
#include "util/Filesystem.H"
#include "util/Spawn.H"

using std::string;
using std::vector;
namespace fs = ecce::fs;

static int failures = 0;

static void check(bool ok, const string& what)
{
  std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
  if (!ok) failures++;
}

static void put(const fs::path& file, const string& text)
{
  fs::create_directories(file.parent_path());
  std::ofstream(file.string().c_str()) << text;
}

static int inOddHome(const fs::path& work)
{
  vector<string> theory, runtype;
  const JCode* code = CodeFactory::lookup("DialogTest");
  check(code && code->getTheoryRunTypeEditorNames(theory, runtype), "the code names a dialog");
  check(runtype.empty(), "no run type dialog: an empty list");
  check(theory.size() == 2, "program and script are two words");
  if (theory.size() != 2) return 1;
  check(fs::exists(theory[1]), "the script is found: " + theory[1]);

  const string name = "it's \"my\" m\xc3\xb6lecule; $HOME";
  const fs::path out = work / "words out";
#ifdef _WIN32
  theory[0] = "python";   // no package here to take pythonw from
#endif
  vector<string> cmd = theory;
  for (const string& word : {out.string(), name, string(""), string("RHF (direct)"), string("0")})
    cmd.push_back(word);
  string problem;
  check(Spawn::start(cmd, Spawn::Options(), &problem), "the dialog starts " + problem);
  for (int i = 0; i < 300 && !fs::exists(out); i++)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  std::ifstream in(out.string().c_str(), std::ios::binary);
  const string got((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  check(got == name + "\n\nRHF (direct)\n0", "every word arrives as it was: " + got);

  cmd[0] = "no-such-python3";
  const bool started = Spawn::start(cmd, Spawn::Options(), &problem);
  check(!started && !problem.empty(),
        "a missing program is reported: " + problem);
  return failures ? 1 : 0;
}

int main(int argc, char** argv)
{
  if (argc < 2) {
    std::cerr << "usage: ECCE_HOME=SOURCE_DIR dialog_command SOURCE_DIR\n";
    return 2;
  }
  if (argc > 2) return inOddHome(argv[1]);
  const fs::path work = fs::current_path() / "dialog_command_work";
  fs::remove_all(work);
  // No $ here, SFile expands it.  Windows allows no " in a file name.
#ifdef _WIN32
  const fs::path home = work / "it's Bj\xc3\xb6rn; x";
#else
  const fs::path home = work / "it's \"Bj\xc3\xb6rn\"; x";
#endif
  fs::create_directories(home / "data" / "client");
  fs::copy(fs::path(argv[1]) / "data" / "client" / "config",
           home / "data" / "client" / "config", fs::copy_options::recursive);
  put(home / "data" / "client" / "cap" / "DialogTest.edml",
      "<?xml version=\"1.0\"?>\n<CodeCapability name=\"DialogTest\">\n"
      "<Editor theorydialog=\"args.py\"/>\n</CodeCapability>\n");
  // Renamed when complete, so the test never reads half a file.
  put(home / "scripts" / "codereg" / "args.py",
      "import os, sys\n"
      "out = sys.argv[1]\n"
      "with open(out + '.part', 'wb') as f:\n"
      "    f.write('\\n'.join(sys.argv[2:]).encode('utf-8', 'surrogateescape'))\n"
      "os.replace(out + '.part', out)\n");
  // ECCE_HOME is read before main(), so a second process has the odd one.
  Spawn::Options o;
  o.out = Spawn::INHERIT;
  o.env.push_back(std::make_pair(string("ECCE_HOME"), home.string()));
  o.env.push_back(std::make_pair(string("ECCE_PACK_DIRS"), string()));
  const Spawn::Result r = Spawn::run({argv[0], work.string(), "in-odd-home"}, o);
  if (r.ok()) fs::remove_all(work);
  else std::cout << "FAIL status " << r.status << " " << r.problem << std::endl;
  return r.ok() ? 0 : 1;
}
