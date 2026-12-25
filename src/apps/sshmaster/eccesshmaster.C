// eccesshmaster: ECCE's connection master for the built-in ssh client
// (#1284, comm/SshMaster.H).  Started by the program that needs the shared
// login (Launch, Reconnect); logs in once with the usual dialogs, then
// serves channels to ECCE programs of the same user until ECCE is closed and
// no job is watched.
//
//   eccesshmaster -host H -port P -user U -jump J -endpoint EP -status FILE
//                 [-pipe AUTHPIPE] [-first EP] [-quiet 1] [-windows 1]
//
// -first: a further login of a route whose first one, at EP, is full.
// -quiet: with a key or not at all.  -windows: login 1 has seen ECCE open.

#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <string>
#include <thread>

#include "util/Ecce.H"
#include "util/SecureWipe.H"
#include "util/SessionLease.H"
#include "tdat/AuthCache.H"
#include "comm/DirectTransport.H"
#include "comm/RCommand.H"
#include "comm/SshMaster.H"
#include "comm/SshTransport.H"

using std::string;

static void setEnv(const char* name, const char* value)
{
#ifdef _WIN32
  _putenv_s(name, value);
#else
  setenv(name, value, 1);
#endif
}

// One sh word.  Not named quoted: std::quoted would be found as well.
static string shWord(const string& s)
{
  string q = "'";
  for (size_t i = 0; i < s.size(); i++)
    q += s[i] == '\'' ? string("'\\''") : string(1, s[i]);
  return q + "'";
}

static bool refuseAnswer(const string&, const string&, const string&, bool, string&)
{
  return false;
}
static bool refuseKey(const string&, const string&) { return false; }

// "" was refused.  Not told to the other programs: login n has done that.
static void keep(const string& host, const string& user, const string& pw)
{
  if (pw.empty()) RCommand::forgetPassCache("ssh", host, user);
  else AuthCache::getCache().addAuthentication("ssh://" + host, user, pw, "", false);
}

