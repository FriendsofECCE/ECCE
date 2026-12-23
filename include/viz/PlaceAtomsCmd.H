#ifndef PLACEATOMSCMD_H
#define PLACEATOMSCMD_H

#include <array>
#include <string>
#include <vector>

#include "viz/FragCloneCmd.H"

/**
 * Gives every atom of the structure a new position, as one step for undo:
 * the rotamer chosen in Build > Rotamers (#643).
 */
class PlaceAtomsCmd : public FragCloneCmd
{
   public:
      PlaceAtomsCmd(const string& name, Receiver *receiver,
                    const std::vector<std::array<double,3> >& xyz);
      virtual bool execute();

   protected:
      std::vector<std::array<double,3> > p_xyz;
};

#endif
