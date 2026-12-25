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

How one file is stored (`SendFile::storeScript` in the shell, the same steps in
`SshTransport::put` over SFTP): written to `.ecceput.*` in the target's folder,
checked against the size, given the mode and the old file's group, renamed over
the target. A send that fails leaves the old file whole.

- In place, as before, only for a link, a device, a folder where nothing can be
  made and a rename that is refused. A rename would replace the link itself.
- A protected target is refused first: a rename would replace it all the same.
- `sftp_rename` replaces a file only where the server has
  `posix-rename@openssh.com`; without it `mv -f` in the shell does it.
- The shell removes its own `.ecceput.*` when the connection ends. Over SFTP
  nobody is left to do that, so a lost connection can leave one there.
- Not `mktemp`: `set -C` makes the file only if the name is free, in every sh.
