#ifndef MDRMSF__H
#define MDRMSF__H

#include <string>
#include <vector>

/**
 * Root-mean-square fluctuation of atoms about their average position, after a
 * mass-weighted least-squares fit of every frame on the starting structure
 * (the fit of gmx rms and gmx rmsf).  No wx.
 */
struct RmsfAtom
{
   int molecule = 0;   ///< index of its molecule; one molecule's atoms are consecutive
   int residue = 0;    ///< index of its residue; one residue's atoms are consecutive
   double mass = 0;    ///< u
   bool fit = false;   ///< used in the fit
   bool out = false;   ///< fluctuation wanted
};

struct RmsfResult
{
   std::vector<double> atom;     ///< nm, per "out" atom in order
   std::vector<double> residue;  ///< nm, per residue with "out" atoms in order
   int frames = 0;
   double from = 0, to = 0;      ///< ps, the frames used
   int jumps = 0;                ///< molecules returned after crossing the box edge
};

/**
 * Both files hold exactly the listed atoms, each molecule whole.  A molecule
 * that is put back at the other side of the box between two frames is followed
 * by the nearest-image step of its centre, so frames before "from" are read too.
 * A residue's value is the mass-weighted root mean square over its atoms, as
 * gmx rmsf -res gives.  from > to means every frame.
 */
bool rmsf(const std::string& reference, const std::string& traj,
          const std::vector<RmsfAtom>& atoms, double from, double to,
          RmsfResult& out, std::string& error);

/** Lines "molecule residue mass fit(0|1) out(0|1)", one per atom. */
bool readRmsfAtoms(const std::string& path, std::vector<RmsfAtom>& atoms,
                   std::string& error);

#endif
