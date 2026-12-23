/**
 * @file
 *
 * Spherically averaged free atoms in a calculation's own basis (#801), what
 * the deformation density subtracts from the molecule.
 *
 * Unrestricted Hartree-Fock with the electrons of every open shell spread
 * evenly over its members, so the density of each spin is a sphere.  Always
 * Hartree-Fock, whatever the calculation's method: the program says so.
 * All electrons: an atom with a core potential has no such density here.
 * Bohr and e/bohr^3.  No wx.
 */

#ifndef FREEATOMS_HH
#define FREEATOMS_HH

#include <string>
#include <vector>

#include "tdat/EspField.H"

namespace FreeAtoms
{
  /** 1 for "H"; 0 for a ghost atom or an unknown symbol. */
  int atomicNumber(const std::string& symbol);

  struct Atom
  {
    int z;
    double energy;                    // Eh
    std::string configuration;        // "1s2 2s2 2p3"
    // R_i(r) = sum_p coef[i][p] r^power[p] exp(-exponent[p] r^2)
    std::vector<double> exponent;
    std::vector<int> power;
    std::vector< std::vector<double> > coef;
    std::vector<double> electrons;    // in shell i, both spins apart
    double reach;                     // the density is nothing beyond this

    Atom() : z(0), energy(0.0), reach(0.0) {}
    double density(double r) const;
  };

  /**
   * The atom `z` in the basis functions that sit on it.  False, with the
   * reason in `complaint`, when the basis cannot hold its electrons or the
   * iterations do not settle.
   */
  bool solve(int z, const std::vector<EspBasisFunction>& basis, Atom& atom,
             std::string& complaint);
}

#endif
