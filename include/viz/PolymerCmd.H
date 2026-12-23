#ifndef POLYMERCMD_H
#define POLYMERCMD_H

#include <memory>

#include "viz/PBCCmd.H"

class Fragment;
class SGFragment;

/**
 * Puts a polymer crystal or oligomer (tdat/PolymerCrystal.H) in place of the
 * structure, with its cell or without one.  Undo restores what was there.
 */
class PolymerCmd : public PBCCmd
{
   public:
      PolymerCmd(const string& name, Receiver *receiver, const Fragment& made);
      virtual ~PolymerCmd();

      virtual bool execute();

      // The new cell is 1x1x1, and the old one may have been none.
      virtual bool shouldAutoReplicate() const { return false; }
      virtual bool shouldAutoReplicateOnUndo() const { return false; }

   private:
      std::unique_ptr<SGFragment> p_made;
};

#endif
