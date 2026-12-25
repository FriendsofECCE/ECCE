#ifndef OPENSSHTRANSPORT_HH
#define OPENSSHTRANSPORT_HH

#include <sys/stat.h>

#include <string>
#include <vector>

#include "comm/RemoteTransport.H"

// The RemoteTransport that runs the OpenSSH client as a plain subprocess
// (no pty, BatchMode, the real exit status) through DirectTransport's process
// machinery.  libssh cannot share a connection that `ssh` already holds open
// with ControlMaster, so a user who logs in once with a second factor and
// lets every later ssh reuse that connection needs this one.
//
// Never prompts itself.  When a host that shares connections has no live
// master and a login needs a question, the master is opened once with
// `ssh -f -N` and the questions go to the askpass program (SSH_ASKPASS), then
// the command is run again; without one, or if it is cancelled, the error
// says to log in once with ssh.  A command is the script sent on stdin, as in
// SshTransport; files are streamed through `cat`.
class OpenSshTransport : public RemoteTransport {
public:
  OpenSshTransport(const std::string& host, int port = 0,
                   const std::string& user = "");
  virtual ~OpenSshTransport();

  // Options: set before connect().
  void setConnectTimeout(int sec) { p_connectTimeout = sec; }
  void setConfigFile(const std::string& path) { p_configFile = path; }
  void setSshProgram(const std::string& path) { p_program = path; }
  // The program ssh runs to ask for a password, a second factor or a host-key
  // confirmation when the shared connection has to be opened (it gets the
  // prompt as argv[1], prints the answer, and exits non-zero to cancel; it
  // finds the host and user in ECCE_ASKPASS_HOST and ECCE_ASKPASS_USER).
  // Needs OpenSSH 8.4 for SSH_ASKPASS_REQUIRE.  Empty (the default): never
  // ask.  setAskTimeout is how long one attempt may wait for the answers.
  void setAskpass(const std::string& program) { p_askpass = program; }
  void setAskTimeout(int sec) { p_askTimeout = sec; }
  // A password already known (Launcher field, AuthCache): offered once to
  // askpass for the password prompt of an ECCE-owned master, never to a
  // second-factor prompt.  Used only with ECCE_SSH_CONTROL_DIR.
  void setPassword(const std::string& pw) { p_password = pw; }
  // Forgets which hosts had a refused or cancelled attempt (tests).
  static void forgetMasterAttempts();
  // While one of these lives, logins on this thread never ask: no master is
  // opened through askpass, so ssh sends no password at all.  Thread-local:
  // a background caller must not silence (or answer) another thread's login.
  class NoPrompt {
  public:
    explicit NoPrompt(bool on = true);
    ~NoPrompt();
  private:
    bool p_on;
  };
  static bool promptsSuppressed();
  // The front end (ssh -J); the target is reached through it by OpenSSH.
  void setJumpHost(const std::string& host, int port = 0,
                   const std::string& user = "");

  virtual const std::string& host() const { return p_host; }
  virtual const std::string& user() const { return p_user; }
  virtual const std::string& jumpHost() const { return p_jumpHost; }
  virtual bool nested() const { return false; }

  // Makes one connection (an `exit 0`) to find out now whether it works.
  virtual bool connect(std::string& error);
  virtual void disconnect() { p_connected = false; }
  virtual bool connected() const { return p_connected; }

  virtual TransportResult run(const std::string& script, int timeoutSec = -1,
                              Send how = MayRepeat);
  virtual long spawnDetached(const std::string& script, std::string& error,
                             const std::string& logFile = "",
                             bool* lost = 0);

  virtual bool put(const std::string& localPath, const std::string& remotePath,
                   std::string& error);
  virtual bool get(const std::string& remotePath, const std::string& localPath,
                   std::string& error);
  virtual bool putTree(const std::string& localPath, const std::string& remotePath,
                       std::string& error);
  virtual bool getTree(const std::string& remotePath, const std::string& localPath,
                       std::string& error);
  virtual int remoteKind(const std::string& remotePath);
  virtual PutAll putAll(const std::vector<std::string>& files,
                        const std::string& remoteDir, std::string& error);
  virtual std::string connectionId() const;
  // Tells a socket from one made later under the same name, also within a
  // second and with the same inode.
  static std::string socketStamp(const struct stat& sb);
  virtual bool remoteGlob(const std::string& pattern,
                          std::vector<std::string>& out, std::string& error);

