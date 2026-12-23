---
type: rule
title: "Start programs with Spawn, a list of arguments and no shell"
area: services
paths: ["include/util/Spawn.H", "src/util/genutil/Spawn.C", "tests/spawn/spawn.C", "tests/spawn/shell_calls_test.py"]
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
- `run` handles no window events while it waits; a long run needs `wxExecute`
  with a `wxProcess`, or a thread.
- `Ecce::readCommand`/`runCommand` still take a command line. A `quote()` that
  *drops* quotes (`QsarWindow.C`) changes the name it passes. `'...'` around a
  word is no quoting on Windows.
- A line that must go to a shell: put text into it with `Spawn::shellWord`.
- `spawn_shell_calls` fails on a `system()`/`popen()` that is not in its list.
