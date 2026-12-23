// Partial occupations for metals: each level is spread over a width w, and the
// step from filled to empty becomes a smooth function of x = (mu - e)/w.
#pragma once
#include <vector>

#include "cell.hpp"

namespace pw {

enum class Smearing { None, Gaussian, Cold, MethfesselPaxton };   // Cold: Marzari-Vanderbilt

const char* smearingName(Smearing s);
// Part of a level that is filled.  Cold smearing goes above 1, Methfessel-Paxton
// also below 0.
double occupation(Smearing s, double x);
// Its contribution to the smearing energy (-TS for a thermal distribution) in units of w.
double smearingEnergy(Smearing s, double x);
// The energy with smearing is E(0) + O(w^n): 2 Gaussian, 3 cold, 4 Methfessel-Paxton.
int smearingOrder(Smearing s);

// The level mu at which the bands hold the electrons, 2 per band.
double fermiLevel(Smearing s, double width, const std::vector<Eigen::VectorXd>& bands,
                  const std::vector<KPoint>& kpoints, double electrons);

}  // namespace pw
