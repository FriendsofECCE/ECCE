#ifndef PBCCMD_H
#define PBCCMD_H


#include "viz/FragCloneCmd.H"

#include <vector>
  using std::vector;

class SGFragment; 

/**
 * Abstract subclass for PBC related commands.
 * Not sure if it will be needed but may be useful to help manage
 * the special problem between the base fragment and the fragment that is being 
 * rendered
 */
class PBCCmd : public FragCloneCmd
{
   public:
      PBCCmd(const string& name, Receiver * receiver, SGFragment *base);
      ~PBCCmd();

      virtual void cloneFragment(SGFragment *frag);
      virtual void undo();
      virtual bool shouldAutoReplicate() const;
      virtual bool shouldAutoReplicateOnUndo() const;

      /** The command runs on the plain cell of a view of na x nb x nc cells:
       *  undo shows that view again, with shownPick selected.  cellPick is
       *  the same selection in the plain cell, for redo. */
      void setView(int na, int nb, int nc, const std::vector<int>& shownPick,
                   const std::vector<int>& cellPick);
      bool hasView() const { return p_hasView; }
      const std::vector<int>& cellPick() const { return p_cellPick; }

   private:
      bool p_undoIsCell;   // p_undoFrag holds one cell, whatever its factors say
      bool p_hasView;
      int p_view[3];
      std::vector<int> p_shownPick;
      std::vector<int> p_cellPick;
};
#endif
