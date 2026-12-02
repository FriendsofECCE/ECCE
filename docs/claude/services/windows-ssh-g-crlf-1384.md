---
type: pitfall
title: "Windows ssh.exe prints CRLF: ssh -G parsing picked OpenSSH for every host, and the monitor stream then failed with ENOSYS (#1384)"
area: services
section: "Pitfalls"
paths: ["src/comm/rcommand/OpenSshTransport.C", "include/util/PipeCloexec.H", "tests/transport/testOpenSshTransport.C", "src/util/jms/MqttLink.C"]
issues: [1384, 1281]
---
**Win32-OpenSSH's `ssh -G` ends every line with `\r\n`.** `OpenSshTransport::
sharesConnection` compared `controlmaster false\r` against `false`, saw
"sharing", and `backendFor` chose the OpenSSH transport for every host on a
Windows client with `ssh.exe` on PATH (the launch shows "Connected
(openssh)"). `splitLines` now drops trailing `\r`.

- **Why it showed only after the submit.** OpenSSH `run()` and file copies
  work on Windows (they go through `DirectTransport::runProcess`), so launch
  and submit succeed. The job store's monitor uses `openStream`, which needs
  `socketpairCloexec`; on Windows that shim returns ENOSYS ("Could not start
  perl eccejobmonitor ...: Function not implemented", exit status 4, job left
  Waiting). OpenSSH streams have never worked on Windows; the error now says
  so and names `ECCE_SSH_BACKEND=libssh`.
- **Still open.** A Windows host whose ssh config really has ProxyJump /
  ProxyCommand (or ControlPath) still gets OpenSSH and still cannot run a
  monitor.
- **Not the cause:** "Subscriber socket is -1" in the same log is
  `MqttEndpoint::enablePipe` returning false on Windows by design (no
  pollable pipe); every Windows job store logs it.
- **Test.** `ctest -R transport_openssh` (CRLF cases).
