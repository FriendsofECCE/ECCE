---
type: pitfall
title: "A move by copy (Cut+Paste, a drag off local disk) deletes the original only after checkedMoveCopy; removeFromTree says yes for a node it does not find"
area: services
paths: [src/apps/organizer/CalcMgr.C, src/wxgui/wxtools/WxResourceTreeCtrl.C, src/dsm/edsiimpl/TreeCopy.C, src/dsm/edsiimpl/FileEDSI.C, src/dsm/edsiimpl/Resource.C, tests/apps/organizer_drag_move_test.py, tests/apps/organizer_move_dataloss_test.py]
issues: [700]
---
`CalcMgr::dropOnNode` (the drop; `dropInTree` is only its hit test) calls
`moveByCopy` for a drag-move whose source is not `file:` (a central data
server, an SSH folder); local drags use `Resource::move` (a rename). Cut+Paste
(and Move to...) is a copy then a delete in every mode. Both go through
`checkedMoveCopy`: `Resource::copy` (a clash gets a unique name), then
`TreeCopy::compare` of the WHOLE copy against the original (every file and
folder, sizes), the content type, and `activeJobRefusal(res, what, true)`,
which reads each job's state from the store (a job may start during a long
copy). A failed copy removes only what it made (a free name, or the name the
clash gave); an incomplete copy is removed. An EDSI can report success on a
partial copy: SftpEDSI's `cp -R` script does not stop on an error, and
FileEDSI's copy used to miss read errors and listed an unreadable folder as
empty (both fixed there too). `removeFromTree` returns true when the node is
not in the tree, without deleting anything, so `moveByCopy` asks the store
afterwards. `Resource::remove` takes a failed delete as done only when
`exists()` is false WITH no message: SftpEDSI and FileEDSI answer false with a
message when they cannot tell. Success sends `notifyRename`, as a local move
does, so an open tool follows its calculation. `activeJobIn` has no quiet
depth limit: too deep counts as holding a job. Hooks: `server drop move|copy
SOURCE FOLDER`, `server paste cut FOLDER SOURCE`, `server deleteall URL...`;
env `ECCE_TEST_COPY_READ_FAIL`, `ECCE_TEST_RUNNING_AFTER_COPY`.
