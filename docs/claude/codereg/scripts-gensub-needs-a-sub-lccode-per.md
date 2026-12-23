---
type: checklist
title: "`scripts/gensub` needs the job step of each code: `<lccode>_job.py` in its pack"
area: codereg
section: "Added from integrating MOPAC (issue #86) — the second code through"
paths: ["scripts/gensub", "src/comm/commtools/CodePrograms.C", "tests/parsers/gensub_code_step_test.py"]
issues: [86, 1171]
---
**`scripts/gensub` needs the job step of each code**, or the job cannot be
launched. The older codes have a method there; a new code brings the step as a file: `parsers/<lccode without ->_job.py`, imported from the layered
parsers path. It defines `job(gensub)`, returning the sh text built with
gensub's own `pathVar` (which quotes the registered path), `userCmd` and `t`,
and optionally `NORMAL_END` (a line printed only on success) and
`NOT_CONVERGED` (a tuple of lines, or of (line, context, family)); a marker holding `"`, `$`, a backquote, a
backslash or a newline is refused, because it goes into the job script. Write
the program variable quoted (`"$lmp"`). A built-in code cannot be replaced
this way. Test: `gensub_code_step`.

Register Machines and the first-start registration take the program names of
a code from its `.edml`: `<ProgramNames>` (space-separated on one line, best
first; only letters, digits and `._+-`), `<ProgramSignature>` (text found in
the program file), `<ProgramVersion>` (the option that prints the version;
run by "Add code..." only when the signature matched), `<ProgramExample>` (paths, best first) and
`<ProgramCommand>` (the command shown, never run; keep it in step with the
code's sub in gensub). Hints: `<ProgramEnvironmentExample>` and
`<ProgramCommandExample>`, without the "e.g. ". `<ProgramTest>` names a stored example calculation as the Organizer's tree has it (`Examples/Getting_Started/ammonia`; Register Machines' "Test job" copies and launches it; without it the button is grey). `<ProgramRows>` names the rows
of the Codes page only some codes have (`pseudodir`, `gpuprog`, `gpumodules`).
Without `<ProgramNames>`, or for a code no descriptor registers, none of the
other keys is read and the lower-case code name is looked for. Still in C++:
the archived Gaussians, ORCA's companion file and note, the Windows example
paths of ORCA and MOPAC. Test: `machregister_program_texts` compares the files
with `tests/machregister/program_texts.json`.
