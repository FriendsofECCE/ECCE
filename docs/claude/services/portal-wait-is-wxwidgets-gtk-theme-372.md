---
type: pitfall
title: "The 25 s portal wait over ssh is wxWidgets' colour-scheme question; an empty GTK_THEME turns off only that (#372)"
area: services
paths: ["packaging/gateway/ecce-session-lib.sh", "packaging/ecce.in", "CMakeLists.txt", "tests/session/portal_env.sh"]
issues: [372, 1097]
---
`wxSystemSettingsModule::OnInit` (wx 3.2.8, `src/gtk/settings.cpp`) makes a
synchronous D-Bus proxy for `org.freedesktop.portal.Settings` to read
`color-scheme`. The bus then starts `xdg-desktop-portal`; without a desktop
session its GTK part finds no display, and the caller blocks for 25 s. It is
not GTK: a plain GTK 3 window on X11 starts at once.

- `GTK_USE_PORTAL=0`, `NO_AT_BRIDGE=1` and `GIO_USE_VFS=local` don't reach that
  call. wx skips it only when `GTK_THEME` exists in the environment.
- `GTK_THEME=` (empty) is enough for wx (`getenv() == NULL`), and GTK ignores
  an empty value (`get_theme_name` in `gtksettings.c`). A real name there would
  override the theme the user's own X server gives over `ssh -X`.
- `ecce_portal_env` in `ecce-session-lib.sh` sets it, called by `ecce` before its
  first window and by the `ecce-<app>` wrappers. It does nothing outside Linux,
  with a desktop's `XDG_CURRENT_DESKTOP`, `XDG_SESSION_TYPE` (`x11`, `wayland`) or
  `WAYLAND_DISPLAY`, when the portal's unit is active, when systemd's user
  environment has a display (`startx`), or without a systemd user session.
- The session bus address stays as it is: the keyring needs it.
- Python programs using wx, started outside these wrappers, still wait.

Test: `session-portal-env`.
