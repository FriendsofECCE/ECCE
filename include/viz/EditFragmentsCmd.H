#ifndef EDITFRAGMENTSCMD_H
#define EDITFRAGMENTSCMD_H

#include <functional>

#include "viz/FragCloneCmd.H"

class Fragment;

/**
 * A change of the fragment definitions (tdat/Counterpoise.H) with undo.
 * The edit returns whether it changed anything; redo calls it again, so it
 * must not hold references to its caller.
 */
class EditFragmentsCmd : public FragCloneCmd
{
   public:
      EditFragmentsCmd(const string& name, Receiver *receiver,
                       const std::function<bool(Fragment&)>& edit);

      virtual bool execute();

   private:
      std::function<bool(Fragment&)> p_edit;
};

#endif
