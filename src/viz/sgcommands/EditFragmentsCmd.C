#include "util/Event.H"
#include "util/EventDispatcher.H"
  using namespace ecce;

#include "viz/EditFragmentsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

EditFragmentsCmd::EditFragmentsCmd(const string& name, Receiver *receiver,
                                   const std::function<bool(Fragment&)>& edit)
  : FragCloneCmd(name, receiver), p_edit(edit)
{
}

bool EditFragmentsCmd::execute()
{
  SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());
  SGFragment *frag = sg ? sg->getFragment() : 0;
  if (!frag) return false;
  cloneFragment(frag);
  if (!p_edit(*frag)) return false;
  EventDispatcher::getDispatcher().publish(Event("GeomChange"));
  return true;
}
