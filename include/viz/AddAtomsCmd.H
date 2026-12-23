#ifndef ADDATOMSCMD_H
#define ADDATOMSCMD_H

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "viz/FragCloneCmd.H"

/// Takes atoms out, moves the rest and adds new ones as one step of undo:
/// ligands or an ion placed by a search (#643).
class AddAtomsCmd : public FragCloneCmd
{
   public:
      struct Change {
         std::vector<int> remove;                       // before all else
         std::vector<std::array<double,3> > moved;      // of what is left
         std::vector<std::string> symbols;              // added after those
         std::vector<std::array<double,3> > added;
         std::vector<std::pair<int,int> > bonds;        // new bonds and
         std::vector<double> orders;                    //  their orders
         int ion = -1;                                  // its old bonds go
         int charge = 0;                                // of the whole
      };
      AddAtomsCmd(const string& name, Receiver *receiver, const Change& change);
      virtual bool execute();

   protected:
      Change p_change;
};

#endif
