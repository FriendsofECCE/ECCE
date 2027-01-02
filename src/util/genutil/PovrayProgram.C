#include "util/PovrayProgram.H"
#include "util/Preferences.H"
#include "util/PreferenceLabels.H"
#include "util/Spawn.H"

#include <cstdlib>
#include <sstream>

#ifdef _WIN32
#include <io.h>
#define POV_PATHSEP ';'
#define POV_DIRSEP "\\"
#define POV_NAME "povray.exe"
#else
#include <unistd.h>
#define POV_PATHSEP ':'
#define POV_DIRSEP "/"
#define POV_NAME "povray"
#endif

using std::string;
using std::vector;

namespace {

bool isExecutable(const string& p)
{
  if (p.empty()) return false;
#ifdef _WIN32
  return _access(p.c_str(), 0) == 0;
#else
  return access(p.c_str(), X_OK) == 0;
#endif
}

// A setting may carry arguments; double quotes keep a folder with a blank
// ("C:\Program Files\...") in one word.
vector<string> words(const string& s)
{
  vector<string> out;
  string cur;
  bool quoted = false, any = false;
  for (size_t i = 0; i < s.size(); i++) {
    char c = s[i];
    if (c == '"') { quoted = !quoted; any = true; continue; }
    if (!quoted && (c == ' ' || c == '\t')) {
      if (any) out.push_back(cur);
      cur.clear(); any = false;
      continue;
    }
    cur += c; any = true;
  }
  if (any) out.push_back(cur);
  return out;
}

// A configured command, if its program can be run.
vector<string> configured(const string& value)
{
  vector<string> w = isExecutable(value) ? vector<string>(1, value) : words(value);
  if (w.empty()) return w;
  if (isExecutable(w[0]) || w[0].find_first_of("/\\") == string::npos) return w;
  return vector<string>();
}

string onPath(const string& name)
{
  const char* path = getenv("PATH");
  if (path) {
    std::istringstream ss((string(path)));
    string dir;
    while (std::getline(ss, dir, POV_PATHSEP)) {
      if (dir.empty()) continue;
      string c = dir + POV_DIRSEP + name;
      if (isExecutable(c)) return c;
    }
  }
#ifdef __APPLE__
  const char* extra[] = {"/opt/homebrew/bin", "/usr/local/bin", "/opt/local/bin"};
  for (size_t i = 0; i < sizeof(extra) / sizeof(extra[0]); i++) {
    string c = string(extra[i]) + "/" + name;
    if (isExecutable(c)) return c;
  }
#endif
  return "";
}

}


vector<string> PovrayProgram::command()
{
  const char* env = getenv("ECCE_POVRAY");
  if (env && *env) return configured(env);

  Preferences pref(PrefLabels::GLOBALPREFFILE);
  string fromPref;
  if (pref.getString(PrefLabels::POVRAY, fromPref) && !fromPref.empty())
    return configured(fromPref);

  string found = onPath(POV_NAME);
  return found.empty() ? vector<string>() : vector<string>(1, found);
}


string PovrayProgram::notFoundMessage()
{
  string msg = "POV-Ray was not found, so the .pov file was written but not "
               "rendered.\n\n";
#if defined(_WIN32)
  msg += "Install a command-line POV-Ray (povray.exe; see "
         "https://www.povray.org/download/) and give its full path under "
         "Edit > Preferences > External programs > POV-Ray, or set "
         "ECCE_POVRAY.";
#elif defined(__APPLE__)
  msg += "Install it with Homebrew (brew install povray) or MacPorts "
         "(sudo port install povray), or give its path under Edit > "
         "Preferences > External programs > POV-Ray, or set ECCE_POVRAY.";
#else
  msg += "On Debian or Ubuntu: sudo apt install povray\n"
         "Elsewhere install POV-Ray (https://www.povray.org) and give its "
         "path under Edit > Preferences > External programs > POV-Ray, or "
         "set ECCE_POVRAY.";
#endif
  msg += "\n\nFile > Ray-traced Image (PNG)... draws a ray-traced picture "
         "with ECCE alone and needs no other program.";
  return msg;
}


bool PovrayProgram::render(const string& pov, const string& png,
                           int width, int height, string& error)
{
  vector<string> argv = command();
  if (argv.empty()) {
    error = notFoundMessage();
    return false;
  }
  // -D: no preview window, which would wait for the user on some builds.
  const string words[] = {"+W" + std::to_string(width),
                          "+H" + std::to_string(height), "+A", "-D", "+FN",
                          "+O" + png, "+I" + pov};
  argv.insert(argv.end(), words, words + sizeof(words) / sizeof(words[0]));
  Spawn::Options opt;
  opt.noInput = true;
  opt.err = Spawn::WITH_OUTPUT;
  Spawn::Result r = Spawn::run(argv, opt);
  if (r.ok()) return true;
  if (!r.started) {
    error = "Could not run " + argv[0] + ": " + r.problem + "\n\n" +
            notFoundMessage();
    return false;
  }
  string tail = r.out.size() > 1500 ? r.out.substr(r.out.size() - 1500) : r.out;
  error = "POV-Ray (" + argv[0] + ") stopped with status " +
          std::to_string(r.status) + " rendering " + pov + ".\n\n" + tail;
  return false;
}
