#include <cctype>
#include <algorithm>
#include <map>

#include "util/Event.H"
#include "util/EventDispatcher.H"
#include "util/STLUtil.H"
#include "tdat/LatticeDef.H"
#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include "viz/PBCSitesCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

PBCSitesCmd::PBCSitesCmd(const string& name, Receiver *receiver)
  : PBCCmd(name, receiver, 0)
{
}

bool PBCSitesCmd::gather(SGFragment *frag, std::vector<siteops::Atom>& atoms,
                         double cell[3][3])
{
   atoms.clear();
   LatticeDef *lattice = frag ? frag->getLattice() : 0;
   if (!lattice || frag->numAtoms() == 0) return false;
   int rep[3];
   lattice->getReplicationFactors(rep[0], rep[1], rep[2]);
   vector<MPoint> *vecs = lattice->toVectors();
   for (int i = 0; i < 3; i++) {
      cell[i][0] = rep[i] * (*vecs)[i].x();
      cell[i][1] = rep[i] * (*vecs)[i].y();
      cell[i][2] = rep[i] * (*vecs)[i].z();
   }
   delete vecs;
   TPerTab tpt;
   std::map<string, double> radius;
   for (int i = 0; i < (int)frag->numAtoms(); i++) {
      const TAtm *t = frag->atomRef(i);
      siteops::Atom a;
      a.symbol = t->atomicSymbol();
      a.label = t->siteLabel().empty() ? STLUtil::trim(t->atomName()) : t->siteLabel();
      for (int k = 0; k < 3; k++) a.xyz[k] = t->coordinates()[k];
      if (!radius.count(a.symbol)) {
         const int z = tpt.atomicNumber(a.symbol);
         radius[a.symbol] = z > 0 && tpt.isValid(z) ? tpt.vwr(z) : 0;
      }
      a.radius = radius[a.symbol];
      atoms.push_back(a);
   }
   return true;
}

bool PBCSitesCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg->getFragment();
   std::vector<siteops::Atom> atoms;
   double cell[3][3];
   if (!gather(frag, atoms, cell)) {
      setErrorMessage("The site tools need a structure with a cell.");
      return false;
   }
   cloneFragment(frag);
   const size_t residues = frag->numResidues();

   // The label follows the element (Al1 becomes Ga1), so that Al1 names what
   // is still aluminium.
   TPerTab tpt;
   for (int i : change) {
      TAtm *t = frag->atomRef(i);
      const string was = t->atomicSymbol(), label = t->siteLabel().empty() ? STLUtil::trim(t->atomName()) : t->siteLabel();
      t->atomicNumber((short)tpt.atomicNumber(element));
      t->atomicSymbol(element);
      t->partialCharge(0.0);
      if (!label.empty() && label.compare(0, was.size(), was) == 0)
      {
         const string renamed = element + label.substr(was.size());
         t->atomName(renamed.c_str());
         t->siteLabel(renamed);
      }
   }

   for (const std::vector<siteops::Atom>& group : add) {
      Residue *res = 0;
      for (const siteops::Atom& a : group) {
         frag->addAtom(a.symbol, a.xyz);
         TAtm *t = frag->atomRef(frag->numAtoms() - 1);
         // Where atoms are drawn by residue every atom needs one.
         if (residues == 0) continue;
         if (!res) {
            int top = 0;
            for (size_t r = 0; r < frag->numResidues(); r++)
               top = std::max(top, frag->findResidue((int)r)->number());
            string name = a.symbol;
            for (char& c : name) c = toupper((unsigned char)c);
            res = new Residue(name.c_str(), top + 1);
            res->name(name.c_str());
            res->chain(' ');
            res->couplingInfo(Residue::MONOMER);
            res->firstAtomPtr(t);
            frag->addResidue(res);
         }
         t->atomResidue(frag->findResidue((int)frag->numResidues() - 1));
      }
   }

   if (!remove.empty()) {
      std::vector<bool> gone(frag->numAtoms(), false);
      for (int i : remove) gone[i] = true;
      frag->m_atomHighLight = remove;
      frag->m_bondHighLight.clear();
      frag->syncNubSelection(gone);
      sg->cleanAtomDeletes();
      const size_t kept = std::count(gone.begin(), gone.end(), false);
      frag->deleteSelectedAtoms(gone);
      // A removed site of a crystal is a vacancy: its neighbours get no open
      // bonds, which no calculation would accept and "fill" would leave.
      std::vector<bool> open(frag->numAtoms(), false);
      for (size_t i = kept; i < open.size(); i++)
         open[i] = frag->atomRef((int)i)->atomicSymbol() == "Nub";
      if (std::count(open.begin(), open.end(), true)) {
         sg->cleanAtomDeletes();
         frag->deleteSelectedAtoms(open);
      }
      sg->fixAllNubs();
   }
   frag->m_atomHighLight.clear();
   frag->m_bondHighLight.clear();

   LatticeDef *lattice = frag->getLattice();
   MPoint a, b, c;
   a.xyz(cell[0]);
   b.xyz(cell[1]);
   c.xyz(cell[2]);
   lattice->assign(a, b, c);
   lattice->setReplicationFactors(1, 1, 1);
   // Bonds that are there keep their order; only missing ones are added.
   if (!change.empty() || !add.empty()) frag->addCovalentBonds();
   if (!history.empty()) frag->addSiteHistory(history);
   frag->touchNumbers();

   sg->touchChemDisplay();
   sg->touchLattice();
   ecce::EventDispatcher& ed = ecce::EventDispatcher::getDispatcher();
   ed.publish(ecce::Event("SelectionChanged"));
   ed.publish(ecce::Event("GeomChange"));
   if (residues != frag->numResidues()) ed.publish(ecce::Event("ResidueChange"));
   return true;
}

bool SelectSitesCmd::execute()
{
   SGFragment *frag = dynamic_cast<SGContainer*>(getReceiver())->getFragment();
   if (!frag) return false;
   p_atoms = frag->m_atomHighLight;
   p_bonds = frag->m_bondHighLight;
   frag->m_atomHighLight = p_new;
   frag->m_bondHighLight.clear();
   ecce::EventDispatcher::getDispatcher().publish(ecce::Event("SelectionChanged"));
   return true;
}

void SelectSitesCmd::undo()
{
   SGFragment *frag = dynamic_cast<SGContainer*>(getReceiver())->getFragment();
   frag->m_atomHighLight = p_atoms;
   frag->m_bondHighLight = p_bonds;
   ecce::EventDispatcher::getDispatcher().publish(ecce::Event("SelectionChanged"));
}
