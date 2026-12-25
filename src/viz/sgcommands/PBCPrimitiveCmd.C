#include <cstdio>
#include <map>

#include "util/Event.H"
#include "util/EventDispatcher.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "viz/PBCPrimitiveCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

PBCPrimitiveCmd::PBCPrimitiveCmd(const string& name, Receiver *receiver)
  : PBCCmd(name, receiver, 0)
{
}

int PBCPrimitiveCmd::count(SGFragment *frag)
{
   int n = 0;
   if (frag && frag->getLattice())
      for (int i = 0; i < (int)frag->numAtoms(); i++) n += !frag->atomRef(i)->isNub();
   return n;
}

primitivecell::Result PBCPrimitiveCmd::search(SGFragment *frag)
{
   if (count(frag) == 0) return primitivecell::Result();
   double cell[3][3];
   int rep[3];
   LatticeDef *lattice = frag->getLattice();
   lattice->getReplicationFactors(rep[0], rep[1], rep[2]);
   vector<MPoint> *vecs = lattice->toVectors();
   for (int i = 0; i < 3; i++) {
      cell[i][0] = rep[i] * (*vecs)[i].x();
      cell[i][1] = rep[i] * (*vecs)[i].y();
      cell[i][2] = rep[i] * (*vecs)[i].z();
   }
   delete vecs;

   std::vector<primitivecell::Atom> atoms;
   std::vector<int> index;
   std::map<const TAtm*, int> number;
   for (int i = 0; i < (int)frag->numAtoms(); i++) {
      TAtm *t = frag->atomRef(i);
      if (t->isNub()) continue;
      primitivecell::Atom a;
      // Beads share one symbol and differ in their type.
      char occupancy[32];
      snprintf(occupancy, sizeof occupancy, " %.3f", t->occupancy());
      a.kind = t->atomicSymbol() + (t->bead() ? string(" ") + t->atomType() : string()) + occupancy;
      for (int k = 0; k < 3; k++) a.xyz[k] = t->coordinates()[k];
      a.group = -1;
      number[t] = (int)atoms.size();
      atoms.push_back(a);
      index.push_back(i);
   }
   for (size_t s = 0; s < atoms.size(); s++) {
      if (atoms[s].group >= 0) continue;
      std::vector<int> open(1, (int)s);
      atoms[s].group = (int)s;
      while (!open.empty()) {
         const TAtm *t = frag->atomRef(index[open.back()]);
         open.pop_back();
         for (TBond *b : t->bondList()) {
            const auto other = number.find(b->atom1() == t ? b->atom2() : b->atom1());
            if (other == number.end() || atoms[other->second].group >= 0) continue;
            atoms[other->second].group = (int)s;
            open.push_back(other->second);
         }
      }
   }
   primitivecell::Result r = primitivecell::find(cell, atoms);
   for (int& i : r.kept) i = index[i];
   return r;
}

bool PBCPrimitiveCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg->getFragment();
   const primitivecell::Result r = search(frag);
   if (!r.smaller) {
      setErrorMessage("This is already the smallest cell.");
      return false;
   }
   cloneFragment(frag);
   const size_t residues = frag->numResidues();

   std::vector<bool> gone(frag->numAtoms(), true);
   for (size_t i = 0; i < r.kept.size(); i++) {
      gone[r.kept[i]] = false;
      frag->atomRef(r.kept[i])->coordinates(r.xyz[i][0], r.xyz[i][1], r.xyz[i][2]);
   }
   frag->m_atomHighLight.clear();
   frag->m_bondHighLight.clear();
   // Without bonds first: a bond cut by the deletion would leave a nub.
   frag->deleteAllBonds();
   sg->cleanAtomDeletes();
   frag->deleteSelectedAtoms(gone);
   frag->m_atomHighLight.clear();
   frag->m_bondHighLight.clear();

   MPoint a, b, c;
   a.xyz(r.cell[0]);
   b.xyz(r.cell[1]);
   c.xyz(r.cell[2]);
   LatticeDef *lattice = frag->getLattice();
   lattice->assign(a, b, c);
   lattice->setReplicationFactors(1, 1, 1);
   // The group's operations are written for the cell it came from: with its
   // name kept, an edit of a length would bend the new cell back to 90 degrees.
   frag->pointGroup("P1");
   frag->addCovalentBonds();
   frag->touchNumbers();

   sg->touchChemDisplay();
   sg->touchLattice();
   ecce::EventDispatcher& ed = ecce::EventDispatcher::getDispatcher();
   ed.publish(ecce::Event("SelectionChanged"));
   ed.publish(ecce::Event("GeomChange"));
   if (residues != frag->numResidues()) ed.publish(ecce::Event("ResidueChange"));
   return true;
}
