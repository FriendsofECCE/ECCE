// A shipped example replaces only a copy that is still as ECCE made it, and
// only when the new one is complete (#569).
//   exampleCopyTest EXAMPLES SCRATCH        (ECCE_HOME: the source tree)
#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>
#ifndef _WIN32
#include <sys/resource.h>
#endif

#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/StoredCalcCopy.H"
#include "util/EcceURL.H"
#include "util/Filesystem.H"
#include "../dsm/zipWriter.H"

namespace fs = ecce::fs;
using std::string;

static int failures = 0;
static void check(bool ok, const string& what, const string& why = "")
{
  std::cout << (ok ? "PASS " : "FAIL ") << what
            << (ok || why.empty() ? "" : ": " + why) << std::endl;
  if (!ok) failures++;
}

static string slurp(const string& p)
{
  std::ifstream in(p.c_str(), std::ios::binary);
  return string(std::istreambuf_iterator<char>(in),
                std::istreambuf_iterator<char>());
}

static void put(const string& p, const string& text, bool append = false)
{
  std::ofstream(p.c_str(), append ? std::ios::app | std::ios::binary
                                  : std::ios::binary) << text;
}

static string line(const string& key, const string& value)
{
  return ".\thttp://www.emsl.pnl.gov/ecce:" + key + "\t\t" + value + "\n";
}

// Every file below dir with its bytes.
static string content(const string& dir)
{
  string all;
  std::vector<string> files;
  for (const auto& e : fs::recursive_directory_iterator(dir))
    if (!e.is_directory()) files.push_back(e.path().generic_string());
  std::sort(files.begin(), files.end());
  for (const string& f : files) all += f.substr(dir.size()) + "\n" + slurp(f);
  return all;
}

static size_t entries(const string& dir)
{
  size_t n = 0;
  for (const auto& e : fs::directory_iterator(dir))
    if (e.path().filename().string()[0] != '.') n++;
  return n;
}

