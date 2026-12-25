---
type: rule
title: "Start programs with Spawn, a list of arguments and no shell"
area: services
paths: ["include/util/Spawn.H", "include/wxgui/ewxExecute.H", "src/util/genutil/Spawn.C", "tests/spawn/spawn.C", "tests/spawn/shell_calls_test.py", "tests/spawn/dialog_command.C", "src/dsm/xml/JCode.C"]
issues: [415]
---
`Spawn::run(argv, options)` waits; `Spawn::start(argv, options)` does not.
No shell, so names with a space, quote, `$` or `;` need no quoting.
Statuses are a shell's: 127 not started, 128 + signal, and -1 on a time-out.

- **Scripts:** `Spawn::script(path)` begins the list; on Windows it puts the
  interpreter first. For a program of ours use `Spawn::tool(name)`:
  `Ecce::ecceBinCommand` returns a *quoted* word when the path has a space,
  which is wrong as an argument.
- **stderr** goes to the terminal unless `err` says otherwise. Use
  `WITH_OUTPUT` for `2>&1`, `DISCARD` for `2>/dev/null`.
- **stdin** is this program's own unless `input`, `inputFile` or `noInput`.
- `run` handles no window events while it waits; a long run needs a thread, or
  `ewxExecute` (`include/wxgui/ewxExecute.H`): `wxExecute` with a `wxProcess`
  and a list of arguments. A line given to `wxExecute` is split by wx, and a
  `"` or (on Linux) a backslash in a name breaks it.
- `Ecce::readCommand`/`runCommand` take a command line and are left only where
  no file name of the user goes in. `'...'` is no quoting on Windows.
- Output is as the program wrote it: on Windows lines end in `\r\n`.
- An option whose value may begin with `-` (a column name): `--y=NAME`.
- The symmetry programs ("program < in > out"): `SymmetryOps::runHelper`.
- A line that must go to a shell: put text into it with `Spawn::shellWord`.
- **Keep a command as a list from where it is made to where it starts.** The
  Details dialogs' command was a line that one reader split at `"` only; when a
  word came in `'...'`, the Set-up tab showed the quotes and shifted arguments.
- `system("x &")` is 0 also when `x` is missing, and on Windows waits for `x`.
  `fork()` on Windows always fails, and `waitpid` then leaves the status at 0.
- `SFile` expands `$NAME` in a path: a folder with `$` in its name is not found.
  `SFile::create` therefore appends; truncating emptied existing files there.
- `spawn_shell_calls` fails on a `system()`, `popen()`, `readCommand`,
  `runCommand`, `wxExecute`, `fork()`, `exec` or `CreateProcess` that is not in
  its list. `spawn_dialog_command` tests the Details dialogs' command.
