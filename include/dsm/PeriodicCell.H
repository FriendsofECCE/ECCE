/** The cell, the atoms and one kind of stored charges of a calculation (#704). */
#ifndef PERIODICCELL_HH
#define PERIODICCELL_HH

#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "dsm/IPropCalculation.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/PropVector.H"
#include "tdat/TAtm.H"
#include "util/PeriodicParts.H"

namespace periodicparts {

/** Throws std::runtime_error, with the reason, when something is not stored. */
inline Cell storedCell(IPropCalculation *calc, const std::string& key)
{
  std::unique_ptr<Fragment> frag(calc->fragment());
  LatticeDef *lattice = frag ? frag->getLattice() : 0;
  if (!lattice) throw std::runtime_error("a calculation has no unit cell");
  PropVector *q = dynamic_cast<PropVector*>(calc->getProperty(key.c_str()));
  if (!q || q->rows() != (int)frag->numAtoms()) throw std::runtime_error("no " + key + " charges for every atom are stored in both calculations");
  Cell out;
  std::unique_ptr<std::vector<MPoint>> axes(lattice->toVectors());
  for (int i = 0; i < 3; i++) out.rows[i] = {{(*axes)[i].x(), (*axes)[i].y(), (*axes)[i].z()}};
  for (int i = 0; i < q->rows(); i++) {
    const TAtm *atom = frag->atomRef(i);
    const double *x = atom->coordinates();
    const std::string label = atom->siteLabel();
    out.atoms.push_back(Atom{atom->atomicSymbol(), label.empty() ? atom->atomicSymbol() + std::to_string(i + 1) : label,
                             {{x[0], x[1], x[2]}}, q->value(i)});
  }
  return out;
}

}
#endif
