/**
 * @file
 *
 *
 */
#include <algorithm>
#include <string>
#include <iostream>
  using namespace std;

#include "util/EventDispatcher.H"
#include "util/Event.H"
using namespace ecce;

#include "viz/PBCCmd.H"
#include "tdat/LatticeDef.H"
#include "viz/SGFragment.H"
#include "viz/SGContainer.H"

PBCCmd::PBCCmd(const string& name, Receiver * receiver, SGFragment *baseFrag)
    : FragCloneCmd(name, receiver), p_undoIsCell(baseFrag != 0),
      p_hasView(false), p_view{1, 1, 1}
{
   // Not sure.... allow 0 to be passed in?
   if (baseFrag) cloneFragment(baseFrag);
}



/**
 * Destructor.
 */
PBCCmd::~PBCCmd()
{

}



void PBCCmd::cloneFragment(SGFragment *frag)
{
   restoreRedoState(frag);

   // Don't do undo stuff if we've already executed
   if (p_undoFrag == 0) {
      p_undoFrag = new SGFragment(*frag);
   }
}



/**
 * Undo the command.
 * Not sure if we'll need to override superclass or not....
 */
void PBCCmd::undo()
{
   //FragCloneCmd::undo();
   SGContainer *sg = dynamic_cast<SGContainer*>(getReceiver());

   //hack - should this be copied over in fragment?
   DisplayStyle ds = sg->getFragment()->getMainDisplayStyle();

   if (p_undoFrag != 0) {

      restoreFrag(new SGFragment(*p_undoFrag), ds);
      SGFragment *sgfrag = sg->getFragment();


      // "replicate" makes PBC read the restored lattice; a command that
      // added the lattice (Solvate on a molecule) restores none.
      string replicate;
      LatticeDef *lattice = sgfrag->getLattice();
      if (lattice) {
         int n[3] = {1, 1, 1};
         if (p_hasView) std::copy(p_view, p_view + 3, n);
         else lattice->getReplicationFactors(n[0], n[1], n[2]);
         const bool oneCell = p_undoIsCell || p_hasView;
         if (n[0]*n[1]*n[2] > 1 && (oneCell || shouldAutoReplicateOnUndo())) {
            // Listeners get one cell that says it is one cell, and the
            // number of cells to show in the event.
            if (!oneCell) sgfrag->resizeToUnitCell();
            lattice->setReplicationFactors(1, 1, 1);
            replicate = "replicate " + std::to_string(n[0]) + " " +
                        std::to_string(n[1]) + " " + std::to_string(n[2]);
         } else if (shouldAutoReplicateOnUndo()) {
            replicate = "replicate";
         }
      }

      // Choose only one event to avoid duplicate processing.
      // Hopefully tools that respond to Residue change also handle
      // the geomchange updates
      // Residues matter since we could have possibly removed the 
      // first add frag, resulting in no residues (blank slate)
      string ename = "GeomChange";
      if (sgfrag->numResidues() > 0) ename = "ResidueChange";

      EventDispatcher::getDispatcher().publish(Event(ename,replicate));


      if (replicate == "") {
        // only send this if its not a replicate because the knowledge
        // of a lattice chance was already processes if this was set.
        // The double processing actually incorrectly causes a restash
        // of base replicated fragments so bad bad bad
        EventDispatcher::getDispatcher().publish(Event("LatticeChange"));
      }

      // The atoms of the copies exist again only now.
      if (p_hasView) {
         sgfrag = sg->getFragment();
         sgfrag->m_atomHighLight.clear();
         for (int i : p_shownPick)
            if (i >= 0 && i < (int)sgfrag->numAtoms())
               sgfrag->m_atomHighLight.push_back(i);
      }
   }
}

void PBCCmd::setView(int na, int nb, int nc, const std::vector<int>& shownPick,
                     const std::vector<int>& cellPick)
{
   p_hasView = true;
   p_view[0] = na;
   p_view[1] = nb;
   p_view[2] = nc;
   p_shownPick = shownPick;
   p_cellPick = cellPick;
}

bool PBCCmd::shouldAutoReplicate() const
{
   return true;
}

bool PBCCmd::shouldAutoReplicateOnUndo() const
{
   return true;
}
