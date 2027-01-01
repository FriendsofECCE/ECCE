///////////////////////////////////////////////////////////////////////////////
// HEADER FILENAME: RCommand.H
//
// CLASS SYNOPSIS:
//    The RCommand Class Provides an API to Remote Execution of Commands.
//
// EXPORTED TYPES:
//    Class RCommand
//
// LOCAL TYPES:
//
// SEE ALSO:
//      
// DESCRIPTION:
//    
// EXAMPLES:
//
///////////////////////////////////////////////////////////////////////////////
#ifndef RCOMMAND_HH
#define RCOMMAND_HH

#include <map>
#include <set>
#include <string>
  using std::string;
#include <vector>
  using std::vector;

#include "comm/DirectTransport.H"

class Transport;
class RemoteSteps;
class RemoteTransport;
struct RemoteStream;

static const long RC_CONNECT_TIMEOUT = 60;  // Connect timeout seconds
static const long RC_EXEC_TIMEOUT = 30;     // Normal execute timeout seconds
static const long RC_COPY_TIMEOUT = 900;    // Copy timeout seconds
static const long RC_COMMAND_TIMEOUT = 180; // Command timeout seconds

class RCommand;

// What opens a machine's login, gathered from the registry on the GUI
// thread, so that the connect itself can run on another one.
struct RCommandLogin {
  string machine, remShell, locShell = "bash", user, password,
         frontend, frontendBypass, shellPath, libPath, sourceFile;
  int port = 0;   // 0: the ssh configuration's
  RCommand* open() const;
};

class RCommand
{

public:
  // Constructor.  A local machine runs its commands through a
  // DirectTransport; an ssh machine goes through libssh (SshTransport), where
  // a front end is reached by a forwarded channel or a nested ssh
  // (SshTransport::FrontEnd) and hop() opens a new connection through it.
  // A host whose ~/.ssh/config shares connections (ControlMaster/ControlPath)
  // is served by the OpenSSH client instead (OpenSshTransport); see
  // ECCE_SSH_BACKEND in docs/ENVIRONMENT.md.
    RCommand(const string& machine="", const string& remShell="",
             const string& locShell="bash", const string& userName="",
             const string& password="", const string& frontendMachine="",
             const string& frontendBypass="", const string& shellPath="",
             const string& libPath="", const string& sourceFile="",
             int port = 0, bool shareLogin = false,
             bool cachePassword = true);
  // Set cachePassword=false for a transient SSH control login whose
  // credentials must not be read from or written to the shared AuthCache.

  // Destructor
    ~RCommand(void);

  // Operations
    bool isOpen(void);    // Check connection status
    bool fileOp(const string& op, const string& filename);
    bool exists(const string& filename);
    bool directory(const string& filename);
    bool writable(const string& filename);
    bool executable(const string& filename);

    bool cd(const string& directory);
    bool which(const string& filename, string& path);
    bool exec(const string& command,
              const string& errorMessage="", const int& timeout=0);
    // Runs the steps in one session; false when no complete answer came
    // (commError() says why).  How each step went is in `steps`.
    bool execSteps(RemoteSteps& steps, const int& timeout = 0);
    bool execout(const string& command, string& output,
                 const string& errorMessage="", const int& timeout=0);
    // execout() for a command that must not run twice, as a job submission:
    // it is sent one time at most.  lost: it may have run, and no answer tells.
    bool execOnce(const string& command, string& output, const int& timeout,
                  bool& lost);
    bool execbg(const string& command, string& output,
                const string& errorMessage="", bool* lost=0);

    bool shellput(const char** fromFiles, const string& toFile);
    bool shellget(const char** fromFiles, const string& toFile);
    bool shellget(const vector<string>& fromFiles, const string& toFile);

    // "" unless libssh reaches this machine through a front end; then
    // "forward" (direct-tcpip channel) or "nested" (ssh run on the front end).
    string frontEndMode() const;

