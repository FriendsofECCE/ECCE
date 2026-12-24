#include <algorithm>
#include <cmath>
#include <memory>

#include "util/EventDispatcher.H"
#include "util/Event.H"
using namespace ecce;

#include "tdat/Residue.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "tdat/WaterShell.H"
#include "viz/WaterShellCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

WaterShellCmd::WaterShellCmd(const string& name, Receiver *receiver, int ion,
                             int waters, double distance)
   : FragCloneCmd(name, receiver), p_ion(ion), p_waters(waters),
     p_distance(distance), p_tight(false)
{
}

bool WaterShellCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg->getFragment();
   if (!frag || p_ion < 0 || p_ion >= (int)frag->numAtoms()) {
      setErrorMessage("select the ion first");
      return false;
   }
   vector<string> symbols;
   vector<watershell::Vec> xyz;
   for (size_t i = 0; i < frag->numAtoms(); i++) {
      const double *c = frag->atomRef(i)->coordinates();
      symbols.push_back(frag->atomRef(i)->atomicSymbol());
      xyz.push_back(watershell::Vec{{c[0], c[1], c[2]}});
   }
   vector<std::pair<int,int> > pairs;
   std::unique_ptr<vector<TBond*> > bonds(frag->bonds());
   for (TBond *b : *bonds)
      pairs.push_back(std::make_pair(b->atom1()->index(), b->atom2()->index()));
   const vector<watershell::Water> waters = watershell::complete(symbols, xyz,
         p_ion, watershell::donors(symbols, xyz, pairs, p_ion), p_waters,
         p_distance, p_tight);
   if (waters.empty()) return false;

   cloneFragment(frag);
   TAtm *ion = frag->atomRef(p_ion);

   //  A water takes the place of the open bond of the ion nearest to it.
   vector<int> nubs, filled;
   for (const auto& p : pairs) {
      const int other = p.first == p_ion ? p.second : p.second == p_ion ? p.first : -1;
      if (other >= 0 && symbols[other] == "Nub") nubs.push_back(other);
   }
   for (const watershell::Water& w : waters) {
      double nearest = 1.e300;
      int which = -1;
      for (int i : nubs) {
         double d = 0;
         for (int k = 0; k < 3; k++) d += pow(w.o[k] - xyz[i][k], 2);
         if (d < nearest) { nearest = d; which = i; }
      }
      if (which < 0) break;
      filled.push_back(which);
      nubs.erase(std::find(nubs.begin(), nubs.end(), which));
   }
   std::sort(filled.rbegin(), filled.rend());
   for (int i : filled) frag->deleteAtom(i);

   int number = 0;
   for (size_t i = 0; i < frag->numResidues(); i++)
      number = std::max(number, frag->residue(i)->number());
   for (const watershell::Water& w : waters) {
      const int first = (int)frag->numAtoms();
      frag->addAtom("O", w.o.data());
      frag->addAtom("H", w.h1.data());
      frag->addAtom("H", w.h2.data());
      frag->addBond(first, first + 1, 1.0);
      frag->addBond(first, first + 2, 1.0);
      frag->addBond(ion->index(), first, 1.0);
      //  Atoms without a residue are dropped from a PDB file that has them.
      //  Residue numbers may be 0 or negative.
      if (frag->numResidues() > 0) {
         Residue *r = new Residue("HOH ", ++number);
         frag->addResidue(r);
         const char *names[] = {"OW", "HW1", "HW2"};
         for (int k = 0; k < 3; k++) {
            frag->atomRef(first + k)->atomResidue(r);
            frag->atomRef(first + k)->atomName(names[k]);
         }
         r->firstAtomPtr(frag->atomRef(first));
      }
   }
   frag->m_atomHighLight.assign(1, ion->index());
   frag->m_bondHighLight.clear();
   frag->touchNumbers();
   sg->touchChemDisplay();
   EventDispatcher::getDispatcher().publish(Event("GeomChange"));
   return true;
}
