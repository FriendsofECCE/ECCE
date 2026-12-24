#ifndef MDTRAJECTORY__H
#define MDTRAJECTORY__H

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

/**
 * One frame of a trajectory: positions in nm, velocities in nm/ps,
 * time in ps, box vectors (rows) in nm.  No wx.
 */
struct MdFrame
{
   int natoms = 0;
   long step = 0;
   double time = 0;
   float box[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
   bool unwrapped = false; ///< x follows the atoms through the box: no nearest-image steps
   std::vector<int> image; ///< 3*natoms box lengths crossed so far, if the file says: x + image * box is the path
   double origin[3] = {0, 0, 0}; ///< corner of the box, nm
   std::vector<float> x;  ///< 3*natoms, empty if the frame has none
   std::vector<float> v;  ///< 3*natoms, empty if the frame has none
};

/**
 * Where the frames come from and what their numbers mean: a path alone for
 * the GROMACS formats, with the factors to nm, ps and nm/ps for a dump, whose
 * numbers are in the units of its run.  See MdSystem.H.
 */
struct MdSource
{
   MdSource(const std::string& p = "") : path(p) {}
   MdSource(const char *p) : path(p) {}
   std::string path;
   double length = 1, velocity = 1;
   double time = 1;         ///< of an ITEM: TIME
   double step = 1;         ///< ps per step, for a dump that has only the step
   std::vector<int> order;  ///< if any: the atom (in order of id) at each place
   double since = 0;        ///< ps, frames before it are passed over (an equilibration)
};

/**
 * Sequential reader for the .trr (positions and velocities, single or double
 * precision) and .xtc (compressed positions) files of mdrun, and for .gro text
 * with any number of frames (ecce-md), and for LAMMPS custom dumps (atoms
 * put in order of id, any order of columns, orthogonal and triclinic boxes).  The format is told from the start of
 * the file, not its name.
 */
class MdTrajectoryReader
{
   public:
      MdTrajectoryReader();
      ~MdTrajectoryReader();

      bool open(const MdSource& source, std::string& error);
      /** The next frame; false at the end of the file or on a damaged frame
          (error is empty at a clean end). */
      bool next(MdFrame& frame, std::string& error);
      bool isXtc() const { return p_xtc; }

   private:
      bool cutEnd(std::string& error, const char *what);
      bool nextMagic(int32_t& magic, std::string& error, bool& cut);
      bool nextAny(MdFrame& frame, std::string& error);
      bool nextTrr(MdFrame& frame, std::string& error);
      bool nextXtc(MdFrame& frame, std::string& error);
      bool nextGro(MdFrame& frame, std::string& error);
      bool nextDump(MdFrame& frame, std::string& error);

      MdSource p_source;
      FILE *p_file;
      bool p_xtc, p_gro, p_dump;
      long p_frames;
};

/** Set when a .xtc or .trr ended inside a frame after whole ones; empty if not. */
const std::string& trajectoryCutNote();
/** For tests: forget the note of an earlier file. */
void clearTrajectoryCutNote();

#endif
