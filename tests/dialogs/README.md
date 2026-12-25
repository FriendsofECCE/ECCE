# Code-registration dialog suite

The suite runs the real `scripts/codereg` dialogs under a headless display,
collects their fixed-choice controls, and runs each matching generator by its
shebang command. It never extracts accepted values from generator source.

For each choice it compares the deck and stderr bytes with the result for
`__ecce_probe__`. Identical bytes mean **UNMAPPED**, including defaults that
intentionally emit nothing. `cases.KNOWN_UNMAPPED` records those exceptions;
an unexpected unmapped choice or a stale exception fails the suite.

Every checkable `.edml` is covered, including retired generators and Vina.
GROMACS has no CalcEd InputGenerator/dialog-list pair; its task-generator
coverage remains in `parsers_ai_gromacs`. Numeric and free-text controls are
outside the mapping check. Generator capabilities absent from all dialog lists
cannot be discovered by this behavioral check.

## Running

```sh
srun -c 2 nice python3 tests/dialogs/run_tests.py
srun -c 2 nice python3 tests/dialogs/run_tests.py --code NWChem -v
srun -c 3 ctest --test-dir build-cmake -R '^dialogs$' --output-on-failure
```

`--dump CODE` prints choices and panel contexts. `--list` lists registered
pairs. `-v` records the context and activation settings for each probe.
Requires Python 3.6+, wxPython for dialog collection (tests only; ECCE does not need it), Perl for unported
scripts, broadwayd or Xvfb, and `build-cmake/ecce-docksplit` for Vina, and
`build-cmake/bin/ecce-dialog` (or `ECCE_DIALOG`) for dialogs that exist only as
.dlg (ECCE-PW). A code whose helper is missing is skipped with a note. No ECCE
services, chemistry executables, or C++ rebuild is needed if the helpers exist.
The dialogs are started without a session bus: over ssh GTK waits 25 s for a
desktop portal that cannot start.

## Context and fixtures

`inventory.py` records a panel's actual values alongside its choices. Theory
panels use the first declared runtype; runtype panels use each declared runtype.
A probe starts with those values and the owning panel's category/theory/runtype.
`probe.activate()` enables dependent controls: separate exchange/correlation,
solvation, TDDFT, auxiliary basis, smearing, Hubbard rows and MetaDyn SCF settings.
Each observation records these overrides. If a choice remains identical in all
contexts that offer it, it is unmapped; a generator failure for an offered
choice is a setup failure, never an unmapped verdict.

The minimal inputs come from `tests/parsers/fixtures/ai-*.json`, the shipped
`.edml` template, `tests/inputgen/title_test.py`, the MetaDyn byte-test seed and
`tests/dock/vina_boxmark_test.py`. QST and NEB contexts use their existing
multi-structure fixtures. Every generator invocation gets a fresh directory
inside `.test-cache` and removes it afterwards. Dialog and generator children
receive temporary `HOME` and `ECCE_REALUSERHOME` values so font preferences
cannot depend on the real home. Dictionary key order, filenames and
environment are identical for the value and sentinel. Debug logging and
`ECCEQM_EXTRA` are disabled because they would echo the input into stderr.

Two workers run independent keys. Sentinel results are reused only within a
key/context for the same generator and inputs. There is no persistent verdict
cache to go stale after a generator, template or dialog changes.

## Original-Perl proof and reproducers

```sh
srun -c 2 nice python3 tests/dialogs/probe.py --proof --output verdicts.json
srun -c 2 nice python3 tests/dialogs/probe.py --proof --code NWChem \
  --key ES.Theory.DFT.ExchangeFunctionals \
  --value 'Mod. Perdew-Wang 1991 (Gradient Corr.)' --output one-verdict.json
```

The proof uses the same collected choices, fixtures and contexts for both
implementations. `probe.PORTS` identifies each port commit; `git show
<commit>^:scripts/parsers/<generator>` supplies the original, including the
retired QE Perl helper. Unported scripts are compared against themselves and
labelled `unchanged Perl`. It compares **UNMAPPED verdicts**, not chemistry or
deck equality between languages. JSON records every verdict, context, activation
setting and disagreement. Empty selections, missing contexts, failed generators
and disagreements fail the proof. Neither mode writes git state.

The suite also retains dialog-construction, blank-choice, summary-key, restore,
resource-graph and static-lint checks. Those are independent of mapping probes.

The full `dialogs` run also executes six integrity controls from
`probe_test.py`: a real generator's keyword/default/typo, a stale allowlist,
stderr-only changes, fresh directories, generator failure, empty selection,
and a missing pre-port reference.
Run them alone with `srun -c 2 nice python3 tests/dialogs/probe_test.py -v`.
