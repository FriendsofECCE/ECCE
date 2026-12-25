// ecce-md input file.  Line oriented, case-insensitive keywords, '#' starts a
// comment.  Units: nm, ps, u, e, kJ/mol, K.  Keywords:
//   title <text>
//   runtype <energy|minimize|md>   default energy
//   box <a> [<b> <c>] | none       edges of a periodic orthorhombic box (default none)
//   cutoff <nm> | none             default 1.0 in a box, none without one
//   skin <nm>                      neighbour list beyond the cutoff (0.1)
//   lj_cutoff <shift|tail|cut>     default shift, see forces.hpp
//   mixing <lorentz-berthelot|geometric>   sigma of unlike pairs (epsilon is
//                                  the geometric mean in both)
//   ewald_accuracy <x>             default 1e-5, see ewald.hpp
//   timestep <ps> (0.002), steps <n> (1000)
//   equilibration_steps <n> (0)    steps before those of `steps`, on the same time
//                                  axis; the averages leave them out
//   equilibration_ensemble <nvt|npt>   default npt before npt, nvt otherwise
//   equilibration_tau <ps>         thermostat_tau of that part (default the same)
//   temperature <K>                starting velocities, and the thermostat
//   velocities <draw|keep>         default draw if there is a temperature, but
//                                  keep after read_restart
//   ensemble <nve|nvt|npt>         default nve, see ensemble.hpp
//   thermostat_tau <ps> (0.1)
//   pressure <bar> (1), barostat_tau <ps> (1), barostat_every <n> (10),
//   compressibility <1/bar> (4.5e-5)   an estimate; sets the barostat's pace
//   seed <n>                       default 1, after read_restart the one there
//   remove_momentum <yes|no>       stop the centre of mass at the start (yes)
//   minimizer <fire|sd>, min_fmax <kJ/mol/nm> (10), min_steps <n> (5000),
//   min_move <nm> (0.01)
//   thermo_every <n> (100)         lines of the energy table
//   trajectory <file.gro>, trajectory_every <n> (100), trajectory_decimals <n> (3)
//   write_restart <file>           state after the last step
//   restart_every <n>              also every n steps (default 0, never); a run
//                                  continued from there gives the same bits
//   read_restart <file>            positions, velocities, box and step number,
//                                  seed and conserved quantity; the types come from the input
//   print_forces <yes|no>          forces of the final configuration (no)
//   types                          one line per type, then end
//     <name> <mass> <charge> <sigma> <epsilon>
//   pairs                          sigma and epsilon in place of the mixing rule
//     <name> <name> <sigma> <epsilon>
//   model <name>                   built-in types and molecules: noble-gases, spce,
//                                  tip3p, spcfw, nacl-spce, nacl-tip3p, trappe
//                                  and, of beads, kremer-grest and cooke-lipid
//   molecule <name>                a molecule, described once, then end; atoms
//                                  count from 1 within it
//     atom <type> <x> <y> <z>      a geometry, for fill
//     bond <i> <j> <r0> <k>        k/2 (r-r0)^2, kJ/mol/nm^2; or 'rigid' for k
//     angle <i> <j> <k> <theta0> <k>   k/2 (theta-theta0)^2, degrees and
//                                  kJ/mol/rad^2; or 'rigid', between rigid bonds
//     exclude <n>                  pairs up to n bonds apart do not interact
//                                  otherwise (default 2: bonds and angles)
//   atoms [<molecule>]             one line per atom, then end; with a name, whole
//                                  molecules of it, as many as there are
//     <type> <x> <y> <z> [<vx> <vy> <vz>]
//   fill <molecule or type> <n>    n more in the free places of a lattice, turned
//                                  at random (seed): minimise before md
//   minimize_first <yes|no>        minimise before the velocities are drawn (no)
//
// Beads, in reduced units (sigma, epsilon, the mass of a bead and Boltzmann's
// constant are 1; time in tau); see beads.hpp:
//   units lj                       first of all; also sets the defaults timestep
//                                  0.005, skin 0.4, tau 2, thermostat langevin, and
//                                  takes the averages every tenth step
//   lj_cutoff wca                  pairs repel only; the cutoff follows from them
//   attraction <type> <type> <epsilon> <width>   beyond the minimum
//   chain <name> <type> <n> [<k> <R0>]   a molecule: n beads, FENE bonds (30, 1.5)
//   within molecule:
//     fene <i> <j> <k> <R0>        a bond that cannot be longer than R0
//     spring <i> <j> <r0> <k>      as bond, but the two are not excluded for it
//   scatter <molecule> <n>         n at random places, chains as random walks
//   push_steps <n> (10000)         steps that push those apart before the run
//   box density <d>                a cube for what scatter and fill put in it
//   thermostat <rescaling|langevin>   of nvt; tau is then the friction time
#pragma once
#include <istream>
#include <string>
#include "forces.hpp"
#include "ensemble.hpp"

namespace md {

enum class RunType { Energy, Minimize, Dynamics };

struct Input {
  std::string title = "ecce-md";
  RunType runtype = RunType::Energy;
  System system;
  ForceOptions force;
  MinimizeOptions min;
  double timestep = 0.002;
  long steps = 1000, first_step = 0;
  long equilibration_steps = 0;    // before steps
  long production_start() const { return first_step + equilibration_steps; }
  double time_at(long step) const { return start_time + static_cast<double>(step - first_step) * timestep; }
  double temperature = -1;         // K; < 0: not given
  long push_steps = 10000;
  bool scattered = false;          // beads from scatter, over each other until pushed apart
  bool pushes() const { return scattered && push_steps > 0; }
  bool draw_velocities = false, minimize_first = false;
  std::vector<std::string> models;   // name and source
  double snapped = 0;              // nm, longest move that made rigid molecules exact
  EnsembleOptions ensemble;        // with the temperature above
  EnsembleOptions equilibration;   // as ensemble, but its own kind and tau
  uint64_t seed = 1;
  bool remove_momentum = true, print_forces = false;
  long restart_every = 0;
  long average_every = 1;          // steps
  long thermo_every = 100, trajectory_every = 100;
  int trajectory_decimals = 3;
  std::string trajectory, write_restart, read_restart;
  double start_time = 0;           // ps
  double exchanged = 0;            // kJ/mol, see Integrator
};

Input parse_input(std::istream& in);
Input parse_input_file(const std::string& path);

// Text with 17 digits: a run continued from it starts from the same bits.
void write_restart(std::ostream& os, const System& s, long step, double time, uint64_t seed, double exchanged);
void read_restart(std::istream& is, Input& in);

}  // namespace md
