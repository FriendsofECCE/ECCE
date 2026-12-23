#ifndef PBCSITESCMD_H
#define PBCSITESCMD_H

#include <string>
#include <vector>

#include "tdat/SiteOps.H"
#include "viz/PBCCmd.H"

/**
 * One site operation of the Periodic Builder (#699): atoms given another
 * element, taken out or added, as the panel chose them with tdat/SiteOps.
 * The replicated structure is the structure it works on: its cell becomes
 * the cell.  Undo restores the whole structure and cell.
 */
class PBCSitesCmd : public PBCCmd
{
   public:
      PBCSitesCmd(const string& name, Receiver *receiver);

      std::vector<int> change;              // atoms that become `element`
      std::string element;
      std::string history;                  // one line for the structure's site history
      std::vector<int> remove;
      std::vector<std::vector<siteops::Atom> > add;   // one entry per group

      // The structure as SiteOps takes it, with the replicated cell and the
      // van der Waals radii; false without atoms or a cell.
      static bool gather(SGFragment *frag, std::vector<siteops::Atom>& atoms,
                         double cell[3][3]);

      virtual bool execute();
      virtual bool shouldAutoReplicate() const { return false; }
      virtual bool shouldAutoReplicateOnUndo() const { return false; }
};

// Selects atoms by index (SelectCmd takes numbers or residue names).
class SelectSitesCmd : public Command
{
   public:
      SelectSitesCmd(Receiver *receiver, const std::vector<int>& atoms)
        : Command("Select sites", receiver), p_new(atoms) {}
      bool execute() override;
      void undo() override;
      bool changesStructure() const override { return false; }

   protected:
      void init() override {}

   private:
      std::vector<int> p_new, p_atoms, p_bonds;
};

#endif
