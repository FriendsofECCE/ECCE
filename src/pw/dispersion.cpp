#include "dispersion.hpp"
#include <sstream>
#include "d3_core.hpp"

namespace pw {

namespace {

int atomicNumber(const std::string& symbol) {
  static const char* const kSymbols =
      "H He Li Be B C N O F Ne Na Mg Al Si P S Cl Ar K Ca Sc Ti V Cr Mn Fe Co Ni Cu Zn Ga Ge As Se Br Kr "
      "Rb Sr Y Zr Nb Mo Tc Ru Rh Pd Ag Cd In Sn Sb Te I Xe Cs Ba La Ce Pr Nd Pm Sm Eu Gd Tb Dy Ho Er Tm Yb Lu "
      "Hf Ta W Re Os Ir Pt Au Hg Tl Pb Bi Po At Rn Fr Ra Ac Th Pa U Np Pu Am Cm Bk Cf Es Fm Md No Lr";
  std::istringstream symbols(kSymbols);
  std::string s;
  for (int z = 1; symbols >> s; ++z)
    if (s == symbol && z <= d3::max_element()) return z;
  throw Error("D3(BJ) has no reference data for the element '" + symbol + "'");
}

d3::Params parameters(Functional functional) {
  d3::Params p;
  if (functional != Functional::PBE || !d3::bj_params("pbe", p)) throw Error("D3(BJ) has no parameters for this functional: use pbe");
  return p;
}

}  // namespace

bool hasDispersion(Functional functional) { return functional == Functional::PBE; }

DispersionSetup dispersionSetup(Functional functional) {
  const d3::Params p = parameters(functional);
  const d3::Lattice l{};
  return {p.s6, p.s8, p.a1, p.a2, l.pair_cutoff, l.cn_cutoff};
}

double dispersionEnergy(const Crystal& crystal, Functional functional, DispersionDerivatives* derivatives) {
  const d3::Params p = parameters(functional);
  d3::Lattice lattice{};
  for (int i = 0; i < 3; ++i)
    for (int c = 0; c < 3; ++c) lattice.a[i][c] = crystal.cell.a(i, c);
  std::vector<int> z;
  std::vector<double> x;
  for (const Atom& a : crystal.atoms) {
    z.push_back(atomicNumber(crystal.species[a.species].pseudo.element));
    for (int c = 0; c < 3; ++c) x.push_back(a.r[c]);
  }
  d3::Derivatives d;
  const double energy = d3::bj_energy(z, x, p, &lattice, derivatives ? &d : nullptr);
  if (derivatives) {
    derivatives->forces.clear();
    for (std::size_t a = 0; a < z.size(); ++a) derivatives->forces.push_back(-Vector3d(d.gradient[3 * a], d.gradient[3 * a + 1], d.gradient[3 * a + 2]));
    for (int i = 0; i < 3; ++i)
      for (int c = 0; c < 3; ++c) derivatives->strain(i, c) = d.strain[i][c];
  }
  return energy;
}

}  // namespace pw
