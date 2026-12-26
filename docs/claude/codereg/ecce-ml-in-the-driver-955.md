---
type: map
title: "ECCE-ML: MACE without PyTorch inside ecce-mlp-driver; <BuiltInProgram when=...> for a code with ECCE's own or a registered program (#955)"
area: codereg
section: "Getting a calculation set up (the \"code registration\" system)"
paths: ["src/ml", "src/mlp/main.cpp", "src/tdat/resources/RefMachine.C", "src/comm/commxt/Launch.C", "scripts/gensub", "scripts/parsers/ai.mlp", "scripts/codereg/mlptheory.dlg", "scripts/codereg/mlptheory.py", "data/client/cap/MLP.edml", "tests/mlp/ecce_ml_job_test.py", "src/ml/tests/driver_test.py"]
issues: [955, 728]
---
- **One program, two evaluators.** `engine=ecce-ml` in line 1 of the deck makes
  `ecce-mlp-driver` read the published `.model` file and compute the network
  (`src/ml`); without it the driver starts the Python worker. The program
  `ecce-ml` is the same library for one structure.
- **The setting is `ES.Theory.MLP.Program`.** A stored model without this key is
  from before the choice and means `Python environment`: in the dialog
  (`default_if`), in `ai.mlp` and in Launch. A new default must keep that rule.
- **`<BuiltInProgram when="KEY=VALUE">program</BuiltInProgram>`** in the .edml:
  the code runs on localhost without registration (`RefMachine::bundledCode`)
  and can also run a registered program (`ownProgramWhen`), so Register Machines
  still lists it. VALUE is the text of the menu entry: change the entry, the
  .edml and `ai.mlp` together. The element must be on one line; RefMachine
  reads the file by lines.
- **On another machine** gensub takes the CONFIG line `ecce-mlp-driver:`, then
  `ECCE_MLP_DRIVER`, `$ECCE_HOME/bin` and PATH. The CONFIG line also makes the
  machine offer the code (`offersCode`).
- **The one-file source for clusters (`ecce-mlp-setup`) has no ECCE-ML** and says
  so when a deck asks for it.
- **`scripts/ecce-mlp` is inlined in the golden gensub answers**: an edit of it
  changes them.
- **A published name takes only the published file** (SHA-256 in `published.cpp`);
  a test with a small model gives its path, `model=/path/own.model`.
- **Model names and files** are in `src/ml/published.cpp` and, as a menu, in
  `mlptheory.dlg` and `.py`; the folders searched include the one of
  `ecce-mlp-setup` (`~/ecce-mlp/venv/cache/mace`).
- **Windows:** only `ml_*` tests run there; the tests in `tests/mlp` need the
  Python worker or sh.
- **The inner loops are compiled twice** (`kernels_body.inc`, by `kernels_base.cpp`
  and, on x86-64, `kernels_avx2.cpp` with AVX2 + FMA), chosen at run time as in
  `src/qm`. The AVX2 file must include no header with inline functions: the
  linker may keep the AVX2 copy for everybody, and an older processor crashes.
  `ECCE_ML_SIMD=base` takes the plain loops; `ml_*_base` tests them on any machine.
- **The evaluator trusts the model.** Every size and number is checked once, in
  `Model::check()` (`model.cpp`); a new field of the model needs its line there,
  and a new array in the evaluator its limit. Sizes read from the pickle go
  through `Node::integer(lo, hi)`, never a bare cast. `ml_damaged` makes the
  damaged copies; `damaged_test.py ... random N` is for a build with
  `-fsanitize=address,undefined`.
- **D3(BJ)** (`src/ml/dispersion.cpp`) is `src/qm/d3/d3_core`, shared with
  ECCE-QM and ECCE-PW: a change of the core needs `qm_d3`, `pw_dispersion` and
  `ml_dispersion`. The functional of each published model is in `published.cpp`;
  a new model needs its own, and none if its data contain dispersion.
  The cutoff is mace_mp's 40 bohr but smooth (`Lattice::switch_width`): with a
  sharp one the energy jumps when a shell of images crosses it.
- **NaN passes comparisons**: `fmax < limit` and `std::max` once reported
  "converged" for it. `mlp::checked()` wraps every potential of the driver.
