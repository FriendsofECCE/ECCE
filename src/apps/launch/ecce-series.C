/*
 * ecce-series [--charge N] [--mult M] [basis=EL:SET,...] [set=KEY:VALUE]... <template> <folder> <structure>...  (#621)
 *
 * One new calculation per structure in <folder>, each the template's setup
 * (code, theory, run type, details, basis set, launch settings) with its own
 * structure, charge and multiplicity and a generated deck, ready to launch.
 * A structure is an .xyz file (charge/mult from "charge=1 mult=3" in its
 * comment line, else --charge/--mult) or a stored calculation (its final
 * geometry, charge and multiplicity). Paths are in the local data folder, or
 * URLs. basis=Hg:def2-tzvpp,*:6-31G* sets a set per element or atom, as the
 * Calculation Editor does. set=ES.Runtype.GeomOpt.InitialHessian:Calculate
 * (repeatable) changes one stored setting of the template (its SetupParams
 * key) in every new calculation; a key the template does not store makes
 * nothing and lists the template's keys. Works on the data directly: an open Organizer shows the new
 * calculations after the folder is refreshed.
 *
 * Prints "name: made <url>" or "name: not made: reason". Exit 0: all made;
 * 1: some were not; 2: no local data folder; 64: usage.
 */
#include <climits>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "dsm/Series.H"
#include "util/Ecce.H"
#include "util/EcceURL.H"
#include "util/LocalData.H"

using std::string;
using std::vector;

namespace {

bool toUrl(const string& arg, string& url, string& why)
{
  if (LocalData::toUrl(arg, url, why)) return true;
  if (why == "no such folder") why = "no such calculation or folder";
  else if (LocalData::dir().empty()) why = "this session uses a data server: give a URL";
  return false;
}

}  // namespace

int main(int argc, char **argv)
{
  if (!getenv("ECCE_REALUSERHOME")) {
    const char *h = getenv("HOME");
    if (h) setenv("ECCE_REALUSERHOME", h, 0);
  }
  int charge = 0, mult = 0;
  string basis;
  Series::Settings settings;
  vector<string> args;
  for (int i = 1; i < argc; i++) {
    string a = argv[i];
    if (a == "--charge" && i + 1 < argc) charge = atoi(argv[++i]);
    else if (a == "--mult" && i + 1 < argc) mult = atoi(argv[++i]);
    else if (a.compare(0, 6, "basis=") == 0) basis = a.substr(6);
    else if (a.compare(0, 4, "set=") == 0) {
      const string::size_type colon = a.find(':', 4);
      if (colon == string::npos || colon == 4) {
        std::cerr << "set= needs KEY:VALUE, e.g. set=ES.Runtype.GeomOpt.InitialHessian:Calculate" << std::endl;
        return 64;
      }
      settings.push_back(std::make_pair(a.substr(4, colon - 4), a.substr(colon + 1)));
    }
    else args.push_back(a);
  }
  if (args.size() == 2 && args[0] == "--fukui") {
    //  The two ions of a finished calculation, for its Fukui functions (#802).
    Ecce::initialize();
    string url, why;
    if (!toUrl(args[1], url, why)) { std::cout << args[1] << ": " << why << std::endl; return 2; }
    bool ok = true;
    for (const Series::Outcome& o : Series::makeFukui(EcceURL(url))) {
      std::cout << o.name << (o.ok ? ": made " + o.url + " (" + o.note + ")"
                                   : ": not made: " + o.note) << std::endl;
      ok = ok && o.ok;
    }
    return ok ? 0 : 1;
  }
  if (args.size() < 3) {
    std::cerr << "usage: ecce-series [--charge N] [--mult M] [basis=EL:SET,...] [set=KEY:VALUE]... <template calculation> "
                 "<folder> <structure.xyz or calculation>...\n"
                 "       ecce-series --fukui <finished calculation>" << std::endl;
    return 64;
  }
  Ecce::initialize();
  string tUrl, fUrl, why;
  if (!toUrl(args[0], tUrl, why)) { std::cout << args[0] << ": " << why << std::endl; return 2; }
  if (!toUrl(args[1], fUrl, why)) { std::cout << args[1] << ": " << why << std::endl; return 2; }
  vector<string> sources;
  bool allOk = true;
  for (size_t i = 2; i < args.size(); i++) {
    const string& a = args[i];
    if (a.size() > 4 && a.compare(a.size() - 4, 4, ".xyz") == 0) {
      char buf[PATH_MAX];
      sources.push_back(realpath(a.c_str(), buf) ? string(buf) : a);
    } else {
      string u;
      if (toUrl(a, u, why)) sources.push_back(u);
      else { std::cout << a << ": not made: " << why << std::endl; allOk = false; }
    }
  }
  vector<Series::Outcome> r = Series::make(EcceURL(tUrl), EcceURL(fUrl), sources, charge, mult, "", basis, settings);
  for (size_t i = 0; i < r.size(); i++) {
    if (r[i].ok) std::cout << r[i].name << ": made " << r[i].url
                           << (r[i].note.empty() ? "" : " (" + r[i].note + ")") << std::endl;
    else { std::cout << r[i].name << ": not made: " << r[i].note << std::endl; allOk = false; }
  }
  return allOk ? 0 : 1;
}
