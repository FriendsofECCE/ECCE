// ecce-md input file.  Line oriented, case-insensitive keywords, '#' starts a
// comment.  Units: nm, ps, u, e, kJ/mol, K.  Keywords:
//   title <text>
//   runtype <energy|minimize|md>   default energy; md is NVE
//   box <a> [<b> <c>] | none       edges of a periodic orthorhombic box (default none)
//   cutoff <nm> | none             default 1.0 in a box, none without one
//   skin <nm>                      neighbour list beyond the cutoff (0.1)
//   lj_cutoff <shift|tail|cut>     default shift, see forces.hpp
//   mixing <lorentz-berthelot|geometric>   sigma of unlike pairs (epsilon is
//                                  the geometric mean in both)
//   ewald_accuracy <x>             default 1e-5, see ewald.hpp
//   timestep <ps> (0.002), steps <n> (1000)
//   temperature <K>                draw starting velocities
//   seed <n>                       default 1
//   remove_momentum <yes|no>       stop the centre of mass at the start (yes)
//   minimizer <fire|sd>, min_fmax <kJ/mol/nm> (10), min_steps <n> (5000),
//   min_move <nm> (0.01)
//   thermo_every <n> (100)         lines of the energy table
//   trajectory <file.gro>, trajectory_every <n> (100), trajectory_decimals <n> (3)
//   write_restart <file>           state after the last step
//   read_restart <file>            positions, velocities, box and step number;
//                                  the types come from the input
//   print_forces <yes|no>          forces of the final configuration (no)
//   types                          one line per type, then end
//     <name> <mass> <charge> <sigma> <epsilon>
//   pairs                          sigma and epsilon in place of the mixing rule
//     <name> <name> <sigma> <epsilon>
//   atoms                          one line per atom, then end
//     <type> <x> <y> <z> [<vx> <vy> <vz>]
#pragma once
#include <istream>
#include <string>
#include "forces.hpp"
#include "integrate.hpp"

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
  double temperature = -1;         // < 0: keep the velocities given
  uint64_t seed = 1;
  bool remove_momentum = true, print_forces = false;
  long thermo_every = 100, trajectory_every = 100;
  int trajectory_decimals = 3;
  std::string trajectory, write_restart, read_restart;
  double start_time = 0;           // ps
};

Input parse_input(std::istream& in);
Input parse_input_file(const std::string& path);

// Text with 17 digits: a run continued from it starts from the same bits.
void write_restart(std::ostream& os, const System& s, long step, double time);
void read_restart(std::istream& is, Input& in);

}  // namespace md
