/**
 * @file
 * Turns the cell shown into the smallest one of the crystal (#1523).
 */
#ifndef PBCPRIMITIVECMD_HH
#define PBCPRIMITIVECMD_HH

#include <string>
#include <vector>

#include "tdat/PrimitiveCell.H"
#include "viz/PBCCmd.H"

class PBCPrimitiveCmd : public PBCCmd
{
   public:
      PBCPrimitiveCmd(const string& name, Receiver *receiver);

      // The number of real atoms in the cell shown; 0 without a cell.
      static int count(SGFragment *frag);
      // The replicates shown are part of the cell searched.  kept holds
      // indices of the fragment's atoms.
      static primitivecell::Result search(SGFragment *frag);

      virtual bool execute();
      virtual bool shouldAutoReplicate() const { return false; }
      virtual bool shouldAutoReplicateOnUndo() const { return false; }
};

#endif
