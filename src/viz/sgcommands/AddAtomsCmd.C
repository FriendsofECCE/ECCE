#include <algorithm>
#include <memory>

#include "util/Event.H"
#include "util/EventDispatcher.H"
using namespace ecce;

#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "viz/AddAtomsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

AddAtomsCmd::AddAtomsCmd(const string& name, Receiver *receiver, const Change& change)
   : FragCloneCmd(name, receiver), p_change(change)
{
}

bool AddAtomsCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg->getFragment();
   if (!frag || frag->numAtoms() != p_change.moved.size() + p_change.remove.size()) {
      setErrorMessage("the structure has changed meanwhile");
      return false;
   }
   cloneFragment(frag);
   vector<int> remove = p_change.remove;
   std::sort(remove.rbegin(), remove.rend());
   for (int i : remove) frag->deleteAtom(i);
   for (size_t i = 0; i < p_change.moved.size(); i++)
      frag->atomRef(i)->coordinates(p_change.moved[i].data());
   if (p_change.ion >= 0) {
      vector<std::pair<int,int> > old;
      std::unique_ptr<vector<TBond*> > bonds(frag->bonds());
      for (TBond *b : *bonds) {
         const int i = b->atom1()->index(), j = b->atom2()->index();
         if (i == p_change.ion || j == p_change.ion) old.push_back(std::make_pair(i, j));
      }
      for (const auto& b : old) frag->deleteBond(b.first, b.second);
   }

   const int first = (int)frag->numAtoms();
   for (size_t i = 0; i < p_change.added.size(); i++)
      frag->addAtom(p_change.symbols[i].c_str(), p_change.added[i].data());
   for (size_t i = 0; i < p_change.bonds.size(); i++)
      frag->addBond(p_change.bonds[i].first, p_change.bonds[i].second, p_change.orders[i]);
   //  Atoms without a residue are dropped from a PDB file that has them.
   int number = 0;
   for (size_t i = 0; i < frag->numResidues(); i++)
      number = std::max(number, frag->residue(i)->number());
   //  Residue numbers may be 0 or negative.
   if (frag->numResidues() > 0 && !p_change.added.empty()) {
      Residue *r = new Residue("LIG ", ++number);
      frag->addResidue(r);
      for (int i = first; i < (int)frag->numAtoms(); i++) frag->atomRef(i)->atomResidue(r);
      r->firstAtomPtr(frag->atomRef(first));
   }
   frag->charge(p_change.charge);
   frag->m_atomHighLight.clear();
   if (p_change.ion >= 0) frag->m_atomHighLight.assign(1, p_change.ion);
   frag->m_bondHighLight.clear();
   frag->touchNumbers();
   sg->touchChemDisplay();
   EventDispatcher::getDispatcher().publish(Event("GeomChange"));
   return true;
}