  virtual RemoteStream* openStream(const std::string& script, int& fd,
                                   std::string& error);
  virtual void interruptStream(RemoteStream* s);
  virtual void closeStream(RemoteStream* s, int graceMs = 2000);

  // ---- choosing the backend ----

  enum Backend { BACKEND_AUTO, BACKEND_LIBSSH, BACKEND_OPENSSH };
  // ECCE_SSH_BACKEND=auto|libssh|openssh; auto when unset or unrecognised.
  static Backend requestedBackend();
  // True when the user's configuration for this host shares connections: the
  // text of `ssh -G` (parsed here) has a controlmaster other than no/false,
  // or a controlpath.
  static bool sharesConnection(const std::string& sshGOutput);
  // True when `ssh -G` reports a proxyjump or proxycommand other than none.
  static bool proxiesConnection(const std::string& sshGOutput);
  // The same for a host, from `ssh -G`; the answer is cached per process.
  // false when ssh cannot be run.
  static bool configSharesConnection(const std::string& host,
                                     const std::string& user = "",
                                     const std::string& configFile = "");
  static bool configProxiesConnection(const std::string& host,
                                      const std::string& user = "",
                                      const std::string& configFile = "");
  // Which backend serves this host: the requested one, or in auto mode
  // OpenSSH exactly when its configuration shares connections or reaches
  // the host through ProxyJump/ProxyCommand (libssh cannot answer a login
  // prompt of the proxy's ssh).  A proxied host that does not share gets
  // ControlMaster=auto, a short ControlPath under ~/.ECCE/cm and
  // ControlPersist=10m from ECCE; the user's own settings are never changed.
  // With ECCE_SSH_CONTROL_DIR set (and valid, see ownedControlDir), auto
  // mode serves every host with OpenSSH and ECCE owns the master, except a
  // host behind a front end that needs nested ssh (jumpHost with
  // ECCE_SSH_FRONTEND=nested), which stays on libssh.  Unset: as before.
  static Backend backendFor(const std::string& host,
                            const std::string& user = "",
                            const std::string& configFile = "",
                            const std::string& jumpHost = "");

  // True once ssh -J to host through jumpHost was refused for lack of
  // forwarding on the front end; backendFor then answers libssh.
  static bool forwardingRefused(const std::string& host,
                                const std::string& jumpHost);

  // ECCE_SSH_CONTROL_DIR when it is usable: a directory of ours, mode 0700,
  // not a symlink, and short enough for a socket name inside it (ssh binds
  // <path>.<16 chars> first, so the limit is 104 bytes on macOS).  "" when
  // unset, on Windows, or refused (one log line says why).
  static std::string ownedControlDir();
  // The socket ECCE would use for this transport, "" when it does not own
  // the master through ECCE_SSH_CONTROL_DIR.  A name of 16 hex digits.
  std::string controlSocketPath() const;
  // Stop accepting sessions on our masters; streams already running survive.
  void stopOwnedMasters();

  // What the user is told when ssh printed `err` and exited 255: a message
  // for a failure that needs a login by hand, or for a connection that could
  // not be made, or "" when err does not look like an ssh failure.  With
  // sharedConnection (the host's config shares connections) a refused login
  // is reported as "no shared connection is open", since opening it is what
  // the user has to do.
  static std::string explainFailure(const std::string& host,
                                    const std::string& err,
                                    bool sharedConnection = false);

  // The Control* options ECCE adds for this host, so that another ssh (a
  // terminal) rides the connection already logged in to; empty when the
  // user's own configuration does the sharing or nothing is shared.
  std::vector<std::string> controlArgs() const;

