---
type: pitfall
title: "Yes at a tool's save question is not a save: if nothing was stored the tool must veto its close, or Quit loses the edit (#1291)"
area: services
paths: ["src/apps/builder/Builder.C", "src/apps/calced/CalcEd.C", "src/wxgui/mdtools/MDEdBase.C", "src/apps/mdprepare/MDPrep.C", "tests/apps/close_keeps_edits_test.py", "tests/apps/small_wm.py"]
issues: [1291]
---
`CalcMgr::finishQuit` closes every tool through `InProcessTools::closeAll` and
stops at the first veto. A save asked for there can still end without storing
anything: Save As dismissed, Cancel at the editor's question about an input
file edited by hand, a refused or failed save. Treat that as Cancel (unless the
close is forced). `Builder::doSave()` and `doSaveAs()` return false then;
`CalcEd::doSave()` leaves the edit status MODIFIED; the MD editors throw.

`small_wm.py` gives a test display a window manager: a close box and Alt+F4
that send WM_DELETE_WINDOW, real clicks through XTEST. The `answer` hook
command cannot say Yes (it ends the dialog with OK, which the save questions
take as No); click the button instead.

Test: `apps_close_keeps_edits`.
