// The input file of ecce-pw: keywords, and blocks that end with "end"
// (docs/pw/README.md).
#pragma once
#include <iosfwd>

#include "scf.hpp"

namespace pw {

struct Input {
  std::string title;
  std::string kpointText;        // as asked for, for the output
  Crystal crystal;
  ScfOptions scf;
};

// Pseudopotential files are looked for from folder when their path is relative.
Input parseInput(std::istream& is, const std::string& folder);

}  // namespace pw
