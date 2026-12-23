// Deformation density (#801): molecule minus spherical free atoms, wx-free.
//
//   deformation_test TESTS-FOLDER
//
// The atoms against ecce-qm (exact integrals, same basis) and the molecules
// against what is known exactly: the deformation density integrates to minus
// the charge.  Two calculations must be refused: one with a core potential,
// and one whose coefficients are read in another code's order of d and f.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

#include "util/EcceURL.H"
#include "tdat/DensityPlane.H"
#include "tdat/FreeAtoms.H"
#include "tdat/MoAoBasis.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/IPropCalculation.H"
#include "dsm/Resource.H"

using namespace std;
namespace fs = std::filesystem;

static int failures = 0;
static void check(bool ok, const string& what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what.c_str());
  if (!ok) failures++;
}
static void agree(double found, double expected, double tolerance, const string& what)
{
  char buf[120];
  snprintf(buf, sizeof buf, ": %.6f, expected %.6f +- %g", found, expected, tolerance);
  check(fabs(found - expected) <= tolerance, what + buf);
}

static void load(const string& dir, DensityPlane::Evaluator& ev, IPropCalculation **out = 0)
{
  IPropCalculation *calc = dynamic_cast<IPropCalculation*>(
    EDSIFactory::getResource(EcceURL("file://" + dir)));
  if (!calc || !ev.build(calc)) {
    cerr << dir << ": " << (calc ? ev.complaint : "not a calculation") << endl;
    exit(1);
  }
  if (out) *out = calc;
}

//  An uncontracted shell list {l, exponent}: helium and nitrogen near the
//  Hartree-Fock limit.
static FreeAtoms::Atom evenTempered(int z, int ns, double s, int np, double p)
{
  vector<EspBasisFunction> basis;
  for (int i = 0; i < ns + np; i++) {
    EspBasisFunction f;
    const bool isP = i >= ns;
    f.angularCoef = {1.0};
    f.powerX = {isP ? 1 : 0}; f.powerY = {0}; f.powerZ = {0};
    f.exponent = {isP ? p*pow(2.2, i - ns) : s*pow(2.2, i)};
    f.contraction = {1.0};
    basis.push_back(f);
  }
  FreeAtoms::Atom atom;
  string why;
  if (!FreeAtoms::solve(z, basis, atom, why)) { cerr << why << endl; exit(1); }
  return atom;
}

//  4 pi int r^2 rho dr over ln r.
static double electronsOf(const FreeAtoms::Atom& atom)
{
  double sum = 0;
  const double h = 0.01;
  for (double x = -14; x < 4; x += h) {
    const double r = exp(x);
    sum += 4*M_PI*r*r*r*atom.density(r)*h;
  }
  return sum;
}

static FreeAtoms::Atom atomOf(const string& dir, size_t a)
{
  DensityPlane::Evaluator ev;
  IPropCalculation *calc = 0;
  load(dir, ev, &calc);
  MoAoBasis::OrbitalSet os;
  FreeAtoms::Atom atom;
  string why;
  if (!MoAoBasis::orbitalSet(calc, ev.symbols, ev.coordsAng, os, &why)) { cerr << why; exit(1); }
  vector<EspBasisFunction> mine;
  for (const EspBasisFunction& b : os.basis) {
    double away = 0;
    for (int k = 0; k < 3; k++) away += fabs(b.center[k] - ev.coordsAng[3*a + k]/0.52917721092);
    if (away < 1e-3) mine.push_back(b);
  }
  if (!FreeAtoms::solve(FreeAtoms::atomicNumber(ev.symbols[a]), mine, atom, why)) {
    cerr << why << endl;
    exit(1);
  }
  return atom;
}

static double boxIntegral(const DensityPlane::Evaluator& ev, double h, double margin)
{
  double lo[3] = {1e9, 1e9, 1e9}, hi[3] = {-1e9, -1e9, -1e9};
  for (size_t i = 0; i < ev.coordsAng.size(); i++) {
    lo[i % 3] = min(lo[i % 3], ev.coordsAng[i] - margin);
    hi[i % 3] = max(hi[i % 3], ev.coordsAng[i] + margin);
  }
  double sum = 0;
  for (double x = lo[0]; x <= hi[0]; x += h)
    for (double y = lo[1]; y <= hi[1]; y += h)
      for (double z = lo[2]; z <= hi[2]; z += h) sum += ev.density(x, y, z);
  return sum*pow(h/0.52917721092, 3);
}

