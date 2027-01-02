---
type: pitfall
title: "A drag in one tree off local disk moves by a checked copy (moveByCopy); removeFromTree says yes for a node it does not find"
area: services
paths: [src/apps/organizer/CalcMgr.C, src/wxgui/wxtools/WxResourceTreeCtrl.C, tests/apps/organizer_drag_move_test.py]
issues: [700]
---
`CalcMgr::dropOnNode` (the drop; `dropInTree` is only its hit test) used to
turn a drag-move into a copy whenever the source was not `file:`, so on a
central data server or an SSH folder the original stayed. It now calls
`moveByCopy`: the #700 refusal, `Resource::copy` (a clash gets a unique
name, as in a paste), a read-back of the copy (exists, same content type),
and only then `removeFromTree`. `removeFromTree` returns true when the node
is not in the tree, without deleting anything, so `moveByCopy` asks the
store afterwards and removes the original itself if it is still there.
Local drags still use `Resource::move` (a rename). Hook:
`server drop move|copy SOURCE FOLDER`; the drop's dialogs are the hook's text
under ECCE_TEST_ORGANIZER. `apps_organizer_drag_move` runs it on the run's
data server (the session's http tree, as a -remote client has it) and on
Local data; SSH folders are not in that test.
