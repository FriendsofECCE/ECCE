// The shell script that checks where an uploaded file goes, run by sh and
// bash on real folders: a line break at the end of a folder's name must not
// make another folder of it.
//   put_target_test <empty folder>
#include "../../src/comm/commxt/JobCatchUp.C"

#include <cstdio>
#include "util/Filesystem.H"

static string answer(const string& shell, const string& dir, const string& rel, bool force)
{
  const string cmd = shell + " -c " + shq(targetScript(dir, rel, force, false, "missing"));
  string out;
  if (FILE *p = popen(cmd.c_str(), "r")) {
    char buf[512];
    while (fgets(buf, sizeof buf, p)) out += buf;
    pclose(p);
  }
  return out;
}

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  int bad = 0;
  ecce::fs::remove_all(argv[1]);
  ecce::fs::create_directories(argv[1]);
  const string top = ecce::fs::canonical(argv[1]).string(), run = top + "/run", breaks = "a line break in a name";
  for (const string d : { "/run/data", "/run/data\n", "/run/carriage\r", "/run\n" })
    ecce::fs::create_directories(top + d);
  ecce::fs::create_directory_symlink("data\n", run + "/alias");
  ecce::fs::create_directory_symlink("data", run + "/plain");
  ecce::fs::create_directory_symlink("..", run + "/up");
  std::ofstream(run + "/data/x") << "keep";
  struct { string dir, rel, want; } cases[] = {
    { run, "alias/x", breaks }, { run, "carriage\r/y", breaks }, { run + "\n", "y", breaks },
    { run, "plain/x", "OK " + run + "/data/x" }, { run, "data/y", "OK " + run + "/data/y" },
    { run, "z", "OK " + run + "/z" }, { run, "up/z", "leaves the run directory" } };
  for (const string shell : { "sh", "bash" })
    for (const auto& c : cases) {
      const string got = answer(shell, c.dir, c.rel, true);
      const bool ok = got.find(c.want) != string::npos;
      printf("%s %s, %s: %s", ok ? "ok  " : "FAIL", shell.c_str(), shq(c.rel).c_str(), got.c_str());
      bad += !ok;
    }
  //  execout()'s line ends: a CR left at the end named another file.
  const bool clean = unixLines("OK /run/z\r\n\r\n6\r\n") == "OK /run/z\n\n6\n" && unixLines("a\rb") == "a\rb";
  printf("%s the answer's line ends\n", clean ? "ok  " : "FAIL");
  bad += !clean;
  return bad ? 1 : 0;
}
