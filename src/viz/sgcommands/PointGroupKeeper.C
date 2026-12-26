#include <algorithm>
#include <cmath>

#include "util/Command.H"
#include "util/CommandManager.H"
#include "util/EcceException.H"
#include "util/Event.H"
#include "util/EventDispatcher.H"

#include "tdat/Fragment.H"
#include "tdat/SymmetryOps.H"
#include "tdat/TAtm.H"

#include "viz/AssignSymmetryCmd.H"
#include "viz/CleanSymmetryCmd.H"
#include "viz/FindIrreduceFragCmd.H"
#include "viz/FindSymmetryCmd.H"
#include "viz/GenerateFragCmd.H"
#include "viz/GenerateGhostsCmd.H"
#include "viz/PointGroupKeeper.H"
#include "viz/RemoveGhostsCmd.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"

// The commands that work with the group: what they leave is what is meant.
static bool ownsGroup(const Command *cmd)
{
   return dynamic_cast<const AssignSymmetryCmd*>(cmd) ||
          dynamic_cast<const CleanSymmetryCmd*>(cmd) ||
          dynamic_cast<const FindIrreduceFragCmd*>(cmd) ||
          dynamic_cast<const FindSymmetryCmd*>(cmd) ||
          dynamic_cast<const GenerateFragCmd*>(cmd) ||
          dynamic_cast<const GenerateGhostsCmd*>(cmd) ||
          dynamic_cast<const RemoveGhostsCmd*>(cmd);
}


PointGroupKeeper::Before PointGroupKeeper::look(const SGFragment& frag)
{
   Before b;
   b.group = {frag.pointGroup(), frag.useSymmetry()};
   b.empty = frag.numAtoms() == 0;
   if (b.group.name != "C1") {
      for (size_t i = 0; i < frag.numAtoms(); i++) {
         const TAtm *atom = frag.atomRef(i);
         const std::string symbol = atom->atomicSymbol();
         if (symbol == "Nub") continue;
         b.symbols.push_back(symbol);
         b.xyz.insert(b.xyz.end(), atom->coordinates(), atom->coordinates() + 3);
      }
   }
   return b;
}


// The same elements in the same order at the same distances: the molecule was
// at most moved or turned as a whole.
bool PointGroupKeeper::sameShape(const Before& a, const Before& b)
{
   if (a.symbols != b.symbols) return false;
   if (a.xyz == b.xyz) return true;
   const double tolerance = 1.e-4;
   // Distances to a few hundred atoms fix the place of all others.
   const size_t n = a.symbols.size(), refs = std::min<size_t>(n, 500);
   auto distance = [](const std::vector<double>& x, size_t i, size_t j) {
      return std::hypot(x[3*i] - x[3*j], x[3*i+1] - x[3*j+1],
                        x[3*i+2] - x[3*j+2]);
   };
   for (size_t i = 0; i < refs; i++)
      for (size_t j = i + 1; j < n; j++)
         if (std::fabs(distance(a.xyz, i, j) - distance(b.xyz, i, j)) > tolerance)
            return false;
   return true;
}


// Whether the structure was only the symmetry-unique part of a molecule (Find
// Irreducible).  An edit of that part is meant for all its images, and with C1
// the rest of the molecule would be lost.
bool PointGroupKeeper::isSymmetryUnique(const Before& before)
{
   if (!before.group.use) return false;
   try {
      Fragment part;
      for (size_t i = 0; i < before.symbols.size(); i++)
         part.addAtom(before.symbols[i], &before.xyz[3*i]);
      part.pointGroup(before.group.name);
      Fragment full(part);
      if (!full.generateFullMolecule() || full.numAtoms() <= part.numAtoms())
         return false;
      // A whole molecule that is not in the standard orientation gets images
      // too, but has the group by itself.
      return SymmetryOps::find(part, 0.01) != before.group.name;
   } catch (EcceException&) {
      return false;
   }
}


void PointGroupKeeper::set(const Group& group, SGContainer& sg)
{
   SGFragment *frag = sg.getFragment();
   const bool shown = frag->pointGroup() == group.name;
   frag->pointGroup(group.name);
   frag->useSymmetry(group.use);
   // The event of the command itself came before the group was right.
   if (!shown) ecce::EventDispatcher::getDispatcher().publish(ecce::Event("GeomChange"));
}


void PointGroupKeeper::settle(const Before& before, SGContainer& sg)
{
   const SGFragment *frag = sg.getFragment();
   // A cell has a space group, which the Periodic Builder looks after.  A
   // structure put into an empty scene brings its own group.
   if (before.empty || frag->pointGroup() == "C1" || frag->getLattice()) return;
   if (before.group.name != "C1" &&
       (sameShape(before, look(*frag)) || isSymmetryUnique(before))) return;
   set({"C1", false}, sg);
}


bool PointGroupKeeper::execute(Command *cmd, SGContainer& sg)
{
   const Before before = look(*sg.getFragment());
   p_before[cmd] = before.group;
   const bool ret = cmd->execute();
   // Also after "false": a step of a drag moves atoms and is not undoable.
   if (!ownsGroup(cmd)) settle(before, sg);
   if (!ret) p_before.erase(cmd);
   return ret;
}


bool PointGroupKeeper::undo(CommandManager& cm, SGContainer& sg)
{
   const auto it = p_before.find(cm.undoCommand());
   const bool ret = cm.undo();
   if (ret && it != p_before.end() && !sg.getFragment()->getLattice())
      set(it->second, sg);
   return ret;
}


bool PointGroupKeeper::redo(CommandManager& cm, SGContainer& sg)
{
   const Command *cmd = cm.redoCommand();
   const Before before = look(*sg.getFragment());
   const bool ret = cm.redo();
   if (ret && !ownsGroup(cmd)) settle(before, sg);
   return ret;
}


void PointGroupKeeper::begin(SGContainer& sg)
{
   p_begun = look(*sg.getFragment());
}


void PointGroupKeeper::end(SGContainer& sg)
{
   settle(p_begun, sg);
}
