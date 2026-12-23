//  The radial functions behind Plot functions in the basis panel (#1199),
//  from the shipped library, without a window.
//
//      gbsradial <data/admin/basissets>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "dsm/BasisRadial.H"
#include "dsm/EDSIGaussianBasisSetLibrary.H"

using namespace std;
using basisradial::Shell;

static int failures = 0;

static void check(bool ok, const string& what)
{
  cout << (ok ? "  ok:   " : "  FAIL: ") << what << endl;
  if (!ok) failures++;
}

static bool near(double a, double b, double by) { return fabs(a - b) < by; }

//  Integral of f over r from 0, on a logarithmic grid: core functions are
//  10000 times narrower than diffuse ones.
template <class F> static double integral(F f)
{
  double sum = 0;
  const double lo = log(1e-9), hi = log(200.0);
  const int n = 3000;
  for (int i = 0; i <= n; i++) {
    const double r = exp(lo + (hi - lo) * i / n);
    sum += f(r) * r * (i == 0 || i == n ? 0.5 : 1.0);
  }
  return sum * (hi - lo) / n;
}

static vector<Shell> load(EDSIGaussianBasisSetLibrary& library, const string& name, const string& el)
{
  vector<TGaussianBasisSet*> own = library.lookup(name.c_str(), TGaussianBasisSet::UnknownGBSType, el.c_str());
  vector<Shell> found = basisradial::shells(vector<const TGaussianBasisSet*>(own.begin(), own.end()), el);
  for (TGaussianBasisSet *g : own) delete g;
  return found;
}

int main(int argc, char **argv)
{
  if (argc < 2) return 2;
  EDSIGaussianBasisSetLibrary library(EcceURL("file://" + string(argv[1])));

  //  Every orbital set of the library that has the element.
  size_t sets = 0, count = 0, bad = 0;
  for (int t = TGaussianBasisSet::pople; t <= TGaussianBasisSet::DFTOrbital; t++) {
    const TGaussianBasisSet::GBSType type = (TGaussianBasisSet::GBSType)t;
    unique_ptr<vector<const char*>> names(library.gbsNameList(type, 0));
    if (!names) continue;
    for (const char *name : *names)
      for (const char *el : {"H", "O", "Fe"}) {
        if (!library.isSupported(name, type, el)) continue;
        vector<TGaussianBasisSet*> own = library.lookup(name, type, el);
        vector<Shell> found = basisradial::shells(vector<const TGaussianBasisSet*>(own.begin(), own.end()), el);
        for (TGaussianBasisSet *g : own) delete g;
        sets++;
        if (found.empty()) { bad++; cout << "  no shells: " << name << " " << el << endl; }
        for (const Shell& s : found) {
          count++;
          const double one = integral([&](double r) { return r * r * s.R(r) * s.R(r); });
          if (near(one, 1, 1e-6)) continue;
          if (++bad < 10) cout << "  " << name << " " << el << " " << s.label << ": " << one << endl;
        }
      }
  }
  check(sets > 200 && bad == 0, "the integral of r^2 R^2 is 1 to 1e-6: " + to_string(count) + " shells of " +
        to_string(sets) + " sets");

  //  STO-3G hydrogen against the exact 1s, R = 2 exp(-r).  The numbers are
  //  from the closed formulas for s Gaussians; -0.46658 hartree is the
  //  known STO-3G energy of the atom, -0.5 the exact one.
  vector<Shell> h = load(library, "STO-3G", "H");
  check(h.size() == 1 && h[0].l == 0 && h[0].exponents.size() == 3, "STO-3G hydrogen: one s shell of 3");
  if (h.size() == 1) {
    const Shell& s = h[0];
    auto exact = [](double r) { return 2 * exp(-r); };
    auto energy = [](auto R) {
      return integral([&](double r) {
        const double d = 1e-4 * r, slope = (R(r + d) - R(r - d)) / (2 * d);
        return 0.5 * r * r * slope * slope - r * R(r) * R(r);
      });
    };
    auto R = [&](double r) { return s.R(r); };
    const double same = integral([&](double r) { return r * r * s.R(r) * exact(r); });
    const double fitted = integral([&](double r) { return r * r * s.R(r) * 2 * pow(1.24, 1.5) * exp(-1.24 * r); });
    cout << "  R(0) " << s.R(0) << " exact 2; overlap with the exact 1s " << same << ", with exponent 1.24 "
         << fitted << "; energy " << energy(R) << " exact " << energy(exact) << endl;
    check(near(s.R(0), 2.227077, 1e-5), "its value at the nucleus: no cusp");
    check(near(same, 0.982562, 1e-5) && near(fitted, 0.999835, 1e-5), "its overlap with the exact 1s and with the Slater function it is fitted to");
    check(near(energy(R), -0.466582, 1e-5) && near(energy(exact), -0.5, 1e-5), "its energy lies above the exact one");
    check(near(s.primitive(0, 0.7) + s.primitive(1, 0.7) + s.primitive(2, 0.7), s.R(0.7), 1e-12), "the primitives add up to the shell");
  }

  vector<Shell> small = load(library, "6-31G", "O"), more = load(library, "6-31+G*", "O");
  const string words = basisradial::difference("6-31G", small, "6-31+G*", more);
  cout << "  " << basisradial::summary(small) << " | " << basisradial::summary(more) << endl << "  " << words << endl;
  check(basisradial::summary(small) == "3 s (6, 3, 1); 2 p (3, 1)", "6-31G oxygen: an SP shell gives an s and a p");
  check(more.size() == small.size() + 3 && words.find("d 1 (exponent 0.8, polarisation") != string::npos &&
        words.find("(exponent 0.0845, diffuse") != string::npos, "6-31+G* adds d polarisation and diffuse s and p");
  check(basisradial::difference("STO-3G", load(library, "STO-3G", "O"), "6-31G", small).find("another set") != string::npos,
        "STO-3G and 6-31G are different sets");
  check(basisradial::extent(more) > basisradial::extent(small), "diffuse functions reach further out");

  cout << (failures ? "FAILED" : "PASSED") << endl;
  return failures ? 1 : 0;
}
