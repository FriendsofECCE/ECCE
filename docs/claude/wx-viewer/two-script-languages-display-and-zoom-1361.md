---
type: pitfall
title: "ECCE_BUILDER_SCRIPT and ECCE_VIEWER_SCENE are two languages: `display` differs between them and `zoom F` is inverted (#1361)"
area: wx-viewer
paths: [src/apps/builder/BuilderScript.C, src/apps/builder/DisplayPanel.C, src/apps/builder/Builder.C, tests/apps/builder_overlay_test.py]
issues: [1304, 1361, 1357, 1432]
---
The Builder script (`ECCE_BUILDER_SCRIPT`, `BuilderScript.C`) and the scene
script (`ECCE_VIEWER_SCENE`, run from `Builder.C`, display commands in
`DisplayPanel.C`) share a look but not a command set. Before #1432 `display`
existed only in the scene script; a Builder-script `display residuelabels
on` was logged `ECCE_BUILDER_SCRIPT: <line>: unknown command` and skipped,
and the run went on (#1357: before and after pictures were byte-identical).
The Builder script now passes `display <form>` to `DisplayPanel::script`
(the panel's forms: style, colours, labels, `polyhedra`, `reset`) and has
its own `display info`, printed to the log; the scene script's extra forms
(`display open`, `display info <name>` written to a file) are not in it.
`zoom F` also differs: `F > 1` zooms out in the Builder script, in in the
scene script.

`runScript` in `tests/apps/builder_overlay_test.py` now raises on any
unknown-command line, naming it and the language; `allowUnknown=True` is for
a test that sends a bad line on purpose. Pick the language first, then the
command.

Since #1304 a command only one script knows is handed over by the other
(`runSceneCommand`, `runTabCommand` in `BuilderScript.C`). Who knows what is
`src/apps/builder/ScriptCommands.inc`, written from the sources by
`tests/tools/script_commands_test.py --write`: run it after adding a command,
or the test `tools_script_commands` fails and the other script does not find
it. Eleven names mean different things in the two (`measure` counts atoms from
1 or from 0, `zoom` is inverted, ...): the list in `docs/AGENTS.md` names them.
