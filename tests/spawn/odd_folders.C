// Find, Clean, Generate and the MO diagram's group operations with ECCE and
// its temporary files in folders whose names a shell would split or expand
// (#415).  odd_folders HELPER...  copies the helper programs into such a
// folder, then runs itself from there: their paths are set at start-up.
// ECCE_HOME: the source folder, for data/.
#include <cstdlib>
#include "util/Filesystem.H"
#include <iostream>
#include <string>
#include <vector>

#include "tdat/Fragment.H"
#include "tdat/MoFragments.H"
#include "tdat/MoSpec.H"
#include "tdat/SymmetryOps.H"
#include "util/Spawn.H"

using std::string;
namespace fs = ecce::fs;

static int failures = 0;

static void check(bool ok, const string& what)
{
  if (!ok) failures++;
  std::cout << (ok ? "ok   " : "FAIL ") << what << std::endl;
}

static void water(Fragment& f)
{
  const double o[3] = {0, 0, 0.1173}, h1[3] = {0, 0.7572, -0.4692},
               h2[3] = {0, -0.7572, -0.4692};
  f.addAtom("O", o);
  f.addAtom("H", h1);
  f.addAtom("H", h2);
}

static int child()
{
  try {
    Fragment f;
    water(f);
    const string group = SymmetryOps::find(f, 0.01);
    check(group == "C2v", "Find: water is " + group);
    SymmetryOps::clean(f, 0.01, "C2V");
    check(f.numAtoms() == 3, "Clean keeps three atoms");
    f.pointGroup("C2V");
    SymmetryOps::findIrreducible(f, 0.01, "C2V");
    check(f.numAtoms() == 2, "the unique atoms are two");
    f.pointGroup("C2V");
    SymmetryOps::generateFragment(f, 0.01);
    check(f.numAtoms() == 3, "Generate gives three again");
    vector<SymOp> ops;
    check(MoFragments::symmetryOperations("C2V", ops) && ops.size() == 4,
          "C2V has four operations");
  } catch (std::exception& e) {
    check(false, e.what());
  }
  // A program that is not there says so, not "too many atoms".
  check(SymmetryOps::runHelper("/nonexistent/autosym", "/dev/null", "/dev/null") == 127,
        "a missing helper is status 127");
  return failures != 0;
}

int main(int argc, char **argv)
{
  if (argc == 2 && string(argv[1]) == "--child") return child();
  const fs::path base = fs::current_path() / "odd-folders";
  // An apostrophe without a space, and everything at once.
  const char *names[] = {"O'Neil", "\xc3\x85sa O'Neil", "a $HOME `x` & \"b\""};
  for (const char *name : names) {
    std::cout << "--- " << name << std::endl;
    fs::remove_all(base);
    const fs::path home = base / name;
    fs::create_directories(home / "bin");
    fs::create_directories(home / "tmp");
    // A copy: preference files are opened for writing.
    const fs::path config = home / "data" / "client" / "config";
    fs::create_directories(config);
    fs::copy(fs::path(getenv("ECCE_HOME")) / "data" / "client" / "config", config,
             fs::copy_options::recursive);
    for (int i = 1; i < argc; i++)
      fs::copy_file(argv[i], home / "bin" / fs::path(argv[i]).filename());
    Spawn::Options o;
    o.out = Spawn::INHERIT;
    o.env = {{"ECCE_HOME", home.string()}, {"ECCE_TMPDIR", (home / "tmp").string()},
             {"ECCE_REALUSER", name}, {"ECCE_REALUSERHOME", home.string()}};
    // A "$" in a folder is expanded by SFile, before any program is started.
    if (string(name).find('$') != string::npos) o.env[1].second = base.string();
    const Spawn::Result r =
        Spawn::run({fs::absolute(argv[0]).string(), "--child"}, o);
    check(r.ok(), string(name) + ": status " + std::to_string(r.status) + r.problem);
    check(fs::file_size(config / "Shapes") > 0, "the shapes file is not emptied");
  }
  fs::remove_all(base);
  return failures != 0;
}
