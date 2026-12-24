/**
 * @file
 *
 * See AtomLinks.H.
 */
#include "tdat/TAtm.H"
#include "viz/AtomLinks.H"
#include "viz/SGFragment.H"

void AtomLinks::set(const SGFragment *frag, const std::vector<TAtm*>& atoms)
{
   p_links.clear();
   p_frag = frag;
   p_numAtoms = frag ? (int)frag->numAtoms() : 0;
   for (TAtm *a : atoms)
      p_links.push_back({a->identity(), a->atomicSymbol(), a->index(), a});
}


bool AtomLinks::find(const SGFragment *frag)
{
   const int n = (int)frag->numAtoms();
   bool changed = frag != p_frag;
   size_t found = 0;
   std::vector<Link> now = p_links;
   for (Link& l : now) {
      const bool inPlace = l.index >= 0 && l.index < n &&
                           frag->atomRef(l.index)->identity() == l.identity;
      if (!inPlace) {
         l.index = -1;
         for (int i = 0; i < n && l.index < 0; i++)
            if (frag->atomRef(i)->identity() == l.identity) l.index = i;
      }
      l.atom = l.index < 0 ? 0 : frag->atomRef(l.index);
      if (l.atom) found++;
   }

   //  All atoms new but the same elements in the same places: the structure
   //  was read again (another frame or file), not edited.
   if (found == 0 && n == p_numAtoms) {
      bool same = true;
      for (const Link& l : p_links)
         same = same && l.index >= 0 && l.index < n &&
                frag->atomRef(l.index)->atomicSymbol() == l.symbol;
      if (same) {
         now = p_links;
         for (Link& l : now) {
            l.atom = frag->atomRef(l.index);
            l.identity = l.atom->identity();
         }
      }
   }

   for (size_t i = 0; i < now.size(); i++)
      if (now[i].index != p_links[i].index || now[i].atom != p_links[i].atom)
         changed = true;
   p_links = now;
   p_frag = frag;
   p_numAtoms = n;
   return changed;
}


bool AtomLinks::complete() const
{
   for (const Link& l : p_links)
      if (!l.atom) return false;
   return true;
}


void AtomLinks::dropLost()
{
   std::vector<Link> kept;
   for (const Link& l : p_links)
      if (l.atom) kept.push_back(l);
   p_links = kept;
}
