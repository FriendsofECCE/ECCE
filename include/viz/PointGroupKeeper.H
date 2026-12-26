#ifndef  POINTGROUPKEEPER_HH
#define  POINTGROUPKEEPER_HH

#include <map>
#include <string>
#include <vector>

class Command;
class CommandManager;
class SGContainer;
class SGFragment;

/**
 * Keeps the point group stored with the structure true to the structure.
 * Fragment::pointGroup() is a stored string: only the symmetry commands work
 * it out, and the calculation is expanded with it.  Whoever runs, undoes or
 * redoes a command does it through this class, so an edit that breaks the
 * symmetry leaves C1, and Undo and Redo bring the group back.
 */
class PointGroupKeeper
{
   public:
      /** Runs the command and settles the group; returns what it returned. */
      bool execute(Command *cmd, SGContainer& sg);
      bool undo(CommandManager& cm, SGContainer& sg);
      bool redo(CommandManager& cm, SGContainer& sg);

      /** For changes that no command makes, as the atom and bond draggers do:
          note the structure before them and settle the group after them. */
      void begin(SGContainer& sg);
      void end(SGContainer& sg);

   private:
      struct Group {
         std::string name;
         bool use;
      };
      struct Before {
         Group group;
         bool empty;
         // Filled only for a group other than C1; bond stubs are left out.
         std::vector<std::string> symbols;
         std::vector<double> xyz;
      };

      static Before look(const SGFragment& frag);
      static void settle(const Before& before, SGContainer& sg);
      static bool sameShape(const Before& a, const Before& b);
      static bool isSymmetryUnique(const Before& before);
      static void set(const Group& group, SGContainer& sg);

      std::map<const Command*, Group> p_before;
      Before p_begun;
};

#endif
