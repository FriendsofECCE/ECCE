---
type: pitfall
title: "Every file sent to another machine is read through SendFile"
area: services
paths: [src/comm/rcommand/SendFile.C, src/comm/rcommand/OpenSshTransport.C, src/comm/rcommand/SshTransport.C]
issues: [1504]
---
`open()` without `O_BINARY` reads as text on Windows: CR LF becomes LF, and the
first byte 0x1A is the end of the file. Scripts and inputs need the first; a
restart, wavefunction or checkpoint file was cut or changed by both, and the
size check had to be switched off there.

- `put`, `putAll` and both libssh senders open the file with `SendFile`, never
  with `open()`. It reads bytes, turns CR LF into LF itself (Windows only), and
  leaves a file with a NUL or a 0x1A in it as it is.
- `SendFile::size` counts what is sent, so the far side can check it.
- `SendFile::unixLines = true` in a test gives the Windows behaviour on Linux.
- A read error is an error: `runProc` on Windows reports it in the result.
