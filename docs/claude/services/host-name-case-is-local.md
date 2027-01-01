---
type: pitfall
title: "This computer's host name in another case must count as this computer (macOS uname vs the registered name)"
area: services
paths: ["src/comm/rcommand/RCommand.C", "src/tdat/resources/RefMachine.C", "src/comm/commtools/RunMgmt.C", "src/comm/commxt/JobParser.C", "tests/hostcase/host_case_test.C"]
issues: [1123]
---
- macOS's `uname` (`RCommand::whereami()`) gives `Name-MacBook-Pro.local`;
  `Host::fullyQualifiedName()` (the resolver) gives `name-macbook-pro.local`,
  and `RunMgmt::registerLocalMachine` registers the machine under that.
- `RefMachine::{full,abbrev}Lookup` ignore case (`sameHost`, #1123), so the
  lookup from `whereami()` finds the machine; but every launch then asks
  `RCommand::isRemote(refMachine->fullname(), ...)`. While that compared
  case-sensitively, the Mac counted as remote: an ssh password dialog to
  itself for each GROMACS example of `examples genchem`
  (`JobParser::importGromacsTask`), "Unable to open ssh connection to
  <mac>: authentication cancelled".
- `isRemote()` is the one local-vs-remote decision (Launch, LaunchBatch,
  LaunchPanel, MachineBrowser, localityNote all call it); its host
  comparisons, loopback names included, ignore case. Only case: a
  different host is still remote, and another login name still goes over
  ssh, so the central-server mode is unchanged.
- Windows registers this computer as `localhost` and is not on this path;
  `ecce-first-start` and `JsonConfigurationProfile::thisComputer` already
  lowercase both sides.
- `WxDavAuth` still compares the URL host with `uname` case-sensitively for
  its bogus-auth branch (data-server auth, non-http protocols only); left
  as it is.
- Test: `ctest -R '^host_case$'` (the test host's own name, case flipped).
