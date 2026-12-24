/**
 * @file
 *
 *
 */
#include <iostream>
  using namespace std;

#include "util/EventDispatcher.H"
#include "util/Event.H"
   using namespace ecce;

#include "viz/MeasureBaseCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

MeasureBaseCmd::MeasureBaseCmd(const string& name, Receiver * receiver)
    : Command(name, receiver)
{
   p_addIndex = -1;
}



/**
 * Destructor.
 */
MeasureBaseCmd::~MeasureBaseCmd()
{

}


void MeasureBaseCmd::undo()
{
   if (p_addIndex >= 0) {
     SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
     int numChildren = sg->getTopLabel()->getNumChildren();
     if (p_addIndex < numChildren) {
        sg->getTopLabel()->removeChild(p_addIndex);
     }
   }
}


const std::vector<int>& MeasureBaseCmd::atomsToMeasure(const SGFragment *frag)
{
   bool usable = !p_atoms.empty();
   for (int at : p_atoms)
      if (at >= (int)frag->numAtoms()) usable = false;
   if (!usable) p_atoms = frag->m_atomHighLight;
   return p_atoms;
}
