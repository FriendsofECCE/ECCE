#include <cmath>

#include "dsm/MdTrace.H"
#include "dsm/PropertyTask.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PropTSVecTable.H"

namespace MdTrace {

LatticeDef* boxFromVectors(const std::vector<double>& v)
{
  if (v.size() != 9) return 0;
  LatticeDef* cell = new LatticeDef(1, 1, 1, 90, 90, 90);
  cell->assign(MPoint(v[0], v[1], v[2]), MPoint(v[3], v[4], v[5]),
               MPoint(v[6], v[7], v[8]));
  return cell;
}

bool assignCell(Fragment* frag, const std::vector<double>& v)
{
  LatticeDef* lattice = frag ? frag->getLattice() : 0;
  if (!lattice || v.size() != 9) return false;
  lattice->assign(MPoint(v[0], v[1], v[2]), MPoint(v[3], v[4], v[5]),
                  MPoint(v[6], v[7], v[8]));
  return true;
}

bool cellOfStep(PropTSVecTable* cells, int step, std::vector<double>& v)
{
  const int table = cells ? cells->nearestTable(step) : -1;
  if (table < 0) return false;
  const std::vector<double>& c = cells->values(table);
  if (c.size() != 9) return false;
  const double volume = c[0]*(c[4]*c[8] - c[5]*c[7]) - c[1]*(c[3]*c[8] - c[5]*c[6])
                      + c[2]*(c[3]*c[7] - c[4]*c[6]);
  if (!(std::fabs(volume) > 1e-6)) return false;
  v = c;
  return true;
}

bool putInCellOfStep(Fragment* frag, PropTSVecTable* cells, int step)
{
  std::vector<double> v;
  if (!frag || !cellOfStep(cells, step, v)) return false;
  if (!assignCell(frag, v)) frag->setLattice(boxFromVectors(v));
  return true;
}

Fragment* lastFrame(PropertyTask* task)
{
  Fragment* f = task ? task->fragment() : 0;
  if (!f) return 0;
  // No frame read: the input structure in the last box would be neither.
  if (!task->getFragmentStep(f, -1)) { delete f; return 0; }
  // The box of that frame.  While results are being stored there may be more
  // boxes than frames, and the last box is then a later one's.
  PropTSVecTable* frames = dynamic_cast<PropTSVecTable*>(task->getProperty("GEOMTRACE"));
  if (!frames && f->numBeads() > 0)
    frames = dynamic_cast<PropTSVecTable*>(task->getProperty("BEADTRACE"));
  PropTSVecTable* cells = dynamic_cast<PropTSVecTable*>(task->getProperty("LATTICEVEC"));
  if (!frames) frames = cells;
  std::vector<double> v;
  if (frames && cellOfStep(cells, frames->tables() - 1, v)) f->setLattice(boxFromVectors(v));
  return f;
}

}
