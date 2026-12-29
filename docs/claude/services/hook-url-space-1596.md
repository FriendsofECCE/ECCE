---
type: pitfall
title: "A space in a file URL could not be passed to an Organizer script hook (#1596)"
area: services
paths: ["src/apps/organizer/CalcMgr.C", "src/util/genutil/EcceURL.C", "tests/apps/organizer_hook_space_test.py"]
issues: [1596]
---
- `ECCE_TEST_ORGANIZER` commands are split on white space (`launchselected`
  uses an istringstream) and `EcceURL` decodes only %3F %23 %25 in file URLs,
  so a folder such as "host sites" (site screening) was unreachable.
- `hookURL()` in CalcMgr.C decodes %20 to a space in `file:` URLs and is used
  for every URL a hook builds. `EcceURL`'s own decoding is unchanged; other
  code relies on it. A real "%20" in a name is written %2520.
- Hooks that take a list or a URL inside a word (`anothercode`,
  `anothercodegmx`, `newseries` sources; `siexport`, `checks`/`rank`, `qsar*`
  "url,url" lists; `compareenergies`/`comparedialog` sides) decode through
  `hookText()`; a source left raw gave "not made: not a calculation".
