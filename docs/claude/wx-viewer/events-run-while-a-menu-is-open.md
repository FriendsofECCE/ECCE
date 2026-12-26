---
type: pitfall
title: "Events run while a menu is open: delete no item from its own signal, no window from a message"
area: wx-viewer
paths: ["src/wxgui/ewxClasses/ewxWindowUtils.C", "src/wxgui/jms/ToolTabs.C", "src/wxgui/jms/WxJMSSubscriber.C"]
issues: [1239, 1122]
---
- `wxEVT_MENU_HIGHLIGHT` is sent from inside GTK's "select" of the item.
  Deleting that item there (a menu rebuilt "whenever something changes")
  leaves `active_menu_item` NULL, and the next line of
  `gtk_menu_shell_real_select_item` reads it: SIGSEGV with no ECCE frame in
  the stack. Rebuild a menu on `wxEVT_MENU_OPEN` of that menu, or between
  events; deleting an item between events is safe in GTK, also when the
  menu is open. The `walkmenus` test command selects every item through GTK.
- A context menu runs the event loop inside the handler that opened it.
  Open it with `ewxPopupMenu`, never `PopupMenu`: it holds the messages
  of every tool in the process (each has its own `WxJMSSubscriber`, so holding
  `wxTheApp`'s alone does nothing for the Builder or the Calculation Editor)
  until the menu has closed, and `ewxPopupMenuOpen()` keeps the
  Organizer's automatic refresh away. Otherwise a message can delete the
  panel or table whose handler is running.
- The menu bar's menus hold no messages (GTK gives no sure close event). Code
  that empties one of them asks `ewxMenuBarOpen()` first and waits: the
  Organizer's `updateSelectionMenus()` runs when a job ends, and emptying an
  open File > New left GTK's grab without a menu, so no click or Escape worked.
- Queue work of a `WxJMSSubscriber` on itself (it is a `wxEvtHandler`), not
  on `wxTheApp`: a tool's subscriber dies with its tab.
