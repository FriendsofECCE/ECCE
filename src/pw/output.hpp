// The plain-text output of ecce-pw.
#pragma once
#include <iosfwd>

#include "forces.hpp"
#include "input.hpp"
#include "stress.hpp"

namespace pw {

void writeHead(std::ostream& os, const Input& in, const PlaneWaveSystem& system, int threads);
void writeIterationHead(std::ostream& os, bool spin);
void writeIteration(std::ostream& os, const Iteration& i);
void writeResult(std::ostream& os, const PlaneWaveSystem& system, const ScfResult& r);

// The block from "Forces" to "End of forces" is for programs to read.
void writeForces(std::ostream& os, const PlaneWaveSystem& system, const Forces& f);
// One block per step, from "Relaxation step" to "End of step", always of the same form.
void writeRelaxStep(std::ostream& os, const Input& in, const RelaxStep& s);
// False if the relaxed cell is doubtful; the output then has a WARNING.
bool writeRelaxEnd(std::ostream& os, const Input& in, const Relaxation& r);
// Likewise from "Stress" to "End of stress".
void writeStress(std::ostream& os, const Stress& s);

// The vibrations, from "Vibrations (cm-1)" to "End of vibrations" for programs to read.
void writeVibrationHead(std::ostream& os, const Input& in, const Forces& atRest);
void writeDisplacement(std::ostream& os, const PlaneWaveSystem& system, const Displacement& d);
void writeVibrations(std::ostream& os, const PlaneWaveSystem& system, const Vibrations& v);

// The band structure and its gap.  The block from "Band structure" to "End of
// band structure" is for programs to read; docs/pw/README.md describes it.
void writePath(std::ostream& os, const Input& in, const PlaneWaveSystem& system, const ScfResult& scf, const BandPath& path, int spin = 0);
// The density of states, from "Density of states" to "End of density of states" for programs to read.
void writeDos(std::ostream& os, const Input& in, const PlaneWaveSystem& system, const ScfResult& scf, const Dos& dos);

}  // namespace pw
