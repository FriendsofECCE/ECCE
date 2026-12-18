---
type: pitfall
title: "Session re-reads linkbase.xml when it changed on disk, except while its own changes are unsaved"
area: codereg
paths: [src/dsm/edsiimpl/Session.C, include/dsm/Session.H, tests/filedsi/sessionReloadTest.C]
issues: [1463, 710]
---
A `Session` lives in the EDSIFactory pool for the whole process. Every link
or member lookup calls `refreshLinkbase()`, which compares the file's size
and modification time (local: `std::filesystem`; data server:
DAV:getlastmodified + getcontentlength, at most every 2 s) with the stamp
taken at the last load or save, and re-reads a changed file. Before #1463 it
was read once, so a running Organizer never saw tasks another process (a
headless Organizer, `ecce-umbrella`, a second user) added to a study, and
ecce-launch said "No topology (.top)".

Any mutator (`addMember`, `addLink`, `removeMember`, `swap`, ...) sets
`p_linkbaseDirty`; while it is set no automatic re-read happens, so a
member added and not yet saved is not dropped (unlike the explicit
`loadLinkbase()` in `createChild`, see the #710 entry). `saveLinkbase()` and
`loadLinkbase()` clear it. Code that changes members and never saves keeps
the old read-once behaviour for that Session.

Older binaries: renaming the study and back (`ecce-rename`) runs
`Session::move`, which re-reads the linkbase in the running process.
