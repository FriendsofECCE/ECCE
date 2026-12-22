// The plain-text output of ecce-pw.
#pragma once
#include <iosfwd>

#include "input.hpp"

namespace pw {

void writeHead(std::ostream& os, const Input& in, const PlaneWaveSystem& system, int threads);
void writeIterationHead(std::ostream& os);
void writeIteration(std::ostream& os, const Iteration& i);
void writeResult(std::ostream& os, const PlaneWaveSystem& system, const ScfResult& r);

}  // namespace pw
