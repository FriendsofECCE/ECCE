---
type: pitfall
title: "Selecting a wxListCtrl row from code sends ITEM_SELECTED; on Windows a handler that selects again never ends"
area: wx-viewer
paths: ["src/apps/builder/Builder.C", "src/apps/builder/ContextPanel.C", "tests/windows/organizer-probe.ps1"]
issues: [528]
---
`Builder::setContext` selects its row in the Context list, which calls
`OnContextListClick`, which calls `setContext`. It ended only because the
calculation was already in view. Since an empty view reads its calculation at
every request (#528), nothing stopped it: on Windows the event comes again for
a selection made inside the handler, and the stack (2 MB there) ran out while a
view was painted. The exit code is 0xC000041D (an exception in a window
callback); the first exception, 0xC00000FD (stack overflow), is seen only by a
debugger. A handler must ignore a row that is already in view.
