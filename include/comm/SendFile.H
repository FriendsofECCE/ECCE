#ifndef SENDFILE_HH
#define SENDFILE_HH

#include <string>
#include <sys/types.h>

// A local file opened for sending: what fd gives, from its start to its end,
// is byte for byte what goes over.  The one way in for every sender.
class SendFile {
public:
  // CR LF becomes LF, as sh and the codes on the other side need; a file with
  // a NUL or a Ctrl-Z in it is no text and goes unchanged.  On in Windows; a
  // test sets it elsewhere.
  static bool unixLines;

  // After a failure fd is -1 and error says why.
  explicit SendFile(const std::string& path);
  ~SendFile();

  // sh for the other machine: stores what `reader` gives under `path` (quoted
  // for sh).  It is written beside the target and renamed over it, so a send
  // that fails leaves the old file whole.
  std::string storeScript(const std::string& path, const std::string& reader) const;

  int fd;
  long long size;   // of what is sent
  mode_t mode;      // permissions of the local file
  std::string error;

private:
  SendFile(const SendFile&);
  SendFile& operator=(const SendFile&);
  bool fail(const std::string& what);
  bool look(bool& change);
  bool convert();
  std::string p_path;
};

#endif
