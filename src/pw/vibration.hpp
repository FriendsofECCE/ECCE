// Vibrations with the period of the cell (the Gamma point of its phonons), from
// forces at displaced atoms.
#pragma once
#include "forces.hpp"

namespace pw {

struct VibrationOptions {
  bool wanted = false;
  double step = 0.02;                // bohr
};

struct Displacement {                // one finished run
  int number = 0, of = 0, atom = 0;
  Vector3d by = Vector3d::Zero();    // bohr
  int iterations = 0, kpoints = 0;
  double seconds = 0;                // since the first began
};

struct Vibrations {
  int displacements = 0, done = 0;
  std::vector<double> masses;        // u, per atom
  Eigen::VectorXd frequencies;       // cm-1, imaginary ones negative; first the translations and rotations, exactly 0
  Eigen::MatrixXd modes;             // columns: displacements of the atoms, length 1
  // The translations before the sum rule was applied, cm-1: 0 in an exact calculation.
  Vector3d acoustic = Vector3d::Zero();
  // A single molecule in vacuum turns as a whole; the images hold it back. What its rotations had, cm-1: 2 or 3, else empty.
  Eigen::VectorXd rotations;
  double seconds = 0;
};

// Positions of the atoms of a single molecule in vacuum, joined across the borders of the cell; empty for anything else.
std::vector<Vector3d> freeMolecule(const Crystal& crystal);

// The orbitals of a finished run at the k-points of a system with less symmetry: turned with
// (w^-1)^T, a phase for the translation, the complex conjugate where only -k is a point of the run.
std::vector<Eigen::MatrixXcd> orbitalsAt(const PlaneWaveSystem& from, const ScfResult& r, const PlaneWaveSystem& to);

double atomicMass(const std::string& element);   // u

// scf must be converged; the symmetry of the system decides which atoms move.
Vibrations vibrations(const PlaneWaveSystem& system, const ScfResult& scf, const VibrationOptions& options,
                      const std::function<void(const Displacement&)>& report);

}  // namespace pw
