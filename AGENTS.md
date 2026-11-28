# ECCE — orientation for an AI assistant working in this repo

This file is a signpost, not a manual. Three places hold what you need, and
each is kept current; read the relevant one before changing code.

| Read | For |
| --- | --- |
| `CLAUDE.md` | The project map and the standing rules: where things live, what the release lines are, how work is branched, what must never be published, which conventions are settled. Start here. |
| `docs/AGENTS.md` | How to DRIVE ECCE: the commands, the script hooks every GUI action has, the options, the file formats, the test-harness entry points. This is the file to update, in the same commit, whenever you add a command, option, panel or feature. |
| `docs/claude/` | One Markdown file per hard-won fact, in an Open Knowledge Format bundle with an `index.md` per area. Most entries describe SILENT failures that cannot be found by reading the code. **Before changing a file, run `grep -rl '<file or directory name>' docs/claude` and read the hits.** |

## Two rules that are not negotiable here

1. **A test that cannot fail is worse than no test.** This project has been
   bitten repeatedly by steps that report success having checked nothing: a
   `ctest -R` pattern matching no test (#1301), a harness reporting PASS on
   an empty run (#1309), an offload job reporting PASS when its command
   failed (#1347), a GUI test passing without ever opening the window it
   names (#1350), and a pocket highlight that passed its check while drawing
   nothing on screen (#1320). Before claiming a check passes, show it can
   fail.
2. **Evidence, not assertion.** A claim of PASS with no command and no
   literal output is not accepted here, in a report or a commit message.

## Running the program

`ecce` starts it; everything in the GUI also has a script hook so a test can
drive it (see `docs/AGENTS.md`). Never run ECCE against the real `$HOME`:
the user's data lives in `~/.ECCE-local`. Tests isolate state, ports and
services through `tests/apps/isolate.py`; a hand-rolled environment cannot
start a tool.

## Builds

Build directory is `build-cmake` (`cmake -G Ninja -DCMAKE_CXX_COMPILER_LAUNCHER=ccache ..`,
then `ninja`). Long builds and suites belong on another machine:
`tools/offload/run-offload.sh --host <host> <pushed ref> <command>` — read
its README first, and note that it fetches from GitHub, so push before you
run and check the ref it prints matches your commit.
