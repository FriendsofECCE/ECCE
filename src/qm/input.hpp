// ecce-qm input file.  Line oriented, case-insensitive keywords, '#' starts
// a comment.  Keywords:
//   title <text>
//   charge <int>                 (default 0)
//   multiplicity <int>           (default 1)
//   method <hf|svwn|pbe|b3lyp|pbe0|cam-b3lyp|wb97x|lc-wpbe|mp2>
//                                optionally prefixed r, u or ro; mp2 is RMP2 or
//                                UMP2 on HF orbitals (runtype energy; an open
//                                shell without a prefix gets UHF; romp2 is refused)
//                                (rhf, uhf, rohf, ub3lyp, rob3lyp, ...);
//                                without a prefix: restricted for
//                                multiplicity 1, restricted-open otherwise
//   basis <name>                 ECCE library name (def2-SVP, 6-31G*, ...)
//   spherical <true|false>       default true (spherical d, f, ...)
//   grid <nradial> <nangular>    DFT grid, default 99 590
//   grid_prune <true|false>      thin the angular grid near the nuclei
//                                (default true; false = full grid everywhere)
//   units <angstrom|bohr>        geometry units, default angstrom
//   guess_mix <true|false>       unrestricted singlet: look for a broken-symmetry
//                                solution below the closed-shell one, from a
//                                45 degree HOMO/LUMO mix (default false)
//   read_orbitals <file>         start the SCF from the orbitals a write_orbitals
//                                file holds (same basis name and atoms, else
//                                ignored with a note on stderr)
//   write_orbitals <file>        keep the final orbitals for read_orbitals
//   maxiter <n>, conv_energy <x>, conv_grad <x>
//   localise <true|false>        Pipek-Mezey localised occupied orbitals with
//                                valence-bond labels in the output (default
//                                true; closed-shell runs only)
//   virtuals <canonical|ivo>     virtual orbitals: canonical (default) or Hunt-Goddard
//                                improved virtuals (RHF/RKS closed shell; the
//                                RKS case applies the same HF-type correction)
//   solvent <name|none>          implicit solvent (CPCM, conductor-like PCM):
//                                water, methanol, ethanol, acetonitrile, dmso,
//                                chloroform, toluene, hexane; the energy and
//                                orbitals are those in the reaction field;
//                                gradients are analytic, frequencies use the
//                                finite-difference Hessian; polarizability and
//                                raman are refused
//   epsilon <x>                  the same with a dielectric constant of your own
//   cavity_scale <x>             solvent cavity: atomic spheres of x * Bondi radii (1.2)
//   density_fitting <true|false>  Coulomb and exact exchange with an auxiliary
//                                basis (RI-JK) instead of the four-centre integrals;
//                                default false.  The fitting set follows from the
//                                orbital basis; one without a suitable set is refused
//   frozen_core <true|false>     mp2: leave the noble-gas cores of the atoms out of the
//                                correlation (default true; false correlates every electron)
//   mp2_density_fitting <auto|true|false>  mp2: (ia|jb) from a correlation-fitting set
//                                (RI-MP2; cc-pVDZ, cc-pVTZ, aug-cc-pVDZ, def2-SVP, def2-TZVP have
//                                one) or from the exact integrals.  auto (default): fitted when
//                                the basis has a set, exact otherwise
//   dispersion <none|d3bj>       Grimme D3 with Becke-Johnson damping (two-body
//                                terms, no three-body term), added to the energy
//                                and the gradient; hf, pbe, b3lyp, pbe0 only.
//                                Frequencies then use the finite-difference Hessian
//   charges <loewdin|chelpg|mk ...>   extra charge sets besides Mulliken
//   runtype <energy|gradient|optimize|frequency|optfreq|ts|irc>   default energy;
//                                gradient adds the analytic nuclear gradient,
//                                optimize moves the nuclei to a minimum
//                                (Cartesian BFGS), frequency adds harmonic
//                                frequencies, IR intensities and
//                                thermochemistry, optfreq does both, ts
//                                optimises to a first-order saddle point
//                                (partitioned RFO from a computed Hessian,
//                                Bofill updates) and then runs frequencies
//   point_orbitals <yes|no>      scan and irc: write the orbitals of every point
//                                (default yes; no keeps the output small)
//   irc_step <x>, irc_max_points <n>, irc_direction <both|forward|backward>,
//   irc_hessian_every <n>        runtype irc: reaction path from the transition
//                                state in the editor, Gonzalez-Schlegel steps of
//                                x bohr*sqrt(amu) (0.1), at most n points per
//                                direction (0: until a minimum, with a ceiling
//                                from the size), Hessian updated (0) or
//                                recomputed every n points
//   ts_hessian_every <n>         ts: recompute the Hessian every n steps
//                                (default 1 where the Hessian is analytic,
//                                else 0: only at the start)
//   hessian_step <bohr>          frequency: finite-difference step (0.005)
//   temperature <K>, pressure <atm>   thermochemistry (298.15, 1)
//   symmetry_number <n>          rotational symmetry number (default: from the geometry)
//   polarizability <true|false>  static polarisability tensor by finite field
//                                (six extra SCFs) at the final geometry
//   raman <true|false>           frequency/optfreq: Raman activities and
//                                depolarisation ratios (polarisability at every
//                                displaced geometry, about 7x the cost)
//   excited_states <n>           the n lowest excited states of each spin asked
//                                for, by CIS (hf) or TDA (DFT), at the final
//                                geometry (0: none).  An open shell needs
//                                the method with u in front
//   excited_spin <singlet|triplet|both>  default singlet; no effect on an
//                                unrestricted calculation, which has one list
//   excited_method <tda|full>    full: TD-HF or TD-DFT with the de-excitations
//                                (default tda, which is CIS for hf)
//   parallel_points <true|false>  frequency: run displaced points concurrently
//                                when memory allows (default true; also off
//                                with ECCE_QM_SERIAL in the environment)
//   numeric_hessian <true|false>  frequency: force the finite-difference Hessian; by
//                                default closed-shell RHF frequencies are analytic
//                                (also forced by ECCE_QM_NUMERIC_HESSIAN in the environment)
//   field_step <au>              finite-field step, default 0.001
//   maxsteps <n>                 optimize: most energy+gradient evaluations (100)
//   opt_conv <normal|tight>      optimize: ORCA's Opt or TightOpt thresholds
//   basis_data ... end           explicit basis, replaces the library file:
//                                "shell <El> <S|P|D|F|G|H|I>" then one
//                                "exponent coefficient" row per primitive
//   ecp ... end                  effective core potentials, for elements whose basis_data
//                                needs one (a basis from the library brings its own):
//                                "core <El> <electrons replaced>", then "potential local"
//                                (U_L) and "potential <s|p|d|f|...>" (U_l - U_L), each
//                                followed by "power exponent coefficient" rows, a term
//                                being coefficient r^(power-2) exp(-exponent r^2)
//   geometry ... end             one atom per line: symbol x y z [ghost]; "ghost" keeps the
//                                basis but no nucleus or electrons (energy runs only); the symbol X
//                                is a dummy atom (no nucleus, electrons or basis)
//   reactant ... end, product ... end
//                                runtype ts: both ends of the reaction, lines and
//                                units as in geometry, the same atoms in the same
//                                order.  The search then starts from the highest
//                                point of a path between them; a geometry block is
//                                optional and, when given, is the start instead
//   ts_images <n>                points of that path, both ends included (3 to 51;
//                                default 9)
//   constraints ... end          optimize: "bond a b [r]", "angle a b c [deg]",
//                                "torsion a b c d [deg]", "fix a"; atoms count
//                                from 1 including dummies, no value = keep the
//                                starting one
//   scan ... end                 optimize: relaxed scan of one internal
//                                coordinate, one line "bond a b from to n",
//                                "angle a b c from to n" or "torsion a b c d
//                                from to n" (n points, from and to included;
//                                geometry units or degrees).  Each point is
//                                a constrained optimisation that starts from
//                                the previous point's geometry and orbitals;
//                                the other constraints stay in force
#pragma once
#include <iosfwd>
#include <map>
#include <string>
#include <vector>
#include "basislib.hpp"
#include "charges.hpp"
#include "excited.hpp"
#include "irc.hpp"
#include "molecule.hpp"
#include "mp2.hpp"
#include "optimizer.hpp"
#include "scf.hpp"
#include "solvent.hpp"

