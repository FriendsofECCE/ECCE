// The Kohn-Sham Hamiltonian in plane waves at one k-point:
//   (|k+G|^2/2) + V(r) on the FFT grid + sum_ij |beta_i> D_ij <beta_j|.
#pragma once
#include <functional>
#include <memory>

#include "basis.hpp"
#include "formfactor.hpp"

namespace pw {

struct Species {
  std::string name, file;
  Pseudopotential pseudo;
  std::shared_ptr<const FormFactors> form;
};

struct Atom {
  int species = 0;
  Vector3d r;          // cartesian
};

struct Crystal {
  Cell cell;
  std::vector<Species> species;
  std::vector<Atom> atoms;
  double charge = 0;   // of the cell, made neutral by a uniform background
  double electrons() const;
};

// f(q) on an even mesh with six-point interpolation: the projectors are needed
// at every |k+G| of every k-point, and each value is a radial integral.
class RadialTable {
 public:
  RadialTable(const std::function<double(double)>& f, double qmax);
  double operator()(double q) const;
  double slope(double q) const;   // of the interpolating polynomial
 private:
  std::vector<double> y_;
  std::ptrdiff_t first(double x) const;   // of the six points
};

// The radial parts of one species, tabulated.
struct SpeciesTables {
  std::vector<RadialTable> projectors, orbitals;
};
std::vector<SpeciesTables> tabulate(const Crystal& crystal, double qmax);

// Real spherical harmonic, m = 0 .. 2l, of the direction of q (l <= 3).
double realHarmonic(int l, int m, const Vector3d& q);
Vector3d realHarmonicGradient(int l, int m, const Vector3d& q);   // by the components of q; 0 at q = 0

class Hamiltonian {
 public:
  Hamiltonian(const Crystal& crystal, const std::vector<SpeciesTables>& tables, const Fft& fft, PlaneWaves waves);

  // The local potential on the FFT grid; kept by reference.
  void setPotential(const Eigen::VectorXd& v);
  Eigen::MatrixXcd apply(const Eigen::MatrixXcd& psi) const;
  Eigen::MatrixXcf applySingle(const Eigen::MatrixXcf& psi) const;   // in single precision; not from two threads at once

  const PlaneWaves& waves() const { return waves_; }
  const Eigen::VectorXd& kinetic() const { return kinetic_; }
  const Eigen::MatrixXcd& projectors() const { return beta_; }
  const Eigen::MatrixXd& coupling() const { return d_; }   // D / V
  const Eigen::VectorXd& potential() const { return *v_; }
  double volume() const { return volume_; }
  const Fft& fft() const { return fft_; }
  Eigen::VectorXd diagonal() const { return (kinetic_ + nonlocalDiagonal_).array() + mean_; }

  // Adds weight |psi_n(r)|^2 / V summed over the columns.
  void addDensity(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights, Eigen::VectorXd& rho) const;
  // Sums over the columns, each with its weight.
  double kineticEnergy(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights) const;
  double nonlocalEnergy(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights) const;
  // Forces of the nonlocal potential on the atoms.
  std::vector<Vector3d> nonlocalForces(const Eigen::MatrixXcd& psi, const Eigen::VectorXd& weights, std::size_t atoms) const;
  // dE/d(strain) of the nonlocal energy, Hartree.
  Eigen::Matrix3d nonlocalStrain(const Crystal& crystal, const std::vector<SpeciesTables>& tables, const Eigen::MatrixXcd& psi,
                                 const Eigen::VectorXd& weights) const;
  // Atomic orbitals of the files, one column each; may be none.
  Eigen::MatrixXcd atomicOrbitals(const Crystal& crystal, const std::vector<SpeciesTables>& tables) const;

 private:
  const Fft& fft_;
  PlaneWaves waves_;
  double volume_;
  Eigen::VectorXd kinetic_, nonlocalDiagonal_;
  Eigen::MatrixXcd beta_;
  Eigen::MatrixXd d_;               // D / V
  // Few elements of D are not zero: 1 to 2 of each column.
  struct Entry { Eigen::Index p, q; double value; };
  std::vector<Entry> entries_;
  // D x.
  template <class R>
  Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic> coupled(const Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>& x) const;
  Eigen::MatrixXcd overlaps(const Eigen::MatrixXcd& psi) const;   // of the projectors
  Eigen::MatrixXcd weighed(const Eigen::MatrixXcd& psi, const Eigen::MatrixXcd& c, const Eigen::VectorXd& weights) const;
  std::vector<std::size_t> owner_;  // the atom of each column of beta_
  const Eigen::VectorXd* v_ = nullptr;
  double mean_ = 0;
  // In single precision, made when first asked for.
  mutable Eigen::MatrixXcf betaSingle_;
  mutable Eigen::VectorXf vSingle_;
  template <class R, class Potential>
  Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic> applyIn(
      const Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>& psi, const Potential& v,
      const Eigen::Matrix<std::complex<R>, Eigen::Dynamic, Eigen::Dynamic>& beta) const;
};

}  // namespace pw
