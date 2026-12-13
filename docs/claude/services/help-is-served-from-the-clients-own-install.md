---
type: rule
title: "Help pages are always opened from the client's own install, in every deployment mode (#868)"
area: services
paths: [src/util/genutil/BrowserHelp.C, data/client/config/help.urls, CMakeLists.txt, packaging/dataserver/ecce-dataserver-start]
issues: [868]
---
`BrowserHelp::URL()` maps every `help.urls` entry (except an explicit
`http(s)://` one) to a `file://` page under `$ECCE_DATA/client/WebHelp/EcceHelp`
via `localURL()`, whether the client is local, uses a central server or a
shared broker. `ECCE_HELP` and the data server's `/EcceHelp` URL root are no
longer read.

Why: help is client content. Serving it from the data server tied a student's
help to the server's version and needed the server's Perl help CGIs
(`cshelp`, `toolhelp`, the feedback forms), the last Perl on a data server.
The CGIs only wrapped a page in frames, so `localURL()` turns
`cshelp?<tool>&<page>` and `toolhelp?<tool>` into the page itself. The build
drops the tarball's `cgi-bin/`; `ecce-dataserver-start` removes a copy an older
version seeded into the state directory. Feedback opens the GitHub issue page.

Traps: the pages refer to images as `/EcceHelp/...`, which a browser resolves
against the filesystem root under `file://`, so some images do not show
(unchanged from local mode). `ecce-client` must install the EcceHelp tree
(`install(DIRECTORY ... data/client/WebHelp COMPONENT client)`). A new
`help.urls` entry must never point at a server `cgi-bin`;
`tests/filedsi/run_tests.py` opens every key and checks the file exists.
