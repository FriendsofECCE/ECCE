---
type: pitfall
title: "The Builder asked for on a run calculation opens as the Viewer: start feedback kept under the asked name never ends"
area: services
paths: [src/wxgui/jms/InProcessTools.C, src/apps/organizer/CalcMgr.C, src/apps/organizer/ToolStartup.C, tests/apps/monolith_campaign_test.py]
issues: [983, 1071, 1254]
---
In one program `InProcessTools::alias` opens the Viewer instead of the
Builder on a calculation that has run. The tool's `ecce_tool_up` notice
carries the name of the tool that opened, so a `ToolStartup` entry under
"Builder" found no match: the "Starting" window stayed 30 s, then the
status line said "The Builder has not started." although the Viewer was open.
The next tool's `toolstate` showed the old timeout (`pending=1 [Builder ...]`),
so the campaign test blamed the editor.

`CalcMgr::startApp` keeps the entry under `InProcessTools::toolFor(app, url)`.
Read `pending=` in `toolstate` before blaming the tool named in a failure.

"Has not started" needs 30 s of silence, not 30 s (#564). The gateway watches
the process and sends `ecce_tool_alive` (`sendToolSign`); a tool in the
Organizer's own process blocks the event loop while it opens, so
`ToolStartup::tick` counts only the time in which ticks came.