int main(int argc, char **argv)
{
  if (argc < 2) { cerr << "usage: deformation_test TESTS-FOLDER\n"; return 2; }
  const string root = fs::absolute(argv[1]).string();
  const string fields = root + "/tdat/densityfields-fixtures/";
  const string tif6 = root + "/fragorb/fixtures/tif6", crco6 = root + "/fragorb/fixtures/crco6";
  EDSIServerCentral central;
  string why;

  agree(evenTempered(2, 16, 0.08, 0, 0).energy, -2.861680, 5e-6, "He, Hartree-Fock limit");
  agree(evenTempered(7, 20, 0.05, 12, 0.05).energy, -54.40454, 1e-4, "N, Hartree-Fock limit");

  //  Cr is spherical in its ground state: the energy of ecce-qm.
  {
    DensityPlane::Evaluator ev;
    load(crco6, ev);
    size_t cr = 0;
    while (cr < ev.symbols.size() && ev.symbols[cr] != "Cr") cr++;
    const FreeAtoms::Atom atom = atomOf(crco6, cr);
    check(atom.configuration == "1s2 2s2 2p6 3s2 3p6 3d5 4s1", "Cr is " + atom.configuration);
    agree(atom.energy, -1043.197072, 2e-6, "Cr in def2-SVP");
    agree(electronsOf(atom), 24, 1e-4, "electrons of Cr");
  }

  for (const char *name : {"n2", "water"}) {
    DensityPlane::Evaluator ev;
    load(fields + name, ev);
    agree(ev.integral(), ev.electrons(), 1e-3, string(name) + ", electrons of the molecule");
    check(ev.subtractFreeAtoms(why), string(name) + " accepted");
    agree(boxIntegral(ev, 0.1, 4.0), 0, 0.02, string(name) + ", integral");
    if (string(name) == "n2") {
      agree(ev.density(0, 0, 0), 0.1602, 5e-4, "N2, middle of the bond");
      agree(ev.density(0.9, 0, 0), 0.1533, 5e-4, "N2, lone pair");
      agree(ev.density(0.549, 0.3, 0), -0.0774, 5e-4, "N2, beside the nucleus");
    }
  }
  {
    DensityPlane::Evaluator ev;
    load(tif6, ev);
    agree(ev.integral(), 78, 1e-3, "TiF6(2-), electrons of the molecule");
    check(ev.subtractFreeAtoms(why), "TiF6(2-) accepted");
    agree(boxIntegral(ev, 0.1, 4.0), 2, 0.02, "TiF6(2-), integral");
  }
  {
    DensityPlane::Evaluator ev;
    load(root + "/tdat/deformation-fixtures/agnh3", ev);
    agree(ev.integral(), 38, 1e-3, "Ag(NH3)2(+), valence electrons");
    const double before = ev.density(0, 0, 1);
    const bool taken = ev.subtractFreeAtoms(why);
    check(!taken && why.find("core potential") != string::npos,
          "a core potential is refused: " + why);
    check(!ev.isDeformation() && ev.density(0, 0, 1) == before, "the plain density stays");
  }
  {
    //  ORCA's coefficients taken for ECCE-QM's: d and f in another order.
    const fs::path copy = fs::current_path() / "deformation-misread";
    fs::remove_all(copy);
    fs::copy(tif6, copy, fs::copy_options::recursive);
    ifstream in(copy / ".ecce-meta");
    string meta((istreambuf_iterator<char>(in)), istreambuf_iterator<char>());
    in.close();
    const string key = "ecce:application\t\t";
    const size_t at = meta.find(key + "ORCA");
    if (at == string::npos) { cerr << "no application in the fixture\n"; return 1; }
    meta.replace(at + key.size(), 4, "ECCE-QM");
    ofstream(copy / ".ecce-meta") << meta;
    DensityPlane::Evaluator ev;
    load(copy.string(), ev);
    agree(ev.integral(), 76.27, 0.01, "TiF6(2-) misread");
    const bool taken = ev.subtractFreeAtoms(why);
    check(!taken && why.find("76.27") != string::npos,
          "misread orbitals are refused: " + why);
    fs::remove_all(copy);
  }

  printf("%d failures\n", failures);
  return failures ? 1 : 0;
}