    // "libssh" or "openssh" when an ssh transport serves this connection
    // (OpenSSH for hosts whose ssh config shares connections), else "".
    string sshBackend() const;
    // What a program run on this login finds depends on: the connection in
    // use now and the environment it sets up.  "" when it cannot be told,
    // and nothing learnt here may be kept for another login.
    string loginScope() const;
    // True when the built-in ssh client reaches this machine through ECCE's
    // connection master (eccesshmaster, #1284): one login shared with every
    // ECCE program on this route.  shareLogin in the constructor starts one
    // when none is up; any libssh connection uses one that is.
    bool sharedLogin() const;
    string sharedLoginEndpoint() const;
    // Why a requested master could not be started ("" if it was, or none
    // was asked for).
    const string& sharedLoginError() const { return p_sharedLoginError; }
#ifdef ECCE_HAVE_LIBSSH
    // The libssh transport, for eccesshmaster; 0 for any other.
    class SshTransport* libsshTransport();
#endif
    // ssh options that let another OpenSSH client (a terminal) reuse this
    // connection's shared login; empty when there is none to add.
    vector<string> terminalSshOptions() const;

    bool hop(const string& hopMachine, const string& locShell="bash",
             const string& userName="", const string& password="",
             const string& shellPath="", const string& libPath="",
             const string& sourceFile="");

    // The monitor stream.  startStream() runs the command on pipes (over
    // ssh, on a session and thread of its own); streamFd()/streamWrite() then
    // address it, and \003 sent through exec() becomes SIGINT to its process
    // group.  streamFd() is -1 when no stream is open.  onThisLogin runs an
    // ssh stream on this connection's own login instead (no second password
    // or one-time code); the connection then runs nothing else until
    // stopStream().
    bool startStream(const string& command, bool onThisLogin=false);
    // get()/put() (putFlag) over this connection's login instead of a new
    // one.  Paths are relative to the remote home, as there.  Fails while a
    // stream is open.
    bool copyOnLogin(bool putFlag, const vector<string>& files,
                     const string& toFile, string& errMessage);
    void stopStream(int graceMs=2000);

    bool streamWrite(const string& command);
    bool streamWrite(const char* command);
    // Write exact bytes without adding the line terminator used by streamWrite.
    bool streamWriteRaw(const string& data);
    // Timeout in seconds for execout() and friends; 0 restores the default,
    // negative means none.
    void streamTimeout(const int& timeout=0);
    int streamFd(void);

    string commError(void); // Return error message string
    // The last connect ended because the login was cancelled or not answered
    // (here, or in another process that held the host's login), and whether
    // this process was the one that asked.
    bool loginCancelled(void) const { return p_loginCancelled; }
    bool loginPrompted(void) const { return p_loginPrompted; }
    // The password was refused (a login, not a full or unreachable host).
    bool loginRefused(void) const { return p_loginRefused; }
    // The host did not answer (not a refused password): worth retrying later.
    bool loginUnreachable(void) const { return p_loginUnreachable; }
    // The last execout() was stopped by its timeout.
    bool timedOut(void) const { return p_timedOut; }

    // Asked when an ssh host key is not in known_hosts.
    // Return true to accept and record it.  Unset, the key is refused and
    // the user is told to run ssh once by hand.
    typedef bool (*HostKeyHook)(const string& host, const string& fingerprint);
    static HostKeyHook hostKeyHook;

    // Handles a keyboard-interactive or password prompt from libssh. The
    // callback may run on the connection thread; it must marshal the prompt
    // to its control client and wait for an answer without touching wx. With
    // this hook installed, SSH uses libssh so OpenSSH askpass cannot bypass it.
    typedef bool (*AuthPromptHook)(const string& prompt, const string& host,
                                   const string& user, bool echo,
                                   string& answer);
    static AuthPromptHook authPromptHook;

    // RC_CONNECT_TIMEOUT, or ECCE_SSH_CONNECT_TIMEOUT seconds (tests).
    static int connectTimeout();
    // An ssh error that says the host itself did not answer (timeout,
    // refused, unreachable, unknown name): another client would only wait
    // as long again.
    static bool hostDidNotAnswer(const string& error);

    // Non-empty (a message fit to show the user) when remShell is anything
    // but the ssh family (ssh, and the old sshpass and ssh/ftp, which mean
    // ssh now): telnet, Globus, rsh and the shells remote_shells.site used to
    // define are all refused.
    static string removedShellMessage(const string& remShell);

