// Finding POV-Ray: without it the export says what to install instead of
// failing silently or hanging; ECCE_POVRAY, the preference and PATH are
// honoured in that order.  Run with ECCE_REALUSERHOME set to an empty folder.
#include "util/PovrayProgram.H"
#include "util/Preferences.H"
#include "util/PreferenceLabels.H"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

using std::string;

static int failures = 0;

static void check(bool ok, const string& what, const string& detail = "")
{
  printf("%s  %s%s\n", ok ? "ok  " : "FAIL", what.c_str(),
         ok || detail.empty() ? "" : (": " + detail).c_str());
  if (!ok) failures++;
}

static bool has(const string& s, const string& part)
{
  return s.find(part) != string::npos;
}

static void setPref(const string& value)
{
  Preferences pref(PrefLabels::GLOBALPREFFILE);
  pref.setString(PrefLabels::POVRAY, value);
  pref.saveFile();
}

int main()
{
  const char* home = getenv("ECCE_REALUSERHOME");
  if (!home) { printf("FAIL  ECCE_REALUSERHOME is not set\n"); return 1; }
  const string dir = string(home) + "/povray-test";
  const string empty = dir + "/empty", bin = dir + "/bin";
  mkdir(home, 0755);
  mkdir(dir.c_str(), 0755);
  mkdir(empty.c_str(), 0755);
  mkdir(bin.c_str(), 0755);
  const string pov = dir + "/scene.pov", png = dir + "/scene.png";
  std::ofstream(pov.c_str()) << "sphere { <0,0,0>, 1 }\n";
  unsetenv("ECCE_POVRAY");
  setPref("");

  // Nothing on PATH.
  setenv("PATH", empty.c_str(), 1);
  check(PovrayProgram::command().empty(), "not found with an empty PATH");
  string err;
  auto t0 = std::chrono::steady_clock::now();
  bool ok = PovrayProgram::render(pov, png, 64, 48, err);
  double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  check(!ok, "render reports failure");
  check(secs < 5, "and at once", std::to_string(secs) + " s");
  check(has(err, "POV-Ray was not found"), "the message says POV-Ray is missing", err);
#if !defined(__APPLE__) && !defined(_WIN32)
  check(has(err, "sudo apt install povray"), "and what to install", err);
#endif
  check(has(err, "Preferences > External programs > POV-Ray") && has(err, "ECCE_POVRAY"),
        "and how to point ECCE at it", err);
  check(has(err, "Ray-traced Image (PNG)"), "and names the built-in picture", err);

  // A stand-in povray that writes the file named by +O and logs its words.
  const string fake = bin + "/povray", log = dir + "/words";
  {
    std::ofstream f(fake.c_str());
    f << "#!/bin/sh\n: > '" << log << "'\n"
      << "for a in \"$@\"; do echo \"$a\" >> '" << log << "'; case \"$a\" in +O*) "
      << "echo png > \"${a#+O}\";; esac; done\n";
  }
  chmod(fake.c_str(), 0755);
  setenv("PATH", (empty + ":" + bin).c_str(), 1);
  check(PovrayProgram::command() == std::vector<string>(1, fake), "found on PATH");
  remove(png.c_str());
  err.clear();
  ok = PovrayProgram::render(pov, png, 64, 48, err);
  std::ifstream words(log.c_str());
  string all((std::istreambuf_iterator<char>(words)), std::istreambuf_iterator<char>());
  check(ok && access(png.c_str(), F_OK) == 0, "renders with povray on PATH", err);
  check(has(all, "+W64\n") && has(all, "+H48\n") && has(all, "-D\n") &&
        has(all, "+I" + pov + "\n"), "with size, no preview window and the file", all);

  // A failing povray: its status and output come back.
  const string bad = bin + "/badpov";
  std::ofstream(bad.c_str()) << "#!/bin/sh\necho 'Parse Error: no objects'\nexit 2\n";
  chmod(bad.c_str(), 0755);
  setenv("ECCE_POVRAY", bad.c_str(), 1);
  err.clear();
  ok = PovrayProgram::render(pov, png, 64, 48, err);
  check(!ok && has(err, "status 2") && has(err, "Parse Error"), "a failing POV-Ray says why", err);

  // ECCE_POVRAY wins over PATH; a missing one is not found.
  setenv("ECCE_POVRAY", (dir + "/nowhere/povray").c_str(), 1);
  check(PovrayProgram::command().empty(), "ECCE_POVRAY naming no program: not found");
  unsetenv("ECCE_POVRAY");

  // The preference wins over PATH.
  setPref(bad);
  check(PovrayProgram::command() == std::vector<string>(1, bad), "the preference wins over PATH");
  setPref("");

  printf("%s\n", failures ? "FAILED" : "all ok");
  return failures ? 1 : 0;
}
