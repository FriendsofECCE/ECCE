---
type: pitfall
title: "A failed or finished SSH connect remade every added server's tree root, under code that waits for another login"
area: services
paths: [src/apps/organizer/CalcMgr.C, src/apps/organizer/ReconnectSelected.C, src/wxgui/wxtools/WxResourceTreeCtrl.C, src/apps/machregister/WxMachineRegisterTools.C, tests/apps/ssh_connect_async_test.py]
issues: [780, 1431]
---
`syncServerRoots` runs after each connect, successful or not, and from two
timers (the start-up connects, the one-second watch of the server list).
It deleted and remade all added roots. The timers also fire inside
`openLogin`/`runRemote`, whose callers may hold a `WxResourceTreeItemData*`
(Check Job on Machine used it after the timeout), and until #1431 the
context panel kept the pointer of the deleted item as well.

- Roots now carry a key (name, address, login, connecting);
  `pruneServerRoots` removes only those whose key is no longer wanted, so
  the other folders keep their items, selection and expansion.
- A caller of `openLogin`/`runRemote` still copies the URL and name first.
- The wait's own progress dialog is a child of the window: a quit handled in
  the wait deletes it, so it is held by `wxWeakRef`, not `unique_ptr`.
- Register Machines' `runBusy` defers broker messages, as the Launcher's and
  the Organizer's waits do; its callers use the window afterwards.
- `WxJMSSubscriber::deferMessages` is the one counter for held-back messages;
  every on needs its off. Keep no second count or flag beside it: with two,
  the wait that ended first let the messages through for the other.

Test: the "kept" checks of `tests/apps/ssh_connect_async_test.py`.
