---
type: rule
title: "The configuration file (Save/Load Configuration...): a new setting of Register Machines must be carried, under moreSettings, with version 3 unchanged"
area: codereg
paths: [include/tdat/SharedConfiguration.H, src/tdat/resources/SharedConfiguration.C, src/util/genutil/JsonConfigurationProfile.C, packaging/dataserver/tui/ecce_server_tui/profiles.py, tests/queues/machine_profile_test.py, src/wxgui/wxdialogs/GlobalPrefs.C, include/dsm/PersonalSettings.H, src/dsm/xml/PersonalSettings.C, src/wxgui/wxdialogs/PersonalSettingsDialog.C, src/dsm/xml/MachinePreferences.C]
issues: [1286]
---
- `SharedConfiguration::collect/apply` do the work, without windows;
  `GlobalPrefs` only asks. `queues_machine_profile` compares the rows, blocks
  and code lines of `WxMachineRegister.C` and the keys of `Queue.C` with what
  the file carries, and with the Python twin of the server program.
- An ECCE before revision 4 refuses the **whole file** when `settings` holds a
  name it does not know, but skips unknown fields. New settings therefore go
  under `moreSettings` (machine and code) or as optional queue fields, and
  `version` stays 3; `revision` grows. A new version number is only for a
  file that older programs must refuse.
- `revision` decides what Replace may remove: an older file says nothing about
  the later settings, so they stay.
- Replace uses `ConfigFile::remove`, not `clear`: `Slurm: -` would also hide
  the default request lines of `submit.site`.
- Secrets, the user's names and the project are filtered in `collect`, which
  reports what it left out, and `save` refuses what `shareable()` refuses.
  The same goes for a data server with a plain `http://` or loopback address (`keepServers`):
  `ServerList::check` refuses it, and one such server made the whole file unusable.
  `$account` in a request line is a placeholder and stays. Reading is less
  strict (`readable()`), so files of an older ECCE still load. `names()` takes
  any case and `_`/`-` as borders; the words of a pattern are capitals only.
- `load`/`save` leave out a machine that can't be in a file only when the
  caller passes `leftOut`, and it must show those lines; without it they refuse.
- `apply` checks and prepares all files first and puts them back on a failure.
  A registration replaces codes and queues, so Merge adds the user's own
  (`keepRegistered`). `PersonalSettings::registered` goes before `apply`.
- What is personal is asked after loading (`PersonalSettings`), also stored
  after **Later**: a new `MachinePreferences` entry holds the local user name,
  so skipping `store` would log in to the cluster with that name.
- `PersonalSettings::rows` comes after `apply`: only then is the machine
  registered, and `isOptionSupported` answers false for one that is not.
- A file is somebody else's text. `validMachine` (JsonConfigurationProfile.C)
  takes only plain names and hosts and refuses this computer; a new field that
  brings a command, path or address must also be shown by
  `ConfigurationReview::commands` or `machines`, which the window before
  `apply` displays. An empty certificate never removes a pinned one.
