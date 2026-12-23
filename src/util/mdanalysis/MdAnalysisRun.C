#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>

#include "util/Ecce.H"
#include "util/Filesystem.H"
#include "util/MdAnalysisRun.H"
#include "util/Spawn.H"

using std::string;

namespace {

int runArgs(const std::vector<string>& argv)
{
  Spawn::Options o;
  o.err = Spawn::WITH_OUTPUT;
  return Spawn::run(argv, o).status;
}

string slurp(const string& path)
{
  std::ifstream in(path.c_str(), std::ios::binary);
  std::ostringstream os;
  os << in.rdbuf();
  return os.str();
}

}

int MdAnalysisRun::mdpSteps(const string& mdpText, const string& want)
{
  std::istringstream in(mdpText);
  string line;
  int found = 0;
  while (std::getline(in, line)) {
    line = line.substr(0, line.find(';'));
    const size_t eq = line.find('=');
    if (eq == string::npos) continue;
    std::istringstream k(line.substr(0, eq)), v(line.substr(eq + 1));
    string key;
    k >> key;
    for (char& c : key) if (c == '_') c = '-';
    int n = 0;
    if (key == want && (v >> n)) found = n;
  }
  return found;
}

string MdAnalysisRun::program()
{
  const char* home = getenv("ECCE_HOME");
  return (home && *home ? string(home) + "/bin/" : string()) + "mdanalysis"
#ifdef _WIN32
    ".exe"
#endif
    ;
}

bool MdAnalysisRun::Offer::offers(const string& analysis) const
{
  return std::find(analyses.begin(), analyses.end(), analysis) != analyses.end();
}

bool MdAnalysisRun::offer(const string& code, Offer& found)
{
  auto upper = [](string s) {
    for (char& c : s) c = toupper((unsigned char)c);
    return s;
  };
  if (code.empty()) return false;
  for (const string& dir : Ecce::codePartDirs(Ecce::CodeParsers)) {
    std::error_code ec;
    for (ecce::fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
      if (it->path().extension() != ".mdsystem") continue;
      Offer o;
      std::ifstream in(it->path().string().c_str());
      for (string line; std::getline(in, line); ) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::istringstream ls(line);
        string key, value;
        if (!(ls >> key) || key[0] == '#') continue;
        std::getline(ls >> std::ws, value);
        if (key == "code") o.code = value;
        else if (key == "trajectory") o.trajectory = value;
        else if (key == "input") o.input = value;
        else if (key == "output") o.output = value;
        else if (key == "reader") o.reader = value;
        else if (key == "novelocities") o.noVelocities = value;
        else if (key == "describe") o.describe = dir + "/" + value;
        else if (key == "analyses") {
          std::istringstream words(value);
          for (string w; words >> w; ) o.analyses.push_back(w);
        }
      }
      if (upper(o.code) != upper(code) || o.trajectory.empty()) continue;
      found = o;
      return true;
    }
  }
  return false;
}

string MdAnalysisRun::run(const string& mda, const Offer& offer, const string& input,
                          const string& traj, const string& work)
{
  const string file = work + "/ecce_md_both.txt", system = work + "/ecce_md_system.txt";
  string option = offer.reader, about = input, text;
  if (!offer.describe.empty()) {
#ifdef _WIN32
    std::vector<string> argv = Spawn::script(offer.describe);
#else
    //  The scripts of parsers/ are not all executable.
    std::vector<string> argv = {"python3", offer.describe};
#endif
    argv.push_back(input);
    const Spawn::Result said = Spawn::run(argv);
    if (said.status != 0) return "";
    std::ofstream(system.c_str()) << said.out;
    option = "--system";
    about = system;
  }
  if (runArgs({ mda, option, about, "--traj", traj, "--out", file }) == 0)
    text = slurp(file);
  std::remove(file.c_str());
  std::remove(system.c_str());
  return text;
}

string MdAnalysisRun::run(const string& mda, const string& top, const string& mdp,
                          const string& xtc, const string& trr, const string& work)
{
  const string msdFile = work + "/ecce_md_msd.txt", speedFile = work + "/ecce_md_speed.txt";
  string msd, speed;
  if (runArgs({ mda, "--top", top, "--mdp", mdp, "--traj", xtc, "--out", msdFile }) == 0)
    msd = slurp(msdFile);
  if (!trr.empty() && mdpSteps(slurp(mdp), "nstvout") > 0) {
    if (runArgs({ mda, "--top", top, "--mdp", mdp, "--vel", trr, "--out", speedFile }) == 0)
      speed = slurp(speedFile);
  } else if (!msd.empty()) {
    //  The Speed panel says why it has no curve.
    speed = "ECCE-MDSPEED none\n";
  }
  std::remove(msdFile.c_str());
  std::remove(speedFile.c_str());
  return msd + speed;
}
