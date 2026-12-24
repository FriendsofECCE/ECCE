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

LatticeDef* lastBox(PropertyTask* task)
{
  PropTSVecTable* cells =
      task ? dynamic_cast<PropTSVecTable*>(task->getProperty("LATTICEVEC")) : 0;
  if (!cells || cells->tables() < 1) return 0;
  return boxFromVectors(cells->values(cells->tables() - 1));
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
  const int count = cells ? cells->tables() : 0, shown = frames ? frames->tables() : 0;
  LatticeDef* box = count > shown && shown > 0 ? boxFromVectors(cells->values(shown - 1))
                                               : lastBox(task);
  if (box) f->setLattice(box);
  return f;
}

}
