#ifndef REFINECMD_H
#define REFINECMD_H

#include <string>
#include <vector>

#include "viz/FragCloneCmd.H"

/**
 * Gives every atom the coordinates a quick optimisation found (the Builder's
 * Refine), as one step for undo.  xyz holds 3 numbers per atom, in the order
 * of the fragment.
 */
class RefineCmd : public FragCloneCmd
{
   public:
      RefineCmd(const string& name, Receiver *receiver,
                const std::vector<double>& xyz);
      virtual bool execute();

   protected:
      std::vector<double> p_xyz;
};

#endif