  // ECCE opens and owns this host's master (ECCE_SSH_CONTROL_DIR).
  bool ownsMaster() const { return ownsFromDir(); }
  // The login for the master was cancelled or not answered in time, by this
  // process or by another one that had the host's lock first.
  bool loginCancelled() const { return p_cancelled; }
  // A password for the master was refused, here or in the shared outcome.
  bool loginRefused() const { return p_refused; }
  // The host did not answer (network down, refused, no route): says nothing
  // about the password, so a caller may wait and try again.
  bool hostUnreachable() const { return p_unreachable; }
  static bool hostDidNotAnswer(const std::string& error);
  // The password that logged in (the dialog's answer or the stored one),
  // empty when none is known; and whether a stored one was refused, so that
  // the caller drops its own copy too.
  const std::string& acceptedPassword() const { return p_accepted; }
  bool forgetCached() const { return p_forgetCached; }
  // This process put up the login dialog (the others only waited for it).
  bool loginPrompted() const { return p_prompted; }
  // Every one of ECCE's masters for the host refused a new session (sshd
  // MaxSessions): no login was refused, and asking for one would not help.
  bool sessionsFull() const { return p_sessionsFull; }
  // A shared connection to the host is open now (`ssh -O check`, a local
  // socket test); never logs in, never asks.
  bool loginIsLive() const { return sharedConnection() && masterAlive(); }

private:
  OpenSshTransport(const OpenSshTransport&);
  OpenSshTransport& operator=(const OpenSshTransport&);

  std::vector<std::string> sshArgs(const std::string& remoteCmd) const;
  // sshArgs() on the master that the last ssh command line named.
  std::vector<std::string> checkedArgs(const std::string& remoteCmd) const;
  std::string envPrefix(std::string& error) const;
  TransportResult runImpl(const std::string& script, int timeoutSec, bool useDir,
                          Send how = MayRepeat);
  // The script as the first line of stdin, the rest of stdin left for it.
  TransportResult runWithData(const std::string& script, int inFd, int outFd,
                              int timeoutSec);
  void explain(TransportResult& r) const;
  // The ssh options that name the target: -F, -p, -l, -J.
  std::vector<std::string> targetArgs() const;
  // True when ECCE supplies the Control* options for this host.
  bool ownsControl() const;
  bool legacyOwnsControl() const;   // a proxied host, socket under ~/.ECCE/cm
  // The host's connection is shared, by the user's config or by ECCE.
  bool sharedConnection() const;
  // `ssh -O check`: is there a live master for this host?
  bool masterAlive() const;
  // True when r says a login is needed on a host that shares connections and
  // an askpass program is set.
  bool wantsMaster(const TransportResult& r) const;
  // Opens the shared connection through askpass; true when it is live.  One
  // attempt at a time per host, and none for a while after a failed one.
  bool openMaster();
  // True when ECCE_SSH_CONTROL_DIR makes this transport the owner.
  bool ownsFromDir() const;
  // True when r says the master's sshd refuses another session
  // (MaxSessions); moves to the next overflow master and returns true when
  // there is one to try.
  bool nextOverflowMaster(const TransportResult& r);
  void noteForwardingRefused(const TransportResult& r);
  std::string socketFor(int index) const;
  // The host's current master, kept in <hash>.idx so that every process of
  // the session agrees on it.
  int overflowIndex() const;
  bool putInto(const std::string& local, const std::string& remote,
               std::string& error);

  std::string p_host, p_user, p_jumpHost, p_jumpUser, p_configFile, p_program;
  std::string p_askpass, p_password;
  int p_port, p_jumpPort, p_connectTimeout, p_askTimeout;
  bool p_connected;
  bool p_cancelled;
  bool p_refused;
  bool p_unreachable;
  std::string p_accepted;
  bool p_forgetCached = false;
  mutable bool p_probeAnswered = false;
  bool p_prompted;
  mutable bool p_sessionsFull = false;
  // Overflow masters: the one the last ssh command line named (a check or a
  // login too), the one the last command ran on, and the one to name next
  // whatever the index file says (-1: as the file says).
  mutable int p_usedIdx = 0, p_runIdx = 0, p_pinIdx = -1;
};

#endif