namespace qm {

enum class RunType { Energy, Gradient, Optimize, Frequency, OptFreq, TS, IRC };

inline bool does_frequencies(RunType t) { return t == RunType::Frequency || t == RunType::OptFreq || t == RunType::TS; }
inline bool does_optimize(RunType t) { return t == RunType::Optimize || t == RunType::OptFreq || t == RunType::TS; }

// A relaxed scan: constraint.value runs from start to end (bohr or radians)
// in points steps.
struct ScanSpec {
  bool on = false;
  GeoConstraint constraint;
  double start = 0, end = 0;
  int points = 0;
  double value(int k) const { return points < 2 ? start : start + (end - start) * k / (points - 1); }
};

// One structure of an ensemble to refine (runtype refine_energy, refine_opt).
struct EnsembleMember {
  int rank = 0;                 // K of "member K": where the structure stood in the source list
  double source_kcal = 0;       // the energy the source gave it, for refine_window
  bool has_source = false;
  Molecule mol;
};

struct Input {
  std::string title;
  Molecule mol;            // with two ends and no geometry block: the reactant
  bool two_ends = false;   // runtype ts from reactant and product
  bool has_guess = false;  // ... with a geometry block as the start
  Molecule reactant, product;
  int ts_images = 9;
  std::string basis = "STO-3G";
  int spherical = 1;     // 1 spherical, 0 Cartesian
  ScfOptions scf;
  bool molden = false;
  bool localise = true;   // keyword "localise": localised occupied orbitals (closed shell only)
  std::string read_orbitals, write_orbitals;  // file names, empty: none
  std::string solvent;    // name as given (or "epsilon"), empty: vacuum
  ChargeOptions charges;  // extra charge sets (keyword "charges")
  RunType runtype = RunType::Energy;
  // refine_energy / refine_opt: runtype is what each member gets (Energy,
  // Optimize); `mol` is the first member.  window < 0: every member.
  bool refine = false;
  std::vector<EnsembleMember> ensemble;
  double refine_window_kj = -1;
  OptOptions opt;
  IrcOptions irc;
  int irc_direction = 0;   // 0 both, +1 forward, -1 backward
  ScanSpec scan;
  bool point_orbitals = true;   // scan/IRC: orbitals at every point (a lean output when off)
  // Frequency runs: Cartesian step of the finite-difference Hessian (bohr),
  // temperature (K) and pressure (atm) of the thermochemistry, rotational
  // symmetry number (0: worked out from the geometry).
  double hessian_step = 0.005, temperature = 298.15, pressure = 1.0;
  int symmetry_number = 0;
  bool polarizability = false, raman = false;
  int excited_states = 0;  // number per spin
  ExcitedSpin excited_spin = ExcitedSpin::Singlet;
  bool excited_full = false;
  bool parallel_points = true;
  Mp2Options mp2;           // method mp2: correlation energy after the HF SCF
  bool numeric_hessian = false;  // frequency: finite differences even where the analytic Hessian applies
  double field_step = 0.001;   // a.u.
  // Z -> shells from a basis_data block (empty: use the library).
  std::map<int, std::vector<ShellDef>> explicit_basis;
  std::map<int, EcpDef> explicit_ecp;  // Z -> core potential from an ecp block
};

Input parse_input(std::istream& in);
Input parse_input_file(const std::string& path);

}  // namespace qm
