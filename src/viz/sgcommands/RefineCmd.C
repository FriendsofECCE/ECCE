#include "util/EventDispatcher.H"
#include "util/Event.H"
using namespace ecce;

#include "tdat/TAtm.H"
#include "viz/RefineCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

RefineCmd::RefineCmd(const string& name, Receiver *receiver,
                     const std::vector<double>& xyz)
   : FragCloneCmd(name, receiver), p_xyz(xyz)
{
}

//  Redo runs this again: the clone of the old structure is kept from the
//  first run, and the stored coordinates are set once more.
bool RefineCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg ? sg->getFragment() : 0;
   if (!frag || frag->numAtoms() * 3 != p_xyz.size()) {
      setErrorMessage("the structure has changed meanwhile");
      return false;
   }
   cloneFragment(frag);
   for (size_t i = 0; i < frag->numAtoms(); i++)
      frag->atomRef(i)->coordinates(&p_xyz[3 * i]);
   sg->fixAllNubs();
   frag->touchNumbers();
   sg->touchChemDisplay();
   EventDispatcher::getDispatcher().publish(Event("GeomChange"));
   return true;
}
