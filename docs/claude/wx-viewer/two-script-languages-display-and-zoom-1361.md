---
type: pitfall
title: "ECCE_BUILDER_SCRIPT and ECCE_VIEWER_SCENE are two languages: `display` is scene-only and `zoom F` is inverted (#1361)"
area: wx-viewer
paths: [src/apps/builder/BuilderScript.C, src/apps/builder/DisplayPanel.C, src/apps/builder/Builder.C, tests/apps/builder_overlay_test.py]
issues: [1361, 1357]
---
The Builder script (`ECCE_BUILDER_SCRIPT`, `BuilderScript.C`) and the scene
script (`ECCE_VIEWER_SCENE`, run from `Builder.C`, display commands in
`DisplayPanel.C`) share a look but not a command set. `display residuelabels
on` exists only in the scene script; sent to the Builder script it is logged
`ECCE_BUILDER_SCRIPT: <line>: unknown command` and skipped, and the run goes
on (#1357: before and after pictures were byte-identical). `zoom F` also
differs: `F > 1` zooms out in the Builder script, in in the scene script.

`runScript` in `tests/apps/builder_overlay_test.py` now raises on any
unknown-command line, naming it and the language; `allowUnknown=True` is for
a test that sends a bad line on purpose. Pick the language first, then the
command.
