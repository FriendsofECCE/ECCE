#ifndef SSHMASTER_HH
#define SSHMASTER_HH

#include <functional>
#include <string>

class SshTransport;

// ECCE's connection master for the built-in ssh client (#1284).
//
// eccesshmaster holds one authenticated libssh session and opens exec
// channels on it for local ECCE programs, so a single-connection or
// front-end machine costs one login (one two-factor code) however many
// processes use it, without fork(), which Windows lacks.  The endpoint is
// reachable only by the same user: a socket in a 0700 directory on POSIX, a
// named pipe whose DACL names only the user's SID on Windows.  Only channel
// traffic crosses it, and a password only in CACHE.
//
// Requests (one line, then bytes):
//   HELLO                      -> "ECCE-SSH-MASTER 1"; held open as a client
//   RUN <cmdlen> <stdinlen>    + cmd + stdin -> "OK <id>" | "ERR <msg>", then
//                              frames 'O'/'E' (output), 'X' (exit status
//                              text), 'F' (failure text): type, 4-byte BE length
//   STREAM <cmdlen>            + cmd -> "OK <id>" | "ERR <msg>", then raw both
//                              ways (stdout and stderr merged)
//   SIGNAL <id> <NAME>         -> "OK"
//   MORE <n> ask|quiet         -> "OK" once login n serves, "ERR <msg>"
//   CACHE <len> <jumplen>      + password + front end's -> "OK"; what login n
//                              found out about them, "" for refused.  Taken
//                              only while a login that login 1 started is
//                              logging in; the connection stays open
//   LINK                       held open by login n: login 1 stays with it
// RUN and STREAM answer "FULL <msg>", and run nothing, when the server takes
// no more sessions on this login (MaxSessions).  The client then asks login 1
// for login 2, and so on (Request below).
//
// Lifetime (#546): while a client is connected (a watched job is one) or a
// window of ECCE is open the login stays; kGraceSeconds after the last of
// both it ends.  Without any window (a script) it ends idleSeconds() after
// its last use.  A set ECCE_SSH_MASTER_IDLE ends an unused login in any case.
namespace SshMaster {

// The endpoint for one route (user, host, port, front end) of this user's
// state directory.  "" when no private place for it can be had.
std::string endpoint(const std::string& host, int port,
                     const std::string& user, const std::string& jump);

// ECCE_SSH_MASTER: "off" never uses a master, "serve" is the master itself.
std::string mode();

// The endpoint of login n of a route; login 1's is endpoint() itself.
std::string extraEndpoint(const std::string& ep, int n);
const int kMaxLogins = 5;

// Long enough for a job store that starts as the last window closes.
const int kGraceSeconds = 30;

// The rule above, for a master without clients; times in seconds.
bool loginOver(bool windowsOpen, bool windowsSeen, long sinceUse,
               long sinceWindow, bool idleGiven, int idle);

// True when a master answers HELLO at ep.  It answers once the server has:
// a login the network has lost is not live.
bool live(const std::string& ep);

// Seconds a master stays up with no client (ECCE_SSH_MASTER_IDLE, 300).
int idleSeconds();
bool idleGiven();   // it is set, not the default

// The file eccesshmaster reports its outcome in: a line "started", then
// "ok" or "cancelled|refused|unreachable|failed" and a message.
std::string statusPath(const std::string& ep);
// Follows the outcome when a password handed over was refused.
const char* const kForgotten = " forgotten";
void writeStatus(const std::string& path, const std::string& text);
std::string readStatus(const std::string& path);

// One connection to a master.
class Conn {
public:
  Conn();
  ~Conn();
  bool open(const std::string& ep, std::string& error);
  bool isOpen() const;
  bool writeAll(const std::string& s);
  // Up to n bytes within timeoutMs (< 0: no limit): > 0 bytes, 0 nothing
  // yet, -1 end of stream or error.
  int readSome(char* buf, size_t n, int timeoutMs);
  // One line without its newline, read a byte at a time so nothing after it
  // is taken from a stream that follows.
  bool readLine(std::string& line, int timeoutMs);
  // The descriptor for a stream reader; the Conn no longer owns it.  On
  // Windows a CRT descriptor on the pipe (PeekNamedPipe works on it).
  int releaseFd();
  void close();
private:
  Conn(const Conn&);
  Conn& operator=(const Conn&);
#ifdef _WIN32
  void* p_h;
#else
  int p_fd;
#endif
};

// Takes the route's lock (one login per route): false when another
// eccesshmaster holds it.  Held until the process ends.
bool lockRoute(const std::string& ep);

// Sends a RUN or STREAM request to the first login of the route with room;
// on return c holds the connection and line the answer, "OK <id>" or
// "ERR <msg>".  Asks for a further login when all are full, but not again
// after a refused or cancelled one (noMore, kept by the caller).
bool request(Conn& c, const std::string& ep, const std::string& req,
             std::string& line, bool& noMore, std::string& usedEp,
             std::string& error);

struct Hooks {
  std::function<bool()> windowsOpen;
  bool windowsSeen = false;   // a further login: what login 1 has seen
  // Starts login n, which reports to statusFile; false with error.  quiet:
  // nobody is there to ask, so it must neither ask nor send a password.
  std::function<bool(int n, const std::string& statusFile, bool quiet,
                     bool windowsSeen, std::string& error)> startLogin;
  bool keyLogin = false;      // the login needed no answer: a quiet one can work
  // The route's passwords as login n left them.
  std::function<void(const std::string& pass, const std::string& jumpPass)> takeCache;
};

// Serves channels on t's session at ep for as long as the rule above says or
// until the session is lost.  Writes "ok" to statusFile once listening.
int serve(SshTransport& t, const std::string& ep, const Hooks& hooks,
          const std::string& statusFile);

}  // namespace SshMaster

#endif