    static bool get(string& errMessage,
                    const string& machine, const string& remShell,
                    const string& userName, const string& password,
                    int numFiles, ...);
    static bool get(string& errMessage,
                    const string& machine, const string& remShell,
                    const string& userName, const string& password,
                    const char** fromFiles, const string& toFile);
    static bool get(string& errMessage,
                    const string& machine, const string& remShell,
                    const string& userName, const string& password,
                    const vector<string>& fromFiles, const string& toFile);
    static bool put(string& errMessage,
                    const string& machine, const string& remShell,
                    const string& userName, const string& password,
                    int numFiles, ...);
    static bool put(string& errMessage,
                    const string& machine, const string& remShell,
                    const string& userName, const string& password,
                    const char** fromFiles, const string& toFile);
    static bool put(string& errMessage,
                    const string& machine, const string& remShell,
                    const string& userName, const string& password,
                    const vector<string>& fromFiles, const string& toFile);

    static bool command(const string& command, string& output,
                string& errMessage, const string& machine="",
                const string& remShell="", const string& locShell="bash",
                const string& userName="", const string& password="",
                const string& frontendMachine="",
                const string& frontendBypass="");

    static bool command(const string& command, const string& args,
                string& output, string& errMessage, const string& machine="",
                const string& remShell="", const string& locShell="bash",
                const string& userName="", const string& password="",
                const string& frontendMachine="",
                const string& frontendBypass="");

    static bool bgcommand(const string& command, string& errMessage,
                const string& machine="", const string& remShell="",
                const string& userName="", const string& password="");

    static bool bgcommand(const string& command, const string& args,
                string& errMessage,
                const string& machine="", const string& remShell="",
                const string& userName="", const string& password="");

    static string argsToCommand(const string& command, const string& args,
                                const string& remShell, const bool& isRemote,
                                string& commandWithArgs);

    // A remote machine in the ssh family: the test the constructor applies.  A
    // build without libssh serves these machines with the OpenSSH client.
    static bool usesSsh(const string& machine, const string& remShell,
                        const string& userName);
    static bool isRemote(const string& machine, const string& remShell,
                         const string& userName="");
    // "" unless machine names THIS machine; otherwise a short statement of
    // what isRemote() will actually do with it for this shell and user
    // ("runs locally, as <you>" / "via <shell> to <machine> as <user>").
    static string localityNote(const string& machine, const string& remShell,
                               const string& userName="");
    static bool isSameDomain(const string& machine);

    // A path as one shell word, for command lines built here and by callers:
    // single-quoted, except that a leading ~ or ~/ stays bare so the remote
    // shell still expands it.  Windows user folders contain spaces.
    static string quotePath(const string& path);
    // The word quotePath(path) became once the local sh had read it: a
    // leading ~ or ~/ turned into $HOME (left as it is when HOME is unset or
    // empty, as dash does).  For a list of words that used to be such a line.
    static string localTilde(const string& path);
    // Runs $ECCE_HOME/bin/<program> (msgdialog, passdialog, hostkeydialog)
    // with args as they are: a prompt from a server needs no quoting.  Returns
    // the exit status, 127 if it did not start; out is its standard output.
    static int runDialog(const string& program, const std::vector<string>& args,
                         string& out);
    // A command for execbg() with VAR=value assignments in front:
    // execbg() puts nohup first and no shell reads the assignments, so
    // they go through env (the Windows bundle ships it).
    static string withEnv(const string& assignments, const string& command)
    {
      return assignments.empty() ? command : "env " + assignments + command;
    }
    // A pattern whose last component is a glob: the directory part quoted,
    // the last component left to the shell.
    static string quoteGlob(const string& pattern);
    static string whereami(void);

    // Runs command on an ssh machine only over a connection that is already
    // logged in (the OpenSSH master ECCE or the user's config shares). It
    // never logs in, never asks for a password and never uses libssh: false
    // when there is no such connection, the machine is local, or the command
    // fails. For background reads (#613) that must not cause a dialog.
    static bool execOnLiveLogin(const string& machine, const string& userName,
                                const string& frontendMachine,
                                const string& frontendBypass,
                                const string& shellPath, const string& command,
                                string& output, int timeoutSec = 20);


