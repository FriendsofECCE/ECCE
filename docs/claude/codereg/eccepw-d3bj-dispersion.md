---
type: map
title: "ECCE-PW D3(BJ): one library with ECCE-QM, cutoffs of Quantum ESPRESSO, where it is wired"
area: codereg
section: "ECCE-PW"
paths: ["src/pw/dispersion.cpp", "src/pw/scf.cpp", "src/pw/forces.cpp", "src/pw/stress.cpp", "src/qm/d3/d3_core.cpp", "src/qm/d3/d3.cmake", "scripts/codereg/eccepwtheory.dlg", "scripts/parsers/ai.eccepw", "scripts/parsers/eccepw.desc", "tests/pw/dispersion_test.cpp", "tests/pw/d3bj_qe.txt"]
issues: [1032]
---
- **One implementation**: target `ecce_d3` (`src/qm/d3`), included by the CMake
  files of both programs. The folder holds only `d3_core.hpp`: with `src/qm` itself
  on the include path of ecce-pw, `scf.hpp` or `input.hpp` could be those of ECCE-QM.
- **No lattice = no cutoff** (ECCE-QM); with a lattice 94.87 bohr for pairs and 40 bohr
  for coordination numbers, as pw.x. The sum ends sharply there, so the stress differs from
  the slope of the energy by about 0.01 kbar.
- The energy is fixed per geometry (`PlaneWaveSystem`, like the Ewald energy) and must also
  be in the Harris-Foulkes energy, `ScfResult::harris`.
- **Comparing with pw.x**: `dftd3_version = 4` and `dftd3_threebody = .false.`; the
  three-body term is on by default there. pw.x prints the D3 stress as "DFT-D".
- The dialog has the words of the Quantum ESPRESSO editor under the same key
  (`ES.Theory.PW.Dispersion`), so the choice is kept when the code changes. D2 and
  zero damping are refused by `ai.eccepw`, not replaced.
- Changing the functional to LDA sets None in the dialog (`onedit`); the generator, the
  Input Checker and the program refuse the pair as well.
