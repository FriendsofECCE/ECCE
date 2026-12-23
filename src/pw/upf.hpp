// A norm-conserving pseudopotential, read from a UPF version 2 file.
// Hartree atomic units: UPF stores energies in Rydberg, converted on reading.
#pragma once
#include <string>
#include <vector>

#include "xml.hpp"

namespace pw {

struct Projector {
  int l = 0;
  std::vector<double> rbeta;  // r beta(r)
};

struct AtomicOrbital {
  int l = 0;
  double occupation = 0;
  std::string label;
  std::vector<double> rchi;   // r chi(r)
};

enum class Functional { PBE, LDA_PW, LDA_PZ, Other };

struct Pseudopotential {
  std::string element;
  double zValence = 0;
  Functional functional = Functional::Other;
  std::string functionalText;     // as in the file
  std::string relativistic;       // "scalar", "no"
  bool coreCorrection = false;

  std::vector<double> r, rab;     // radii and dr/di: integral f dr = sum f rab
  std::vector<double> vlocal;     // Hartree
  std::vector<Projector> projectors;
  std::vector<double> d;          // Hartree, projectors x projectors, symmetric,
                                  // zero between different l
  std::vector<double> rhoCore;    // true density; empty without core correction
  std::vector<double> rhoAtom;    // 4 pi r^2 rho(r)
  std::vector<AtomicOrbital> orbitals;  // may be empty (the SG15 files have none)

  double dij(std::size_t i, std::size_t j) const { return d[i * projectors.size() + j]; }
};

// Both throw Error, whose text starts with the file name, for a file that is
// damaged or of a kind ecce-pw does not do (ultrasoft, PAW, UPF version 1, ...).
Pseudopotential parseUpf(const std::string& text, const std::string& name);
Pseudopotential readUpf(const std::string& path);

}  // namespace pw