int main(int argc, char** argv)
{
  string host, user, jump, ep, status, pipe, first;
  int port = 0;
  bool quiet = false, windows = false;
  for (int i = 1; i + 1 < argc; i += 2) {
    const string k = argv[i], v = argv[i + 1];
    if (k == "-host") host = v;
    else if (k == "-port") port = atoi(v.c_str());
    else if (k == "-user") user = v;
    else if (k == "-jump") jump = v;
    else if (k == "-endpoint") ep = v;
    else if (k == "-status") status = v;
    else if (k == "-pipe") pipe = v;
    else if (k == "-first") first = v;
    else if (k == "-quiet") quiet = v == "1";
    else if (k == "-windows") windows = v == "1";
  }
  if (host.empty() || ep.empty()) {
    std::cerr << "usage: eccesshmaster -host H -port P -user U -jump J "
                 "-endpoint EP -status FILE [-pipe AUTHPIPE] [-first EP] "
                 "[-quiet 1] [-windows 1]" << std::endl;
    return 2;
  }
#ifndef _WIN32
  signal(SIGPIPE, SIG_IGN);
  signal(SIGHUP, SIG_IGN);
#endif
  SshMaster::writeStatus(status, "started");
  // The credentials first: the pipe's writer gives up after 10 s.
  if (!pipe.empty()) AuthCache::getCache().pipeIn(pipe);

  // Another master of this route is logging in or serving: use it.
  const auto until = std::chrono::steady_clock::now() + std::chrono::minutes(15);
  while (!SshMaster::lockRoute(ep)) {
    if (SshMaster::live(ep)) { SshMaster::writeStatus(status, "ok"); return 0; }
    if (std::chrono::steady_clock::now() >= until) {
      SshMaster::writeStatus(status, "failed\nanother eccesshmaster holds " + ep);
      return 1;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  if (SshMaster::live(ep)) { SshMaster::writeStatus(status, "ok"); return 0; }

  // This process is the master: its own connection is the login.
  setEnv("ECCE_SSH_MASTER", "serve");
  setEnv("ECCE_SSH_BACKEND", "libssh");
  if (!first.empty())
    setEnv("ECCE_PASSDIALOG_NOTE", ("The login to " + host + " is full: the server "
           "allows only a few sessions on each. ECCE opens one more. Your "
           "running jobs are not affected, also if you cancel.").c_str());
  if (quiet) {
    RCommand::authPromptHook = refuseAnswer;
    RCommand::hostKeyHook = refuseKey;
  }
  RCommand rc(host, "ssh", "bash", user, "", jump, "", "", "", "", port);
  SshTransport* t = rc.isOpen() ? rc.libsshTransport() : 0;
  const string theUser = user.empty() ? string(Ecce::realUser()) : user;
  // Login 1 hands its passwords to every further one, so it must know at
  // once which was refused and which was typed anew, before it is told how
  // this login went.  The link then keeps login 1 up: every program looks there.
  SshMaster::Conn link;
  string err;
  if (!first.empty() && link.open(first, err) && !quiet) {
    string pw, jpw, answer;
    RCommand::getPassCache("ssh", rc.passHost(host), theUser, pw);
    if (!jump.empty()) RCommand::getPassCache("ssh", jump, theUser, jpw);
    string req = "CACHE " + std::to_string(pw.size()) + " " +
                 std::to_string(jpw.size()) + "\n";
    req.reserve(req.size() + pw.size() + jpw.size());
    req += pw;
    req += jpw;
    // Longer than login 1 may be busy with a slow request.
    if (!link.writeAll(req) || !link.readLine(answer, 60000)) link.close();
    secureWipe(req);
    secureWipe(pw);
    secureWipe(jpw);
  }
  if (!t) {
    const char* kind = rc.loginCancelled() ? "cancelled" :
                       rc.loginRefused() ? "refused" :
                       rc.loginUnreachable() ? "unreachable" : "failed";
    SshMaster::writeStatus(status, string(kind) +
      (rc.passwordForgotten() ? SshMaster::kForgotten : "") + "\n" + rc.commError());
    return 1;
  }
  if (!first.empty() && !(link.isOpen() && link.writeAll("LINK\n"))) {
    SshMaster::writeStatus(status, "failed\nthe first login has ended");
    return 1;
  }
  std::cerr << "eccesshmaster: logged in to " << host << ", serving " << ep
            << std::endl;
  SshMaster::Hooks hooks;
  hooks.windowsOpen = SessionLease::windowsOpen;
  hooks.windowsSeen = windows;
  hooks.keyLogin = !rc.loginAnswered();
  hooks.takeCache = [&](const string& pw, const string& jpw) {
    keep(rc.passHost(host), theUser, pw);
    if (!jump.empty()) keep(jump, theUser, jpw);
  };
  // The first login starts the others: it has the password, if there is one,
  // and one place knows whether the question was already asked and refused.
  if (first.empty())
    hooks.startLogin = [&](int n, const string& st, bool noAsking,
                           bool windowsSeen, string& error) {
      const string p = AuthCache::pipeName();
      string prog = Ecce::ecceBinCommand("eccesshmaster");
#ifdef _WIN32
      for (size_t i = 0; i < prog.size(); i++) if (prog[i] == '\\') prog[i] = '/';
#endif
      const string script = "exec " + prog + " -host " + shWord(host) +
        " -port " + std::to_string(port) + " -user " + shWord(user) +
        " -jump " + shWord(jump) + " -endpoint " +
        shWord(SshMaster::extraEndpoint(ep, n)) + " -status " + shWord(st) +
        (noAsking ? string(" -quiet 1") : " -pipe " + shWord(p)) +
        (windowsSeen ? " -windows 1" : "") + " -first " + shWord(ep) + "\n";
      DirectTransport local;
      // A thread writes: the jobs on this login must not wait for the reader.
      std::unique_ptr<AuthHandOver> handOver;
      if (!noAsking)
        handOver.reset(new AuthHandOver(p, AuthCache::getCache().pipeData()));
      if (local.spawnDetached(script, error, st + ".log") >= 0) return true;
      if (handOver) handOver->giveUp();
      return false;
    };
  return SshMaster::serve(*t, ep, hooks, status);
}
