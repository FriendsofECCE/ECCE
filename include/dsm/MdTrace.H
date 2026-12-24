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
class PropTSVecTable;
class PropertyTask;

namespace MdTrace {

  /// The box of nine numbers (three vectors, Angstrom); 0 unless there are nine.
  LatticeDef* boxFromVectors(const std::vector<double>& v);

  /// Give the structure's own cell the nine numbers of one step (a cell
  /// optimisation: the frame belongs to that step's cell); false when the
  /// structure has no cell or there are not nine numbers.
  bool assignCell(Fragment* frag, const std::vector<double>& v);

  /// The nine numbers of the cell belonging to a frame: that step's, or the
  /// nearest stored one when there are fewer cells than frames.  False when
  /// there is none or it holds no volume.  The viewer and a copy that goes on
  /// from the frame both ask here, so they cannot differ.
  bool cellOfStep(PropTSVecTable* cells, int step, std::vector<double>& v);

  /// Put the structure in the cell of that frame, making one for a structure
  /// without; false when no cell belongs to the frame.
  bool putInCellOfStep(Fragment* frag, PropTSVecTable* cells, int step);

  /// The last frame's coordinates and its box, in a copy of the task's own
  /// structure; 0 when the task has no structure or no frame that fits it.
  /// The caller deletes it.
  Fragment* lastFrame(PropertyTask* task);
}

#endif