int main(int argc, char **argv)
{
  if (argc != 3) return 2;
  const string user = string(argv[2]) + "/data/users/local";
  fs::remove_all(argv[2]);
  fs::create_directories(user);
  setenv("ECCE_LOCAL_DATA", (string(argv[2]) + "/data").c_str(), 1);
  setenv("ECCE_REALUSERHOME", argv[2], 1);

  const string src = string(argv[1]) + "/getting-started/ecceqm-water/stored";
  const string calc = StoredCalcCopy::calcName(src);
  const string stored = src + "/" + calc;
  Resource *top = EDSIFactory::getResource(EcceURL("file://" + user));
  ResourceType *type = ResourceDescriptor::getResourceDescriptor()
      .getResourceType("collection", "ecceProject", "");
  Resource *proj = top && type ? top->createChild("proj", type) : 0;
  check(proj && !calc.empty(), "project and example");
  if (failures) return 1;
  const string dir = user + "/proj/" + calc;
  const EcceURL url = proj->getURL().getChild(calc);
  string why;
  auto fresh = [&]() {
    fs::remove_all(user + "/proj/" + calc);
    EDSIFactory::removePoolResource(url);
    why.clear();
    const bool ok = StoredCalcCopy::copy(proj, stored, calc, why);
    check(ok, "copied", why);
    why.clear();
  };
  auto keeps = [&](const string& what) {
    why.clear();
    check(!StoredCalcCopy::untouched(url, stored, "", why) && !why.empty(),
          "kept: " + what);
    std::cout << "     " << why << std::endl;
  };

  fresh();
  check(StoredCalcCopy::untouched(url, stored, "", why), "a copy is untouched",
        why);
  check(slurp(dir + "/.ecce-meta").find(StoredCalcCopy::storedStamp(src)) !=
            string::npos, "the copy has its stamp");
  check(slurp(dir + "/.ecce-meta").find("exampleUnfinished") == string::npos,
        "no mark is left");
  check(entries(user + "/proj") == 1, "nothing beside the copy");
  put(dir + "/Thumbnail.jpeg", "x");
  put(dir + "/.ecce-meta", line("annotation", "ECCE's note"), true);
  check(StoredCalcCopy::untouched(url, stored, "ECCE's note", why),
        "ECCE's own note and picture count as untouched", why);
  keeps("annotation of the user's");

  fresh();
  put(dir + "/.ecce-meta", line("launch_machine", "cluster") +
                               line("job_jobid", "77"), true);
  keeps("rerun");
  fresh();
  put(dir + "/.ecce-meta", line("theory", "DFT/B3LYP"), true);
  keeps("method in the properties");
  fresh();
  put(dir + "/Parameters/SetupParams", "\n", true);
  keeps("edited method");
  fresh();
  put(dir + "/Parameters/chemsys.mvm", "\n", true);
  keeps("edited structure");
  fresh();
  put(dir + "/Outputs/notes.txt", "mine");
  keeps("a file of the user's");
  fresh();
  {
    string meta = slurp(dir + "/.ecce-meta"), out, l;
    std::istringstream in(meta);
    while (std::getline(in, l))
      if (l.find("exampleStamp") == string::npos) out += l + "\n";
    put(dir + "/.ecce-meta", out);
  }
  keeps("the user's own, without a stamp");
  fresh();
  {
    // as a file system that ignores case shows it
    string other = calc;
    other[0] = isupper(other[0]) ? tolower(other[0]) : toupper(other[0]);
    fs::rename(dir, user + "/proj/" + other);
    fs::create_directory_symlink(user + "/proj/" + other, dir);
    why.clear();
    const string was = content(user + "/proj/" + other);
    fs::remove(dir);
    check(!StoredCalcCopy::untouched(url, stored, "", why) &&
              why == "the name is written differently",
          "kept: name differing in case", why);
    check(StoredCalcCopy::copy(proj, stored, calc, why) &&
              content(user + "/proj/" + other) == was,
          "the new one leaves it alone", why);
    fs::remove_all(user + "/proj/" + other);
  }

  // H2 was stored anew with its bond: a copy without it is replaced
  {
    const string ex = string(argv[1]) +
        "/genchem/molecular-orbitals-of-diatomics/ecceqm-H2";
    const string from = ex + "/stored/H2", mine = user + "/proj/H2";
    const EcceURL there = proj->getURL().getChild("H2");
    check(StoredCalcCopy::isCurrent(ex + "/stored", ex + "/H2.qmout"),
          "the stored H2 belongs to its output");
    check(StoredCalcCopy::copy(proj, from, "H2", why), "H2 copied", why);
    const string mvm = mine + "/Parameters/chemsys.mvm";
    const string now = slurp(mvm);
    const size_t types = now.find("atom_type_list:");
    check(types != string::npos && now.find("num_bonds: 1\n") != string::npos,
          "H2 has its bond");
    const string old = now.substr(0, types) +
        "atom_type_list:\n        0   1\n        0   1\nnum_bonds: 0\n";
    put(mvm, old);
    why.clear();
    check(StoredCalcCopy::untouched(there, from, "", why),
          "H2 from before its bond is untouched", why);
    string moved = old;
    moved.replace(moved.find("atom_list:"), 10, "atom_list: ");
    put(mvm, moved);
    check(!StoredCalcCopy::untouched(there, from, "", why),
          "kept: H2 with another change");
    put(mvm, old);
    check(StoredCalcCopy::copy(proj, from, "H2", why, true) &&
              slurp(mvm) == now, "and gets its bond", why);
    fs::remove_all(mine);
    EDSIFactory::removePoolResource(there);
  }

  // LiH was stored anew with its basis set from an unchanged output: its
  //  stored stamp is not the one its output gives
  {
    const string ex = string(argv[1]) +
        "/genchem/polar-bonds-and-dipole-moments/ecceqm-LiH_dipole";
    const string from = ex + "/stored/LiH_dipole", mine = user + "/proj/LiH_dipole";
    const EcceURL there = proj->getURL().getChild("LiH_dipole");
    const string output = ex + "/LiH_dipole.qmout";
    const string now = StoredCalcCopy::storedStamp(ex + "/stored");
    const string then = StoredCalcCopy::stampOf(output);
    check(StoredCalcCopy::isCurrent(ex + "/stored", output),
          "a copy stored anew belongs to its output");
    check(!StoredCalcCopy::isCurrent(ex + "/stored", ex + "/LiH_dipole.qmin"),
          "and to no other file");
    check(now != then, "its stamp is not the old copy's");
    check(StoredCalcCopy::copy(proj, from, "LiH_dipole", why), "LiH copied", why);
    string meta = slurp(mine + "/.ecce-meta");
    const size_t at = meta.find(now);
    check(at != string::npos, "with the new stamp");
    if (at != string::npos) meta.replace(at, now.size(), then);
    put(mine + "/.ecce-meta", meta);
    const string basis = mine + "/Parameters/BasisSet.ecce_basisset";
    fs::remove(basis);
    fs::remove(mine + "/Parameters/SetupParams");
    why.clear();
    check(StoredCalcCopy::untouched(there, from, "", why),
          "the old LiH is untouched", why);
    check(StoredCalcCopy::copy(proj, from, "LiH_dipole", why, true) &&
              fs::exists(basis) &&
              slurp(mine + "/.ecce-meta").find(now) != string::npos,
          "and gets its basis set", why);
    put(basis, "\n", true);
    check(!StoredCalcCopy::untouched(there, from, "", why),
          "kept: LiH with an edited basis set");
    fs::remove_all(mine);
    EDSIFactory::removePoolResource(there);
  }

  // a disk that is full: no file may grow beyond some kB
  fresh();
  fs::remove(dir + "/Props/TE");
  check(StoredCalcCopy::untouched(url, stored, "", why),
        "an older copy that lacks a result is untouched", why);
  const string before = content(dir);
#ifndef _WIN32
  signal(SIGXFSZ, SIG_IGN);
#endif
#ifndef _WIN32
  struct rlimit old, small;
  getrlimit(RLIMIT_FSIZE, &old);
  small = old;
  small.rlim_cur = 12000;
  setrlimit(RLIMIT_FSIZE, &small);
  why.clear();
  const bool made = StoredCalcCopy::copy(proj, stored, calc, why, true);
  setrlimit(RLIMIT_FSIZE, &old);
  check(!made && !why.empty(), "a full disk fails the copy");
  check(content(dir) == before, "and the old one is as it was");
  check(entries(user + "/proj") == 1, "and nothing half is left");
#endif

  // what an interrupted copy left is cleared; without the mark it is kept
  fs::create_directories(user + "/proj/" + calc + "-example-new");
  put(user + "/proj/" + calc + "-example-new/.ecce-meta",
      line("exampleUnfinished", "1"));
  fs::create_directories(user + "/proj/" + calc + "-example-old");
  why.clear();
  check(StoredCalcCopy::copy(proj, stored, calc, why, true), "replaced", why);
  check(fs::exists(dir + "/Props/TE"), "the new one is there");
  check(!fs::exists(user + "/proj/" + calc + "-example-new") &&
            fs::exists(user + "/proj/" + calc + "-example-old") &&
            entries(user + "/proj") == 2, "the remains are cleared");
  check(!StoredCalcCopy::copy(proj, stored, calc, why),
        "nothing is replaced without being asked to");

  // An archive whose Props sidecar is damaged: no copy without properties.
  for (const bool damaged : {false, true}) {
    const string set = string(argv[2]) + (damaged ? "/bad" : "/good");
    ZipWriter zip;
    for (const auto& e : fs::recursive_directory_iterator(src))
      if (!e.is_directory()) {
        const string p = e.path().generic_string();
        zip.add("water/stored" + p.substr(src.size()), slurp(p));
      }
    if (damaged) zip.damage("water/stored/" + calc + "/Props/.ecce-meta");
    fs::create_directories(set);
    put(set + "/stored.zip", zip.bytes());
    const string from = set + "/water/stored/" + calc;
    fs::remove_all(dir);
    EDSIFactory::removePoolResource(url);
    why.clear();
    const bool made = StoredCalcCopy::copy(proj, from, calc, why);
    if (!damaged) {
      check(made && fs::exists(dir + "/Props/TE"), "copied from an archive", why);
    } else {
      check(!made && why.find("damaged properties in ") == 0,
            "a damaged side file fails the copy", why);
      check(!fs::exists(dir) && !fs::exists(dir + "-example-new"),
            "and nothing is left of it");
    }
  }

  // One bad name: nothing of the archive is written, here or outside.
  {
    const string set = string(argv[2]) + "/out";
    ZipWriter zip;
    for (const auto& e : fs::recursive_directory_iterator(src))
      if (!e.is_directory()) {
        const string p = e.path().generic_string();
        zip.add("water/stored" + p.substr(src.size()), slurp(p));
      }
    zip.add("water/stored/" + calc + "/../../escaped.txt", "x");
    fs::create_directories(set);
    put(set + "/stored.zip", zip.bytes());
    const string was = content(argv[2]);
    why.clear();
    check(!StoredCalcCopy::copy(proj, set + "/water/stored/" + calc, calc, why)
              && why.find("leads out of its folder") != string::npos,
          "an archive with a bad name is refused", why);
    check(content(argv[2]) == was, "and nothing was written");
  }
  std::cout << (failures ? "FAILED" : "PASSED") << std::endl;
  return failures ? 1 : 0;
}
