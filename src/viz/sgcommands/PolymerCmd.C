#include <string>
  using namespace std;

#include "util/EventDispatcher.H"
#include "util/Event.H"
using namespace ecce;

#include "viz/PolymerCmd.H"
#include "viz/SGFragment.H"
#include "viz/SGContainer.H"

PolymerCmd::PolymerCmd(const string& name, Receiver *receiver,
                       const Fragment& made)
    : PBCCmd(name, receiver, 0), p_made(new SGFragment(made))
{
}

PolymerCmd::~PolymerCmd()
{
}

bool PolymerCmd::execute()
{
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
   SGFragment *frag = sg ? sg->getFragment() : 0;
   if (!frag) return false;
   const DisplayStyle ds = frag->getMainDisplayStyle();
   const bool residues = frag->numResidues() > 0;
   cloneFragment(frag);
   restoreFrag(p_made.get(), ds);   // puts a copy in the scene
   sg->getFragment()->touchNumbers();
   sg->touchChemDisplay();

   EventDispatcher& ed = EventDispatcher::getDispatcher();
   ed.publish(Event(residues ? "ResidueChange" : "GeomChange"));
   ed.publish(Event("LatticeChange"));
   return true;
}
