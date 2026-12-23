#include "util/EventDispatcher.H"
#include "util/Event.H"
using namespace ecce;

#include "tdat/TAtm.H"
#include "viz/PlaceAtomsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

PlaceAtomsCmd::PlaceAtomsCmd(const string& name, Receiver *receiver,
                             const std::vector<std::array<double,3> >& xyz)
   : FragCloneCmd(name, receiver), p_xyz(xyz)
{
}

bool PlaceAtomsCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg->getFragment();
   if (!frag || frag->numAtoms() != p_xyz.size()) {
      setErrorMessage("the structure has changed meanwhile");
      return false;
   }
   cloneFragment(frag);
   for (size_t i = 0; i < p_xyz.size(); i++)
      frag->atomRef(i)->coordinates(p_xyz[i].data());
   frag->touchNumbers();
   sg->touchChemDisplay();
   EventDispatcher::getDispatcher().publish(Event("GeomChange"));
   return true;
}
