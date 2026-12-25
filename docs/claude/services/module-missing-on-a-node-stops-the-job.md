---
type: pitfall
title: "A module missing on a node: noted when it fails, the job stops only if the program is not found"
area: services
paths: ["scripts/gensub", "include/comm/JobFailureReason.H", "src/comm/commxt/JobStore.C", "tests/launch/module_missing_test.py", "tests/jobstore/testJobFailureReason.C", "tests/parsers/gensub_parity_test.py"]
---
`module load` can fail with status 0 (old Tcl modules, some Lmod set-ups), and
can print on stderr although it worked. `ecce_module` in the job script
(`MODULE_CHECK` in gensub) therefore looks at `LOADEDMODULES` first, then the
status and whether stderr names the module. It never stops the job: a later
set-up line may load a second choice. `ecce_module_check` stands after set-up
and environment, just before the code's section, and stops only when the
registered program is not there: status 251, log lines added to the output,
`exit 0` like a normal end, so the monitor sends the files and the state.

- No check when a custom `<Code>Command` or `_loophole` runs something else
  than the registered program, or loads modules itself.
- Set-up lines are rewritten (`module load` to `ecce_module load`) only without
  quotes, substitutions or here-documents: that text may be for another shell,
  which lacks the function.
- The function calls `"module"` in quotes so that `addModulePrologue` does not
  take that line for the first use; the prologue goes before the function.
- `ecce-check.sh` (the input check on the login node) keeps plain `module load`.
- The parity test removes these lines before it compares with the Perl goldens.

`JobFailureReason::extractReason`: the script's stop line comes first. Without
it, an unknown module is the reason only together with "not found" (also in
different files), after the code's own output and before stderr is read for a
loose "ERROR", which the Tcl modules print. Only the last ECCE log block of an
output counts, as a rerun may append. The two line texts are shared between
gensub and the header: change them together.
