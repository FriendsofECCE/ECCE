// SPDX-License-Identifier: ECL-2.0
#include "cluster.hpp"

#include "../qm/molecule.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <random>
#include <stdexcept>
#ifdef _OPENMP
#include <omp.h>
#endif

namespace eccextb {
namespace {
const double kKjPerHartree = 2625.4996;
const int kTrials = 10;  // placements tried for each molecule

double vdwRadius(int z) {  // angstrom, Bondi
  switch (z) {
    case 1: return 1.10;
    case 6: return 1.70;
    case 7: return 1.55;
    case 8: return 1.52;
    case 9: return 1.47;
    case 15: return 1.80;
    case 16: return 1.80;
    case 17: return 1.75;
    default: return 1.9;
  }
}

Molecule build(const std::vector<int>& z, const std::vector<std::array<double, 3>>& angstrom) {
  Molecule m;
  m.z = z;
  m.charge = 0;
  m.unpaired = 0;
  m.xyz.resize(3, int(z.size()));
  for (std::size_t i = 0; i < z.size(); ++i)
    for (int k = 0; k < 3; ++k) m.xyz(k, int(i)) = angstrom[i][k] / kBohrInAngstrom;
  return m;
}

bool failed(const Optimised& o) { return !std::isfinite(o.energy) || o.energy == 0; }

// The trial: the solvent turned at random and put on a random side, brought in
// from afar until its closest contact is `scale` of the van der Waals radii.
Molecule place(const Molecule& cluster, const Molecule& solvent, std::mt19937& rng, double scale) {
  std::normal_distribution<double> gauss;
  Eigen::Quaterniond q(gauss(rng), gauss(rng), gauss(rng), gauss(rng));
  q.normalize();
  Eigen::Vector3d dir(gauss(rng), gauss(rng), gauss(rng));
  dir.normalize();
  const Eigen::Vector3d centre = cluster.xyz.rowwise().mean();
  const Eigen::Vector3d own = solvent.xyz.rowwise().mean();
  Eigen::Matrix3Xd turned(3, solvent.size());
  for (int i = 0; i < solvent.size(); ++i) turned.col(i) = q * (solvent.xyz.col(i) - own);
  const auto contact = [&](double t) {
    double least = 1e9;
    for (int i = 0; i < solvent.size(); ++i) {
      const Eigen::Vector3d at = centre + dir * t + turned.col(i);
      for (int j = 0; j < cluster.size(); ++j)
        least = std::min(least, (at - cluster.xyz.col(j)).norm() * kBohrInAngstrom /
                                    (vdwRadius(solvent.z[i]) + vdwRadius(cluster.z[j])));
    }
    return least;
  };
  double reach = 0;
  for (int j = 0; j < cluster.size(); ++j) reach = std::max(reach, (cluster.xyz.col(j) - centre).norm());
  double t = reach + 20;
  while (t > 0 && contact(t) > scale) t -= 0.1;
  Molecule m = cluster;
  const int n = cluster.size();
  m.z.insert(m.z.end(), solvent.z.begin(), solvent.z.end());
  m.xyz.conservativeResize(Eigen::NoChange, n + solvent.size());
  for (int i = 0; i < solvent.size(); ++i) m.xyz.col(n + i) = centre + dir * t + turned.col(i);
  return m;
}
}  // namespace

bool shellSolvent(const std::string& name, Molecule& out) {
  if (name == "water") out = build({8, 1, 1}, {{0, 0, 0}, {.757, .586, 0}, {-.757, .586, 0}});
  else if (name == "methanol")
    out = build({6, 8, 1, 1, 1, 1}, {{0, 0, 0}, {1.427, 0, 0}, {1.7316, .9104, 0}, {-.3187, -1.0424, 0},
                                     {-.3187, .5212, .9027}, {-.3187, .5212, -.9027}});
  else if (name == "acetonitrile")
    out = build({6, 6, 7, 1, 1, 1}, {{0, 0, 0}, {1.46, 0, 0}, {2.617, 0, 0}, {-.3633, 1.0276, 0},
                                     {-.3633, -.5138, .8899}, {-.3633, -.5138, -.8899}});
  else return false;
  return true;
}

ShellResult growShell(const Molecule& given, const std::string& solventName, int count, int seed,
                      const Optimiser& optimise, std::ostream& os) {
  Molecule solvent;
  if (!shellSolvent(solventName, solvent)) throw std::runtime_error("the solvent of the shell is water, methanol or acetonitrile");
#ifdef _OPENMP
  omp_set_max_active_levels(1);  // one thread per optimisation
#endif
  os << std::fixed;
  os << "progress solvation step=0/" << count << "\n";
  os.flush();
  Optimised cluster = optimise(given, false);
  if (failed(cluster)) throw std::runtime_error("the optimisation of the solute did not converge");
  const Optimised free = optimise(solvent, false);
  if (failed(free)) throw std::runtime_error("the optimisation of the solvent molecule did not converge");
  os << "shell_solvent " << solventName << "\nshell_solute_energy " << std::setprecision(10) << cluster.energy
     << "\nshell_solvent_energy " << free.energy << "\n";
  Graph expected = bondGraph(cluster.mol);
  const Graph unit = bondGraph(free.mol);
  const double soluteEnergy = cluster.energy;
  std::mt19937 rng(static_cast<unsigned>(seed));
  ShellResult result;

  for (int k = 1; k <= count; ++k) {
    // The trials are drawn one after the other, so the result does not depend on the threads.
    std::vector<Molecule> trials;
    std::uniform_real_distribution<double> contact(0.8, 1.0);
    for (int t = 0; t < kTrials; ++t) trials.push_back(place(cluster.mol, free.mol, rng, contact(rng)));
    // The bonds of everything so far and the solvent's own, none between them.
    Graph want = expected;
    const int n = cluster.mol.size();
    for (const auto& b : unit.bonds) {
      want.bonds.emplace_back();
      for (int j : b) want.bonds.back().push_back(n + j);
    }
    std::vector<Optimised> rough(trials.size());
#pragma omp parallel for schedule(dynamic)
    for (int t = 0; t < int(trials.size()); ++t) rough[t] = optimise(trials[t], true);
    int best = -1;
    for (int t = 0; t < int(trials.size()); ++t)
      if (!failed(rough[t]) && bondGraph(rough[t].mol) == want && (best < 0 || rough[t].energy < rough[best].energy)) best = t;
    if (best < 0) throw std::runtime_error("no placement of solvent molecule " + std::to_string(k) + " kept the bonds of the molecules");
    Optimised fine = optimise(rough[best].mol, false);
    if (failed(fine) || !(bondGraph(fine.mol) == want))
      throw std::runtime_error("the tight optimisation of the cluster with solvent molecule " + std::to_string(k) + " changed its bonds");
    ShellStep step;
    step.energy = fine.energy;
    step.binding = (fine.energy - cluster.energy - free.energy) * kKjPerHartree;
    result.steps.push_back(step);
    cluster = fine;
    expected = want;
    os << "shell_step " << k << " " << std::setprecision(10) << step.energy << " " << std::setprecision(3) << step.binding << "\n";
    os << "progress solvation step=" << k << "/" << count << "\n";
    os.flush();
  }
  os << "begin solvation_shell  # step energy(hartree) binding(kJ/mol)\n";
  for (std::size_t k = 0; k < result.steps.size(); ++k)
    os << k + 1 << " " << std::setprecision(10) << result.steps[k].energy << " " << std::setprecision(3) << result.steps[k].binding << "\n";
  os << "end solvation_shell\n";
  if (count > 0)
    os << "shell_mean_binding " << std::setprecision(3)
       << (cluster.energy - soluteEnergy - count * free.energy) * kKjPerHartree / count << "\n";
  // The cluster has other atoms than the calculation's structure, and a
  // one-step geometry trace is not listed; an ensemble of one is, so the
  // Viewer shows the cluster, as for CREST's cluster growth.
  os << "begin conformer 1 relative_kcal 0.0000  # index symbol x y z (angstrom)\n" << std::setprecision(10);
  for (int i = 0; i < cluster.mol.size(); ++i) {
    os << i + 1 << " " << qm::element_symbol(cluster.mol.z[i]);
    for (int c = 0; c < 3; ++c) os << " " << cluster.mol.xyz(c, i) * kBohrInAngstrom;
    os << "\n";
  }
  os << "end conformer\n";
  result.cluster = cluster.mol;
  return result;
}
}  // namespace eccextb
