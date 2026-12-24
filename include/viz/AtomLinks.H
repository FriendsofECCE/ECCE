/**
 * @file
 *
 * The atoms a label or handle in the scene is attached to.
 *
 * Undo, Redo and the force field clean put a copy of the structure in place
 * of the one the label was made on, and a deletion shifts the numbers of the
 * atoms after it.  Neither a TAtm* nor an atom number alone survives both, so
 * the atoms are found again by TAtm::identity(), which a copy keeps.
 */
#ifndef __ATOMLINKS_HH
#define __ATOMLINKS_HH

#include <string>
#include <vector>

class SGFragment;
class TAtm;

class AtomLinks
{
   public:
      void set(const SGFragment *frag, const std::vector<TAtm*>& atoms);

      /**
       * Looks the atoms up in frag.  Atoms that are gone get number -1 and a
       * null pointer.
       * @return true if anything changed since the last look
       */
      bool find(const SGFragment *frag);

      bool complete() const;   ///< every atom was found
      void dropLost();         ///< forget the atoms that were not found

      bool empty() const { return p_links.empty(); }
      int index(size_t i) const { return p_links[i].index; }
      TAtm *atom(size_t i) const { return p_links[i].atom; }
      size_t size() const { return p_links.size(); }

   private:
      struct Link {
         unsigned long long identity;
         std::string symbol;
         int index;
         TAtm *atom;     // compared only: it may be freed
      };
      std::vector<Link> p_links;
      const SGFragment *p_frag = 0;
      int p_numAtoms = 0;
};

#endif
