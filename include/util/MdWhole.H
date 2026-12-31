#ifndef MDWHOLE__H
#define MDWHOLE__H

#include <string>
#include <utility>
#include <vector>

#include "util/MdTrajectory.H"

/**
 * Molecules made whole across the periodic box, and what is read from them.
 * The bonds come from the run's topology, so no GROMACS is needed.  No wx.
 */
struct MdWholeAtoms
{
   struct Atom { int index = 0, molecule = 0; double mass = 0; };
   struct Pulled { int group = 0, index = 0, molecule = 0; double mass = 0; };
   int natoms = 0;                            ///< atoms in the trajectory
   std::vector<Atom> atoms;                   ///< the chosen ones, in order
   std::vector<std::pair<int, int>> steps;    ///< bonds, each from a placed atom to a new one
   std::vector<Pulled> pulled;                ///< the two groups a pull or an umbrella holds apart
};

/** The lines "natoms N", "atom INDEX MOLECULE MASS" "bond I J" and
    "pull GROUP INDEX MOLECULE MASS" (GROUP 1 or 2), atoms counted from 1.  The bonds are those of every atom of the molecules
    chosen: a group's atoms may be joined through atoms outside it. */
bool readWholeAtoms(const std::string& path, MdWholeAtoms& atoms, std::string& error);

/** Writes the chosen atoms of every frame as a .trr: molecules whole along
    their bonds, up to 64 of them put next to each other in the first frame (the two
    pull groups at the distance GROMACS holds them, below half the box), and each followed through the box from there. */
bool writeWhole(const MdSource& traj, const MdWholeAtoms& atoms, bool firstOnly,
                const std::string& out, int& frames, std::string& error);

struct GyrationResult
{
   std::vector<double> time;    ///< ps
   std::vector<double> value;   ///< 4 per frame, nm: Rg, and about x, y and z
};

/** Mass-weighted radius of gyration of the chosen atoms, placed as writeWhole does. */
bool gyration(const MdSource& traj, const MdWholeAtoms& atoms, double from, double to,
              GyrationResult& out, std::string& error);

struct ChainResult
{
   std::vector<double> time;    ///< ps
   std::vector<double> value;   ///< 4 per frame, over the chains: mean Rg, mean Ree, mean Rg^2, mean Ree^2 (nm, nm^2)
   int chains = 0;              ///< molecules with two or more of the chosen atoms
   int single = 0;              ///< molecules with one, left out
};

/** Size of each chain, a molecule's chosen atoms: mass-weighted radius of gyration and
    the distance from its first chosen atom to its last.  A molecule is made whole along its
    bonds, or, if none are given, from each chosen atom to the next (a bead chain). */
bool chainSizes(const MdSource& traj, const MdWholeAtoms& atoms, double from, double to,
                ChainResult& out, std::string& error);

/** The times (ps) of the frames that have positions. */
bool frameTimes(const MdSource& traj, std::vector<double>& times, std::string& error);

struct GroAtom { int residue = 0; std::string resname, name; };

/** The lines "RESIDUE RESNAME NAME", one per atom of the run. */
bool readGroAtoms(const std::string& path, std::vector<GroAtom>& atoms, std::string& error);

/** Writes frames, numbered as frameTimes counts them, as .gro files: the whole
    system as the trajectory has it, velocities only if the trajectory has them. */
bool writeGroFrames(const MdSource& traj, const std::vector<GroAtom>& atoms,
                    const std::vector<std::pair<int, std::string>>& picks,
                    std::string& error);

#endif