    // AuthCache belongs to the GUI thread (no locking; a change publishes
    // over JMS).  A login opened on another thread runs with a deferral:
    // the passwords it may need are looked up beforehand on the GUI thread,
    // and what it learns (accepted, refused) waits until that thread calls
    // applyDeferredPassCache().
    // Made on the GUI thread too: it keeps a copy of the cache for a login
    // that is handed to eccesshmaster.
    struct PassCacheDeferral {
      PassCacheDeferral();
      std::map<string, string> known;
      string cache;                     // AuthCache::pipeData() at that time
    };
    static void prefetchPassCache(PassCacheDeferral& d, const string& shell,
                                  const string& machine, const string& userName);
    static void deferPassCache(PassCacheDeferral* d);   // this thread; 0 ends
    static void applyDeferredPassCache();
    // The passwords eccesshmaster is given (AuthCache::pipeData's format).
    static string masterPassData();

private:
    // get/put for every overload: local cp, or SFTP for an ssh machine.
    static bool copyFiles(bool putFlag, string& errMessage,
                          const string& machine, const string& remShell,
                          const string& userName, const string& password,
                          const vector<string>& files, const string& toFile);
    static bool globFiles(const char** inFiles, char**& outFiles,int& numFiles);

    static const bool getPassCache(const string& shell, const string& machine,
                                   const string& userName, string& passBuf);
    static void  setPassCache(const string& shell, const string& machine,
                              const string& userName, const string& password);
    static void  forgetPassCache(const string& shell, const string& machine,
                                 const string& userName);


    bool p_connected;
    int p_timeout;           // seconds for execout(); <= 0 means none
    string p_shell;
    string p_machine;
    int p_port = 0;          // ssh port of p_machine; 0 leaves it to ~/.ssh/config
    string p_errMessage;
    bool p_loginCancelled = false;
    bool p_loginPrompted = false;
    bool p_loginRefused = false;
    bool p_loginUnreachable = false;
    bool p_timedOut = false;
    // execout() and, with lost given, execOnce().
    bool runCommand(const string& command, string& output,
                    const string& errorMessage, const int& timeout, bool* lost);
    bool p_shareLogin = false;
    string p_sharedLoginError;
    // Some short-lived control connections must not publish their SSH
    // password into the shared ECCE AuthCache.
    bool p_cachePassword = true;
    Transport* p_transport;  // null until a connection is made
    bool p_ssh;              // the Transport is a RemoteTransport
    string p_scriptPrefix;   // PATH/LD_LIBRARY_PATH setup for every script
    DirectTransport::Stream p_stream;
    RemoteStream* p_sshStream;

    bool sshConnect(const string& machine, const string& userName,
                    const string& password, const string& jumpHost = "");
    bool sshConnectLibssh(const string& machine, const string& userName,
                          const string& password, const string& jumpHost,
                          const string& masterEndpoint = "");
    bool startSshMaster(const string& ep, const string& machine,
                        const string& userName, const string& password,
                        const string& jumpHost);
    bool sshConnectOpenssh(const string& machine, const string& userName,
                           const string& jumpHost, const string& password,
                           bool* tryLibssh = 0);
    static bool useOpenssh(const string& machine, const string& userName,
                           const string& jumpHost);
    void adoptTransport(Transport* t);
    void noteLogin(bool ok, const string& userName);
    string passHost(const string& machine) const;
    bool sshHop(const string& hopMachine, const string& locShell,
                const string& userName, const string& password,
                const string& shellPath, const string& libPath,
                const string& sourceFile);
    bool importSourceFile(const string& sourceFile, const string& locShell,
                          bool loginShell, std::set<std::string>& changed);
    bool transferFile(bool putFlag, const string& local, const string& remote);
    static bool sshCopy(bool putFlag, const string& machine,
                        const string& remShell, const string& userName,
                        const string& password, const vector<string>& files,
                        const string& toFile, string& errMessage);
    static bool transportCopy(RemoteTransport* t, bool putFlag,
                              const vector<string>& files,
                              const string& toFile, string& errMessage);

}; // RCommand

#endif /* RCOMMAND_HH */
