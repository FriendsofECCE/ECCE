// The plain-text output of ecce-pw.
#pragma once
#include <iosfwd>

#include "forces.hpp"
#include "input.hpp"

namespace pw {

void writeHead(std::ostream& os, const Input& in, const PlaneWaveSystem& system, int threads);
void writeIterationHead(std::ostream& os);
void writeIteration(std::ostream& os, const Iteration& i);
void writeResult(std::ostream& os, const PlaneWaveSystem& system, const ScfResult& r);

// The block from "Forces" to "End of forces" is for programs to read.
void writeForces(std::ostream& os, const PlaneWaveSystem& system, const Forces& f);

// The band structure and its gap.  The block from "Band structure" to "End of
// band structure" is for programs to read; docs/pw/README.md describes it.
void writePath(std::ostream& os, const Input& in, const PlaneWaveSystem& system, const ScfResult& scf, const BandPath& path);

}  // namespace pw
