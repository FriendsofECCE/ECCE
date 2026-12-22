#ifndef MDRDF__H
#define MDRDF__H

#include <string>
#include <vector>

/**
 * Radial distribution function and density profile of a trajectory, without
 * GROMACS.  Every frame has its own box, so a box that changes at constant
 * pressure is right.  Atoms count from 0.  No wx.
 */

/// Two groups of atoms, or one with weights (a mass, or 1).
struct MdGroups
{
   int natoms = 0;
   std::vector<int> ref, sel;
   std::vector<double> weight;  ///< of sel, for the profile
};

struct RdfResult
{
   int frames = 0, stride = 1;
   double from = 0, to = 0;     ///< ps
   double rmax = 0;             ///< nm; at most half the shortest box edge
   std::vector<double> r, g;    ///< r at the centres of the bins, 0 first
   std::vector<double> cn;      ///< atoms of sel closer than r to one of ref
};

struct ProfileResult
{
   int frames = 0;
   double from = 0, to = 0;
   double length = 0;           ///< mean box edge, nm
   std::vector<double> density; ///< weight per nm^3 in each slice
   double boxVolume = 0;        ///< mean, nm^3
};

/** Lines "atoms N", "ref i j ...", "sel i j ..." and "weight i w" (an atom of sel). */
bool readMdGroups(const std::string& path, MdGroups& groups, std::string& error);

/** g(r) and cn(r) as gmx rdf gives them (atoms of one molecule count too).
    rmax 0 is half the shortest edge.  Over about 2e10 pairs only every n-th
    frame is used (stride). */
bool radialDistribution(const std::string& traj, const MdGroups& groups, double bin,
                        double rmax, double from, double to, RdfResult& out,
                        std::string& error);

/** Density along axis 0, 1 or 2 of a rectangular box, atoms folded into it. */
bool densityProfile(const std::string& traj, const MdGroups& groups, int axis,
                    int slices, double from, double to, ProfileResult& out,
                    std::string& error);

#endif
