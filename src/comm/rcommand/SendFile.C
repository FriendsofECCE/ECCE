#include "comm/SendFile.H"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef _WIN32
#include <io.h>
#include <share.h>
#include "util/TempStorage.H"
#endif

#ifndef O_BINARY
#define O_BINARY 0
#endif

namespace {

// A file of our own without a name to clean up after.
int scratch()
{
#ifdef _WIN32
  const std::string base = TempStorage::systemTempDir() + "/eccesend" +
                           std::to_string((long)getpid()) + ".";
  for (int n = 0; n < 1000; n++) {
    const int fd = _sopen((base + std::to_string(n)).c_str(),
                          _O_RDWR | _O_CREAT | _O_EXCL | _O_BINARY |
                          _O_NOINHERIT | _O_TEMPORARY, _SH_DENYNO, 0600);
    if (fd >= 0 || errno != EEXIST) return fd;
  }
  return -1;
#else
  const char* base = getenv("TMPDIR");
  const std::string tmp = std::string(base && *base ? base : "/tmp") +
                          "/eccesendXXXXXX";
  std::vector<char> path(tmp.begin(), tmp.end());
  path.push_back('\0');
  const int fd = mkstemp(&path[0]);
  if (fd >= 0) {
    unlink(&path[0]);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
  }
  return fd;
#endif
}

ssize_t readSome(int fd, std::vector<char>& buf)
{
  ssize_t got;
  do got = read(fd, &buf[0], buf.size());
  while (got < 0 && errno == EINTR);
  return got;
}

bool writeAll(int fd, const std::string& data)
{
  for (size_t done = 0; done < data.size(); ) {
    const ssize_t w = write(fd, data.data() + done, data.size() - done);
    if (w > 0) done += w;
    else if (w == 0 || errno != EINTR) return false;
  }
  return true;
}

}  // namespace

#ifdef _WIN32
bool SendFile::unixLines = true;
#else
bool SendFile::unixLines = false;
#endif

SendFile::SendFile(const std::string& path)
  : fd(-1), size(0), mode(0644), p_path(path)
{
  fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_BINARY);
  if (fd < 0) { fail("cannot read "); return; }
#ifdef _WIN32
  struct _stat64 sb;   // the plain one fails above 2 GB
  const bool known = _fstat64(fd, &sb) == 0;
#else
  struct stat sb;
  const bool known = fstat(fd, &sb) == 0;
#endif
  if (!known) { fail("cannot read "); return; }
  mode = sb.st_mode & 07777;
  size = sb.st_size;
  if (!unixLines) return;
  bool change = false;
  if (look(change) && change) convert();
}

SendFile::~SendFile() { if (fd >= 0) close(fd); }

bool SendFile::fail(const std::string& what)
{
  error = what + p_path + ": " + strerror(errno);
  if (fd >= 0) close(fd);
  fd = -1;
  return false;
}

// change: this is text with CR LF in it.  size becomes what was read.
bool SendFile::look(bool& change)
{
  std::vector<char> buf(65536);
  bool binary = false, cr = false;
  size = 0;
  ssize_t got;
  while ((got = readSome(fd, buf)) > 0) {
    size += got;
    if (binary) continue;
    binary = memchr(&buf[0], 0, got) || memchr(&buf[0], 0x1A, got);
    for (ssize_t i = 0; i < got && !change; i++) {
      change = cr && buf[i] == '\n';
      cr = buf[i] == '\r';
    }
  }
  if (got < 0 || lseek(fd, 0, SEEK_SET) != 0) return fail("cannot read ");
  if (binary) change = false;
  return true;
}

bool SendFile::convert()
{
  const int out = scratch();
  if (out < 0) return fail("no temporary file to send ");
  std::vector<char> buf(65536);
  std::string text;
  bool cr = false, wrote = true;
  size = 0;
  ssize_t got = 0;
  while (wrote && (got = readSome(fd, buf)) > 0) {
    text.clear();
    for (ssize_t i = 0; i < got; i++) {
      // A CR waits for the next byte, which may be in the next buffer.
      if (cr && buf[i] != '\n') text += '\r';
      cr = buf[i] == '\r';
      if (!cr) text += buf[i];
    }
    size += text.size();
    wrote = writeAll(out, text);
  }
  if (wrote && got == 0 && cr) { size++; wrote = writeAll(out, "\r"); }
  const bool ok = wrote && got == 0 && lseek(out, 0, SEEK_SET) == 0;
  if (!ok) {
    const int why = errno;
    close(out);
    errno = why;
    return fail(got < 0 ? "cannot read " : "no room for a temporary copy of ");
  }
  close(fd);
  fd = out;
  return true;
}

std::string SendFile::storeScript(const std::string& path, const std::string& reader) const
{
  char octal[16];
  snprintf(octal, sizeof octal, "%04o", (unsigned)mode);
  // In place, as before, where a rename would replace something else (a link,
  // a device) or can't be done (a folder where nothing can be made, a sticky
  // one with another user's file).  The reader takes a lost connection for the
  // end of the file, so the size decides; more than expected is a file that
  // grew.  The ":" lines refuse a protected target before anything is written.
  return "p=" + path + "\nread_it() { " + reader + "; }\n"
    "whole() { [ \"$(($(wc -c < \"$1\")))\" -ge " + std::to_string(size) + " ]; }\n"
    "short() { echo 'the file did not arrive whole' >&2; exit 1; }\n"
    "t=\nif [ ! -L \"$p\" ] && { [ -f \"$p\" ] || [ ! -e \"$p\" ]; }; then\n"
    "[ ! -e \"$p\" ] || ( : >> \"$p\" ) || exit 1\n"
    "case $p in */*) d=${p%/*}/;; *) d=./ p=./$p;; esac\n"
    "for n in 1 2 3 4 5; do\n"
    "t=$d.ecceput.$$.$n\n"
    "( umask 077; set -C; : > \"$t\" ) 2>/dev/null && break\n"
    "t=\ndone\nfi\n"
    "if [ -n \"$t\" ]; then\n"
    "trap 'rm -f \"$t\"' 0\ntrap 'exit 1' 1 2 13 15\n"
    "read_it > \"$t\" && whole \"$t\" || short\n"
    // Others may read the old file through its group.
    "if [ -e \"$p\" ] && [ ! -G \"$p\" ]; then\n"
    "chgrp \"$(stat -c %g \"$p\" 2>/dev/null || stat -f %g \"$p\")\" \"$t\" 2>/dev/null\nfi\n"
    "chmod " + octal + " \"$t\" || exit 1\n"
    "mv -f \"$t\" \"$p\" 2>/dev/null && exit 0\n"
    "[ -f \"$t\" ] || short\n"
    "read_it() { cat \"$t\"; }\nfi\n"
    "( : > \"$p\" ) || exit 1\n"
    "if read_it > \"$p\" && { [ ! -f \"$p\" ] || whole \"$p\"; }; then\n"
    "chmod " + octal + " \"$p\"\nelse\n"
    "[ ! -f \"$p\" ] || rm -f \"$p\"\nshort\nfi\n";
}
