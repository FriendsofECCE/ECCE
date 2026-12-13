---
type: pitfall
title: "m_atomHighLight is not what the view draws: every write to it must end in publishSelection() or selectCommand() (#1359)"
area: wx-viewer
paths: [include/wxviz/WxVizTool.H, src/wxviz/viztools/WxVizTool.C, src/wxviz/viewer/SGSelection.C, src/apps/builder/BuilderScript.C, src/apps/builder/EnsemblePropertyPanel.C, src/apps/builder/TrajectoryPanel.C, src/apps/builder/Builder.C, src/apps/builder/PBC.C, tests/apps/builder_selection_drawn_test.py]
issues: [1359, 1297, 1320]
---
The 3-D view draws the Open Inventor selection node (`SGSelection`), not
`Fragment::m_atomHighLight`. Delete, Copy, styles, the docking box and the
constraints panel act on `m_atomHighLight`. Code that writes the highlight
and then neither calls `setSelection(...)` nor publishes "SelectionChanged"
leaves a selection the user cannot see. Clearing it has the same problem: the
view keeps showing atoms that commands no longer act on.

The rule: after changing the highlight, call `WxVizTool::publishSelection()`.
To replace it with a new set, call `selectCommand(atoms, bonds)`. Builder and
every `VizPropertyPanel` are `WxVizTool`s. The event is process-wide, but each
Builder redraws only its own fragment's highlight, so a publish is idempotent
and harmless in other tabs.

Exempt: code inside a command run through `Builder::execute` without
`batch`. `execute` calls `setSelection` afterwards, and undo does the same.
Batch executes and direct `cmd->execute()` calls get no redraw. The trap is
using the highlight as a style command's argument and clearing it afterwards.
`showPocket`, `TrajectoryPanel::SetDisplayStyle` and
`createSolventSoluteStyles` all did that. The same goes for script hooks that
only write the highlight (`select`, `selectelem`, `addelem`, `selectnub`,
`selectatoms`, `selectoverlay`, `opdosselect`, `gtselect`).

The `vector<bool>` overload of `WxVizTool::setSelection` used to draw
nothing, because its merge into the node was commented out. It now goes
through the index form.

To check a path, use the Builder script `selection`, which prints `drawn=`
(`SGSelection::countSelectedAtoms`) beside `atoms=`. The two must agree.
`tests/apps/builder_selection_drawn_test.py` checks the script hooks, and
`vina_viewer_test.py` checks the Poses pocket view.
