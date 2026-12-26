// The input file of ecce-pw: keywords, and blocks that end with "end"
// (docs/pw/README.md).
#pragma once
#include <iosfwd>

#include "bandpath.hpp"
#include "dos.hpp"
#include "relax.hpp"
#include "vibration.hpp"

namespace pw {

struct Input {
  std::string title;
  std::string kpointText;        // as asked for, for the output
  Crystal crystal;
  ScfOptions scf;
  bool forces = false, stress = false;
  RelaxOptions relax;
  std::vector<PathCorner> path;  // empty = no band structure
  int pathBands = 0;             // 0 = four above half the electrons, or as many as the SCF has
  DosOptions dos;
  VibrationOptions vibrations;
};

// The folder part of a path with its slash, "" without one.  Not std::filesystem:
// Apple's library has none below macOS 10.15, and ECCE is built for 10.13 too.
std::string folderOf(const std::string& path);

// Pseudopotential files are looked for from folder when their path is relative.
Input parseInput(std::istream& is, const std::string& folder);

}  // namespace pw
