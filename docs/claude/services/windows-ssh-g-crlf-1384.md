---
type: pitfall
title: "Windows ssh.exe prints CRLF: ssh -G parsing picked OpenSSH for every host, and the monitor stream then failed with ENOSYS (#1384)"
area: services
section: "Pitfalls"
paths: ["src/comm/rcommand/OpenSshTransport.C", "src/comm/rcommand/SshTransport.C", "src/comm/rcommand/RCommand.C", "src/comm/commxt/Launch.C", "include/util/PipeCloexec.H", "tests/transport/testOpenSshTransport.C", "src/util/jms/MqttLink.C"]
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
  Waiting). `OpenSshTransport::openStream` now uses pipes on Windows.
- **The built-in client has the same hole.** `SshTransport::openStream`
  (and `openStreamOnLogin`) pump the channel through `socketpairCloexec`
  too, so on Windows a plain machine (no single connection, no front end,
  hence no eccesshmaster) failed with the same ENOSYS once the CRLF fix
  sent it to libssh. Only `masterStream` (eccesshmaster's named pipe) works
  there. On Windows `RCommand` therefore always asks for the shared login,
  `validateRemoteLogin` refuses any libssh launch without it, and a job
  store with `ECCE_SSH_MASTER_REQUIRE` never starts a master itself (it
  would otherwise, now that `p_shareLogin` is always true).
- **ProxyJump / ProxyCommand hosts use ssh.exe.** Its stream runs on two
  pipes, so on Windows `RemoteStream::wfd` differs from the read descriptor;
  write to `wfd` when it is set. No ControlMaster is added there:
  Win32-OpenSSH has no control sockets and every command would fail with
  "getsockname failed: Not a socket". Each command is therefore its own
  login, so such a host needs a key (or an agent), not a typed password.
- **Winsock's `send()` refuses a pipe.** Every ssh stream on Windows is a
  pipe, so `RCommand::streamWriteRaw` uses `_write` there.
- **Not the cause:** "Subscriber socket is -1" in the same log is
  `MqttEndpoint::enablePipe` returning false on Windows by design (no
  pollable pipe); every Windows job store logs it.
- **Test.** `ctest -R transport_openssh` (CRLF cases).
