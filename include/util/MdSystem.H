#ifndef MDSYSTEM__H
#define MDSYSTEM__H

#include <string>

#include "util/MdTopology.H"
#include "util/MdTrajectory.H"

/**
 * What a code tells the shared analyses about its run, in a small text file
 * that the code's own script writes (see docs/claude/codereg/
 * how-a-code-offers-its-trajectory-to-the-md-analyses-1484.md):
 *
 *   ecce-mdsystem 1
 *   units physical | reduced
 *   length f / velocity f / time f    factors to nm, nm/ps, ps
 *   step f                            ps per step of the trajectory
 *   temperature T                     of the thermostat; none at constant energy
 *   atom id type element mass molecule-number molecule-name     (in order of id)
 *
 * Reduced units have the factors 1 and stay reduced: k_B is 1 and nothing is
 * in nm, ps or K.  No wx.
 */
struct MdSystem
{
   MdTopology top;
   MdSource source;         ///< order set where molecules are not in one piece
   double refT = 0;
   bool reduced = false;
};

bool readMdSystem(const std::string& path, const std::string& traj, MdSystem& system,
                  std::string& error);

#endif
