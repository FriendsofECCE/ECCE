#include "d3.hpp"
#include "common.hpp"

namespace qm {

double d3bj_energy(const Molecule& mol, const D3Params& p, std::vector<double>* grad) {
  std::vector<int> at, Z;  // the real atoms: their indices and elements
  std::vector<double> x;
  for (size_t i = 0; i < mol.atoms.size(); ++i) {
    const int z = mol.atoms[i].Z;
    if (z == 0) continue;
    if (z < 1 || z > d3::max_element()) throw Error(std::string("D3(BJ) has no reference data for element ") + element_symbol(z));
    at.push_back(int(i));
    Z.push_back(z);
    for (int c = 0; c < 3; ++c) x.push_back(mol.atoms[i].x[c]);
  }
  d3::Derivatives d;
  const double E = d3::bj_energy(Z, x, p, nullptr, grad ? &d : nullptr);
  if (grad)
    for (size_t i = 0; i < at.size(); ++i)
      for (int c = 0; c < 3; ++c) (*grad)[3 * size_t(at[i]) + c] += d.gradient[3 * i + c];
  return E;
}

}  // namespace qm
