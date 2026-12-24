/**
 * @file
 * The last frame of a stored molecular dynamics trajectory with its box
 * (#1193).  Any code that stores GEOMTRACE and LATTICEVEC frames (GROMACS,
 * LAMMPS, ...) gives the same; no code is named here.  No wx.
 */
#ifndef MDTRACE_HH
#define MDTRACE_HH

#include <vector>

class Fragment;
class LatticeDef;
class PropertyTask;

namespace MdTrace {

  /// The box of nine numbers (three vectors, Angstrom); 0 unless there are nine.
  LatticeDef* boxFromVectors(const std::vector<double>& v);

  /// Give the structure's own cell the nine numbers of one step (a cell
  /// optimisation: the frame belongs to that step's cell); false when the
  /// structure has no cell or there are not nine numbers.
  bool assignCell(Fragment* frag, const std::vector<double>& v);

  /// The box of the last stored frame; 0 when the task stores none.
  LatticeDef* lastBox(PropertyTask* task);

  /// The last frame's coordinates and its box, in a copy of the task's own
  /// structure; 0 when the task has no structure or no frame that fits it.
  /// The caller deletes it.
  Fragment* lastFrame(PropertyTask* task);
}

#endif
