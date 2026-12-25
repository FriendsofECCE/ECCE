#ifndef MDENERGY_HH
#define MDENERGY_HH

#include <cstdint>
#include <string>
#include <vector>

/**
 *  The energy file of a GROMACS run (.edr, format versions 1 to 5, single or
 *  double precision), and the averages gmx energy gives of it.
 */
struct MdEnergyTerm
{
  std::string name;
  std::string unit;
};

struct MdEnergyFrame
{
  double time = 0;                      // ps
  int64_t step = 0;
  int64_t nsteps = 0;                   // steps since the frame before
  int64_t nsum = 0;                     // energies summed since then; 0 or 1: none
  std::vector<double> value, sum, var;  // of the chosen terms; var: sum of squared deviations
};

struct MdEnergies
{
  int version = 0;
  bool doublePrecision = false;
  std::vector<MdEnergyTerm> terms;      // all terms of the file
  std::vector<MdEnergyFrame> frames;    // empty if no term was chosen
  std::string note;                     // set if the file ends early
};

struct MdEnergyStats
{
  double average = 0;
  double rmsd = 0;
  double drift = 0;                     // of the straight line, start to end
  double error = -1;                    // of the average, from 5 blocks; < 0: too few points
  int64_t points = 0;
  bool exact = false;                   // from the sums over the steps between the frames
};

/**
 *  Reads the terms and, of the terms in picks (from 0), the frames with
 *  from <= time <= to.  A file that ends inside a frame, or is damaged, gives
 *  the frames before that place and a note.
 */
bool readEnergies(const std::string& path, const std::vector<size_t>& picks,
                  double from, double to, MdEnergies& out, std::string& error);

/** The statistics of the k-th chosen term. */
MdEnergyStats energyStats(const MdEnergies& e, size_t k);

#endif
