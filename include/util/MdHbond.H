#ifndef MDHBOND__H
#define MDHBOND__H

#include <string>
#include <vector>

#include "util/MdTrajectory.H"

/**
 * Hydrogen bonds of a trajectory: the number per frame, the donor-hydrogen-
 * acceptor pairs with their occupancy, and the lifetime.  The criterion is that
 * of gmx hbond (2024 and later): donor-acceptor distance and the angle
 * hydrogen-donor-acceptor, both to the nearest periodic image.  No wx.
 */

/// Bits of "side": in the first group, in the second.  A bond joins the two
/// groups in either direction; one group with itself has both bits set.
enum { HBOND_FIRST = 1, HBOND_SECOND = 2 };

struct HbondDonor
{
   int atom = 0;                 ///< index in the frame, from 0
   int side = 0;
   std::vector<int> hydrogens;   ///< bonded to it
};

struct HbondAcceptor
{
   int atom = 0;
   int side = 0;
};

struct HbondSites
{
   int natoms = 0;               ///< of a whole frame
   std::vector<HbondDonor> donors;
   std::vector<HbondAcceptor> acceptors;
};

struct HbondOptions
{
   double distance = 0.35;       ///< nm, donor to acceptor, at most
   double angle = 30;            ///< degrees, hydrogen-donor-acceptor, at most
   double from = 1, to = 0;      ///< ps; from > to means every frame
   bool periodic = true;
   size_t top = 100;             ///< pairs returned, the most frequent
   //  Memory limits.  More pairs than maxPairs: the trajectory is read again
   //  for the rest, so the table stays exact.  More bonds than maxSamples: the
   //  correlation is taken over an even share of the hydrogens.
   size_t maxPairs = 2000000;
   size_t maxSamples = 8000000;
};

struct HbondPair
{
   int donor = 0, hydrogen = 0, acceptor = 0;   ///< atoms, from 0
   int frames = 0;                              ///< in which it is present
   double distance = 0, angle = 0;              ///< mean over those frames
};

struct HbondResult
{
   enum Lifetime { NONE, VALUE, SHORTER, LONGER };

   std::vector<double> time;     ///< ps
   std::vector<int> count;       ///< bonds in that frame
   std::vector<HbondPair> pairs; ///< by falling occupancy, at most "top"
   long long totalPairs = 0;     ///< different pairs seen
   int passes = 0;               ///< times the trajectory was read

   //  Intermittent correlation C(t) = <h(0)h(t)>/<h(0)>: the share of the bonds
   //  present at one time that are present a time t later, broken in between or
   //  not.  The lifetime is where it falls to 1/e.
   std::vector<double> lag;      ///< ps
   std::vector<double> correlation;
   Lifetime state = NONE;        ///< SHORTER, LONGER: than "lifetime"
   double lifetime = 0;          ///< ps
   bool evenFrames = true;       ///< false: no correlation without even spacing
   int stride = 1;               ///< one in "stride" hydrogens in the correlation
};

bool hydrogenBonds(const MdSource& traj, const HbondSites& sites,
                   const HbondOptions& options, HbondResult& out,
                   std::string& error);

/** Lines "atoms N", "donor side atom hydrogen...", "acceptor side atom". */
bool readHbondSites(const std::string& path, HbondSites& sites, std::string& error);

#endif
