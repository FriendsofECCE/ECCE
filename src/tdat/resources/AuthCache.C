#include "util/PosixCompat.H"
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include "util/WinPipe.H"
#endif
#include <sys/fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#ifndef _WIN32
#include <sys/socket.h>
#endif
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>

#include <algorithm>
#include <iostream>
#include <map>
#include <mutex>
  using std::cout;
  using std::endl;
#include <fstream>
  using std::ofstream;

#include "util/ErrMsg.H"
#include "util/Ecce.H"
#include "util/EcceURL.H"
#include "util/StringConverter.H"
#include "util/StringTokenizer.H"
#include "util/TempStorage.H"
#include "util/JMSPublisher.H"
#include "util/MqttLink.H"
#include "util/ServerList.H"

#include "tdat/RefMachine.H"
#include "util/SecureWipe.H"
#include "tdat/AuthCache.H"


//--------------------------------------------------------------------------
//                         Class AuthTuple
//--------------------------------------------------------------------------
struct AuthTuple
{
  string url;
  string user;
  string pass;
};



//----------------------------------------------------------------------------
// The cache class.
// Non- persistent cache not really supported
// The cache is a list ordered front to back with the most recently used
// credentials maintained at the front of the list.
//----------------------------------------------------------------------------
AuthCache *AuthCache::p_singleton = NULL;
// Doing this at static init time is too soon.
//AuthCache *AuthCache::p_singleton = new AuthCache();

AuthCache::AuthCache()
{
  p_userPolicy = ANY_USER;

  // Need to use BEST_URL because mod_dav is set up with lots of authentication
  // domains and we want to match even if that changes.  
  //p_URLPolicy = EXACT_URL;
  p_URLPolicy = BEST_URL;

  // Seed from the session credential store so that a process which was not
  // handed a -pipe at launch, or which was launched before anybody had
  // authenticated yet, still starts out holding this session's data server
  // credentials instead of prompting for them all over again.
  sessionLoad();
}

AuthCache::~AuthCache()
{
  flushCache();
}

void AuthCache::setURLPolicy(AuthCache::URLPolicy policy)
{
  p_URLPolicy = policy;
}

/**
 * Clear the in-memory cache.
 */
void AuthCache::flushCache()
{
  vector<AuthTuple*>::iterator it;
  for (it = p_memcache.begin(); it!=p_memcache.end(); it++) {
    delete (*it);
  }
  p_memcache.clear();
}


//--------------------------------------------------------------------------
//                      The session credential store
//--------------------------------------------------------------------------
//
// ECCE is several cooperating processes (gateway, organizer, builder,
// calced, ...) all talking WebDAV to the same per-user data server, and
// each one used to discover that server's password independently.  There
// were two sharing mechanisms and both are one-shot:
//
//   * a one-shot handoff to a child on its command line as "-pipe <name>".
//     POSIX Gateway launches use an inherited socketpair; remote launch
//     paths retain the FIFO/file handoff. Both carry the parent's cache at
//     the instant of launch and nothing learned later; and
//   * the "ecce_auth_changed" JMS broadcast published by
//     addAuthentication(), which only reaches processes already
//     subscribed at the moment it is sent.
//
// So the now-usual ordering -- gateway starts with an empty cache,
// immediately launches the Organizer (issue #93), and the user
// authenticates in the Organizer -- leaves anything started before that
// point with nothing, and anything started after it dependent on its
// parent having heard the broadcast.  What the user sees is being asked
// for the same password more than once in a session.
//
// The fix is to give the credential a home that does not depend on
// ordering: a small file in the user's own ECCE state directory, keyed by
// the session key (Ecce::sessionKey(), the MQTT session level too),
// created mode 0600, and deleted by
// ecce-gateway-stop / ecce-gateway-reap when the session's services go
// away.  Every process loads it when its AuthCache is constructed and
// rewrites it when it learns a credential, so sharing works in both
// directions and regardless of who started first.
//
// Security properties, stated plainly:
//
//   * The file holds the data server password in plaintext.  It is
//     created 0600 in $HOME/.ECCE -- the user's own directory on the
//     user's own machine.  Anyone able to read it can already read
//     everything else ECCE stores for that user and could equally attach
//     to any of these processes.  Same trust boundary as ~/.netrc,
//     ~/.pgpass or git's credential store.
//   * It is not a new exposure of the plaintext: the "-pipe" handoff
//     already carries the same password in the clear through a FIFO,
//     socketpair, or Windows pipe, as does the JMS broadcast.
//   * It is keyed by the session id (#233), so a second session -- on
//     another seat, or a second `ecce` on the same display -- does not
//     silently inherit another session's credentials.
//   * It does not outlive the session: ecce-gateway-stop and
//     ecce-gateway-reap remove it along with the port file.
//   * Only http/https credentials are stored.  Compute-machine
//     passwords (ssh/scp, which also pass through this cache) stay
//     memory-only; they are credentials for *other* hosts and
//     persisting them is not what this buys anything for.
//   * Nothing is written to a command line or to a log.  The password
//     never appears in ps; only ever the file's name.

/**
 * Path of the session credential store, or "" when this process has no
 * session to speak of (no ECCE_REALUSERHOME or ECCE_SESSION_ID in the
 * environment -- a batch-side tool, say).  Checks the environment
 * directly rather than calling Ecce::realUserPrefPath(), which is fatal
 * when ECCE_REALUSERHOME is unset and this runs from a constructor.
 */
string AuthCache::sessionFile()
{
  return sessionFileFor(Ecce::sessionKey());
}


// The key is file name material already (Ecce::sessionKey()).
string AuthCache::sessionFileFor(const string& sessionKey)
{
  const char *home = getenv("ECCE_REALUSERHOME");

  if (home == (const char*)0 || *home == '\0' || sessionKey.empty()) {
    return "";
  }
  return string(home) + "/.ECCE/authcache_" + sessionKey;
}


/**
 * The account a TCP message broker is opened with: this session's data
 * server login, as the gateway stored it when the user logged in.  The
 * account the session authenticated as (ECCE_SERVER_LOGIN) wins; else the
 * last one stored.
 */
bool AuthCache::brokerCredential(const string& sessionKey,
                                 string& user, string& password)
{
  vector<AuthTuple> stored;
  sessionReadFile(sessionFileFor(sessionKey), stored);
  if (stored.empty()) return false;

  const char *want = getenv("ECCE_SERVER_LOGIN");
  int pick = (int)stored.size() - 1;
  for (int idx = 0; want != (const char*)0 && idx < (int)stored.size(); idx++) {
    if (stored[idx].user == want) pick = idx;
  }
  user = stored[pick].user;
  password = stored[pick].pass;
  return !user.empty() && !password.empty();
}

// Registered when this object is linked, which every program that can hold
// a data server login does.
static struct BrokerCredentialRegistration {
  BrokerCredentialRegistration() { MqttLink::setCredentialProvider(AuthCache::brokerCredential); }
} s_brokerCredentialRegistration;


// The login a process other than the Organizer uses on an added server: the
// newest session store entry of that server (ServerList::loginFor).
string AuthCache::sessionLoginFor(const string& ref)
{
  // What a parent piped in (-pipe) first, then the session store.
  AuthCache& cache = getCache();
  for (size_t i = 0; i < cache.p_memcache.size(); i++)
    if (cache.p_memcache[i]->url.compare(0, ref.size(), ref) == 0 &&
        !cache.p_memcache[i]->pass.empty())
      return cache.p_memcache[i]->user;
  vector<AuthTuple> stored;
  sessionReadFile(sessionFile(), stored);
  string user;
  for (size_t i = 0; i < stored.size(); i++)
    if (stored[i].url.compare(0, ref.size(), ref) == 0 && !stored[i].pass.empty())
      user = stored[i].user;
  return user;
}

static struct AddedLoginRegistration {
  AddedLoginRegistration() { ServerList::setLoginProvider(AuthCache::sessionLoginFor); }
} s_addedLoginRegistration;


/**
 * Only data server (http/https) credentials belong in the session store.
 * The cache is keyed by makeKey() results, which begin with the protocol.
 */
bool AuthCache::sessionWorthy(const string& url)
{
  return url.compare(0, 7, "http://") == 0 ||
         url.compare(0, 8, "https://") == 0;
}


/**
 * Read the session store into the in-memory cache.  Entries already in
 * memory win: this only ever seeds, it never overwrites something this
 * process learned first hand.
 */
void AuthCache::sessionLoad()
{
  vector<AuthTuple> stored;
  sessionRead(stored);
  for (int idx = 0; idx < (int)stored.size(); idx++) {
    if (exists(stored[idx].url, stored[idx].user)) continue;
    addIt(stored[idx].url, stored[idx].user, stored[idx].pass);
  }
}


/**
 * Parse the session store.  Only http/https entries are returned, and a
 * missing or unreadable file is simply no entries.
 */
void AuthCache::sessionRead(vector<AuthTuple>& stored)
{
  sessionReadFile(sessionFile(), stored);
}


// A whole line without its newline.  A fixed buffer split a long url or
// password into two entries, both wrong.
static bool readLine(FILE *fp, string& line)
{
  char buf[1024];
  line.clear();
  while (fgets(buf, sizeof(buf), fp) != NULL) {
    line += buf;
    if (!line.empty() && line[line.length()-1] == '\n') {
      line.erase(line.length()-1);
      return true;
    }
  }
  return !line.empty();
}


void AuthCache::sessionReadFile(const string& path, vector<AuthTuple>& stored)
{
  if (path == "") return;

  FILE *fp = fopen(path.c_str(), "r");
  if (fp == NULL) return;

  string line;
  while (readLine(fp, line)) {
    while (line.length() > 0 &&
           (line[line.length()-1] == '\n' || line[line.length()-1] == '\r')) {
      line.erase(line.length()-1);
    }
    if (line == "") continue;

    // url|user|pass.  The password may itself contain '|', so split on
    // the first two separators only and keep the remainder verbatim --
    // note this is deliberately not StringTokenizer, which would drop
    // everything after a '|' in the password.
    string::size_type first = line.find('|');
    if (first == string::npos) continue;
    string::size_type second = line.find('|', first+1);
    if (second == string::npos) continue;

    AuthTuple tuple;
    tuple.url = line.substr(0, first);
    tuple.user = line.substr(first+1, second-first-1);
    tuple.pass = line.substr(second+1);

    if (!sessionWorthy(tuple.url)) continue;
    stored.push_back(tuple);
  }
  fclose(fp);
}


/**
 * Look the credential for url/user up in the session store AS IT IS NOW,
 * not as it was when this process loaded it.
 *
 * This is what lets a process that is already running pick up a password
 * another process has since learned -- the user changed it in another
 * window, or an administrator reset it and someone else has already typed
 * the new one -- when the "ecce_auth_changed" broadcast did not reach it.
 * Matches the way getAuthentication() does for a first try: the exact
 * url+realm key, then the same server with any realm (BEST_URL).
 */
bool AuthCache::sessionLookup(const string& url, const string& user,
                              const string& realm, string& pass) const
{
  vector<AuthTuple> stored;
  sessionRead(stored);

  string key = makeKey(url, realm);
  for (int idx = 0; idx < (int)stored.size(); idx++) {
    if (stored[idx].url == key && stored[idx].user == user &&
        stored[idx].pass != "") {
      pass = stored[idx].pass;
      return true;
    }
  }
  // Same server, any realm: the key with no realm is the server part
  // alone, so every realm-qualified key for that server starts with it.
  string server = makeKey(url, "");
  for (int idx = 0; idx < (int)stored.size(); idx++) {
    if (stored[idx].user == user && server != "" &&
        stored[idx].url.find(server) == 0 &&
        stored[idx].pass != "") {
      pass = stored[idx].pass;
      return true;
    }
  }
  return false;
}


/**
 * Write the http/https entries of the in-memory cache to the session
 * store.  Goes to a temporary file created 0600 and renamed into place,
 * so a concurrently starting process never reads a half-written file and
 * the real file is never momentarily world readable.
 */
void AuthCache::sessionSave() const
{
  string path = sessionFile();
  if (path == "") return;

  // Per-pid temporary name: several ECCE processes can learn the same
  // credential at once (the JMS broadcast reaches all of them), and a
  // shared temporary name would let one unlink the file another was
  // still writing.
  char suffix[32];
  sprintf(suffix, ".tmp.%d", (int)getpid());
  string tmpPath = path + suffix;
  // O_EXCL after an explicit unlink: refuse to follow anything left
  // behind at that name rather than writing a password through it.
  unlink(tmpPath.c_str());
  int fd = open(tmpPath.c_str(), O_WRONLY|O_CREAT|O_EXCL, S_IRUSR|S_IWUSR);
  if (fd == -1) return;
  // open()'s mode argument is masked by umask; make certain of 0600.
  if (fchmod(fd, S_IRUSR|S_IWUSR) != 0) {
    close(fd);
    unlink(tmpPath.c_str());
    return;
  }

  bool ok = true;
  for (int idx = 0; ok && idx < (int)p_memcache.size(); idx++) {
    AuthTuple *cur = p_memcache[idx];
    if (!sessionWorthy(cur->url)) continue;
    // A newline anywhere would corrupt the file.  Such a credential
    // cannot round trip through the FIFO format either, so skip it
    // rather than writing something that reads back wrong.
    if (cur->url.find('\n') != string::npos ||
        cur->user.find('\n') != string::npos ||
        cur->pass.find('\n') != string::npos) continue;

    string line = cur->url + "|" + cur->user + "|" + cur->pass + "\n";
    if (write(fd, line.c_str(), line.length()) != (ssize_t)line.length()) {
      ok = false;
    }
  }
  close(fd);

  if (!ok || renameReplace(tmpPath.c_str(), path.c_str()) != 0) {
    unlink(tmpPath.c_str());
  }
}


/**
 * Remove the session store.  The gateway shutdown scripts do this too;
 * this exists so the session boundary can also be enforced from inside
 * the app (Quit and Stop Server).
 */
void AuthCache::sessionClear()
{
  string path = sessionFile();
  if (path != "") {
    unlink(path.c_str());
  }
}


string AuthCache::pipeName()
{
#ifdef _WIN32
  // No FIFOs here: the name of a one-reader named pipe only this user can
  // open.  A plain word, because sh passes it on.
  const string name = WinPipe::randomName();
  return name.empty() ? name : "npipe:" + name;
#else
  // Use the child pid for generating a unique FIFO file name
  // Originally I was trying to do this under the user's preference
  // directory, but that is AFS here in EMSL and AFS doesn't support FIFO!
  string authPipeTemplate = TempStorage::getTempRootPath();
  authPipeTemplate += "/AuthPipe.XXXXXX";
  char *authPipeName = new char[authPipeTemplate.length() + 1];
  strcpy(authPipeName, authPipeTemplate.c_str());
  // Would really prefer it to just generate the name of the file rather
  // than creating it, but Linux doesn't have a recommended way of doing
  // that so just create and delete it to accomplish the same thing
  int fd = mkstemp(authPipeName);
  if (fd != -1) {
    // Get rid of file because it needs to be created as a FIFO
    close(fd);
    unlink(authPipeName);
  }

  string ret = authPipeName;

  return ret;
#endif
}


void AuthCache::pipeOut(const string& pipeName)
{
  string data = pipeData();
  pipeOutData(pipeName, data);
  secureWipe(data);
}

// Piece by piece: a sum of strings leaves copies of the password behind.
static void appendRow(string& data, const AuthTuple& t)
{
  data += t.url;
  data += '|';
  data += t.user;
  data += '|';
  data += t.pass;
  data += '\n';
}

string AuthCache::pipeData() const
{
  string data = StringConverter::toString(p_memcache.size()) + "\n";
  size_t size = data.size();
  for (size_t idx = 0; idx < p_memcache.size(); idx++)
    size += p_memcache[idx]->url.size() + p_memcache[idx]->user.size() +
            p_memcache[idx]->pass.size() + 3;
  data.reserve(size);
  for (size_t idx = 0; idx < p_memcache.size(); idx++)
    appendRow(data, *p_memcache[idx]);
  return data;
}

string AuthCache::pipeDataFor(const vector<string>& urls) const
{
  vector<const AuthTuple*> selected;
  vector<string> refs;
  refs.reserve(urls.size());
  for (size_t i = 0; i < urls.size(); ++i) {
    const string ref = EcceURL(urls[i]).getRef();
    if (!ref.empty()) refs.push_back(ref);
  }

  for (size_t r = 0; r < refs.size(); ++r) {
    for (size_t i = 0; i < p_memcache.size(); ++i) {
      const AuthTuple *entry = p_memcache[i];
      if (entry->url.compare(0, refs[r].size(), refs[r]) == 0) {
        selected.push_back(entry);
        break;
      }
    }
  }

  string data = StringConverter::toString(selected.size()) + "\n";
  for (size_t i = 0; i < selected.size(); ++i)
    data += selected[i]->url + "|" + selected[i]->user + "|" +
            selected[i]->pass + "\n";
  return data;
}

// Import a complete pipeData frame without creating a FIFO or temporary
// file. Parse and validate every row before changing the cache, so a partial
// or malformed network frame cannot leave a half-imported credential set.
bool AuthCache::pipeInData(const string& data,
                           const vector<string>& allowedUrls)
{
  if (allowedUrls.empty()) return false;
  vector<string> allowedRefs;
  for (size_t i = 0; i < allowedUrls.size(); ++i) {
    const string ref = EcceURL(allowedUrls[i]).getRef();
    if (!ref.empty()) allowedRefs.push_back(ref);
  }
  if (allowedRefs.empty()) return false;

  struct WipeString {
    string& value;
    ~WipeString() {
      secureWipe(value);
    }
    void clear() {
      secureWipe(value);
    }
  };
  string line;
  WipeString wipeLine = {line};
  size_t offset = 0;
  const auto nextLine = [&data, &offset, &line]() {
    if (offset > data.size()) return false;
    const size_t end = data.find('\n', offset);
    if (end == string::npos) {
      line.assign(data, offset, string::npos);
      offset = data.size() + 1;
    } else {
      line.assign(data, offset, end - offset);
      offset = end + 1;
    }
    return true;
  };
  if (!nextLine() || line.empty()) return false;
  char *end = NULL;
  errno = 0;
  long count = strtol(line.c_str(), &end, 10);
  const bool validCount = !errno && end != line.c_str() && *end == '\0';
  wipeLine.clear();
  if (!validCount || count <= 0 || count > 4096)
    return false;

  struct Entry {
    string url, user, pass;
    ~Entry() {
      secureWipe(pass);
    }
  };
  vector<Entry> entries;
  entries.reserve((size_t)count);
  for (long i = 0; i < count; ++i) {
    if (!nextLine()) return false;
    const string::size_type first = line.find('|');
    const string::size_type second = first == string::npos ? string::npos :
                                     line.find('|', first + 1);
    if (first == string::npos || second == string::npos || first == 0 ||
        second == first + 1 || second + 1 == line.size())
      return false;
    Entry e;
    e.url = line.substr(0, first);
    e.user = line.substr(first + 1, second - first - 1);
    e.pass = line.substr(second + 1);
    bool allowed = false;
    for (size_t r = 0; r < allowedRefs.size(); ++r) {
      const string& ref = allowedRefs[r];
      if (e.url.compare(0, ref.size(), ref) == 0 &&
          (e.url.size() == ref.size() || ref[ref.size()-1] == '/' ||
           e.url[ref.size()] == '/')) {
        allowed = true;
        break;
      }
    }
    if (!allowed) return false;
    entries.push_back(e);
    wipeLine.clear();
  }
  while (offset <= data.size()) {
    if (!nextLine()) break;
    const bool empty = line.empty();
    wipeLine.clear();
    if (!empty) return false;
  }

  for (size_t i = 0; i < entries.size(); ++i)
    addTransientAuthentication(entries[i].url, entries[i].user,
                               entries[i].pass);
  return true;
}

#ifdef _WIN32
// The pipes this process has made and not yet written.  On Windows a pipe
// exists only as long as its maker's handle, not as a name in a folder.
static std::mutex p_madeLock;
static std::map<string, HANDLE> p_made;

static HANDLE takeMade(const string& pipeName)
{
  std::lock_guard<std::mutex> guard(p_madeLock);
  const std::map<string, HANDLE>::iterator it = p_made.find(pipeName);
  if (it == p_made.end()) return INVALID_HANDLE_VALUE;
  const HANDLE h = it->second;
  p_made.erase(it);
  return h;
}
#endif

// To the one reader of a pipe makePipe() has made, within 10 s.
static void writePipe(const string& pipeName, const string& data,
                      const std::atomic<bool>* stop)
{
#ifdef _WIN32
  WinPipe::send(takeMade(pipeName), data, 10000, stop);   // closes it
#else
  {
    // O_NONBLOCK: open() fails at once while no reader has the pipe open, so
    // a child that never starts costs at most 10 s (pipeIn()'s timeout),
    // polled at 20 ms since the reader normally opens within milliseconds.
    int fd = -1;
    for (int it = 0; it < 500 && fd == -1 && !(stop && *stop); it++) {
      fd = open(pipeName.c_str(), O_WRONLY|O_NONBLOCK|O_CLOEXEC);
      if (fd == -1) usleep(20000);
    }
    if (fd != -1) {
      size_t off = 0;
      for (int waits = 0; off < data.size() && waits < 10000; ) {
        ssize_t n = write(fd, data.data() + off, data.size() - off);
        if (n > 0) off += (size_t)n;
        else if (n < 0 && errno == EAGAIN && !(stop && *stop)) { usleep(1000); waits++; }
        else break;
      }
      close(fd);
    } else {
      unlink(pipeName.c_str());   // the reader removes it otherwise
    }
  }
#endif
}

void AuthCache::pipeOutData(const string& pipeName, const string& data)
{
  // pipeName will be a unique name per invocation.  At most 10 s: a child
  // that never starts leaves nothing behind.
  if (makePipe(pipeName))
    writePipe(pipeName, data, 0);
}

bool AuthCache::makePipe(const string& pipeName)
{
#ifdef _WIN32
  if (pipeName.compare(0, 6, "npipe:") != 0) return false;
  const HANDLE h = WinPipe::offer(pipeName.substr(6));
  if (h == INVALID_HANDLE_VALUE) return false;
  std::lock_guard<std::mutex> guard(p_madeLock);
  p_made[pipeName] = h;
  return true;
#else
  return mkfifo(pipeName.c_str(), S_IRUSR|S_IWUSR) == 0;
#endif
}

void AuthCache::pipeOutMade(const string& pipeName)
{
  string data = pipeData();
  writePipe(pipeName, data, 0);
  secureWipe(data);
}

void AuthCache::dropPipe(const string& pipeName)
{
#ifdef _WIN32
  const HANDLE h = takeMade(pipeName);
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
#else
  unlink(pipeName.c_str());
#endif
}


AuthHandOver::AuthHandOver(const string& pipeName, string data)
  : p_stop(new std::atomic<bool>(false))
{
  const std::shared_ptr<std::atomic<bool> > stop = p_stop;
  if (AuthCache::makePipe(pipeName))
    p_thread = std::thread([pipeName, stop](string d) {
      writePipe(pipeName, d, stop.get());
      secureWipe(d);
    }, std::move(data));
  secureWipe(data);
}

AuthHandOver::~AuthHandOver() { if (p_thread.joinable()) p_thread.detach(); }
void AuthHandOver::wait() { if (p_thread.joinable()) p_thread.join(); }
void AuthHandOver::giveUp() { *p_stop = true; }


#ifndef _WIN32
void AuthCache::pipeOutSocket(int writeFd)
{
  string data = StringConverter::toString(p_memcache.size()) + "\n";
  for (size_t idx = 0; idx < p_memcache.size(); idx++) {
    AuthTuple *cur = p_memcache[idx];
    data += cur->url + "|" + cur->user + "|" + cur->pass + "\n";
  }

#ifdef SO_NOSIGPIPE
  int noSigPipe = 1;
  setsockopt(writeFd, SOL_SOCKET, SO_NOSIGPIPE,
             &noSigPipe, sizeof(noSigPipe));
#endif
  size_t sent = 0;
  while (sent < data.size()) {
#ifdef MSG_NOSIGNAL
    ssize_t n = send(writeFd, data.data() + sent, data.size() - sent,
                     MSG_NOSIGNAL);
#else
    ssize_t n = send(writeFd, data.data() + sent, data.size() - sent, 0);
#endif
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) break;
    sent += n;
  }
  close(writeFd);
}
#endif


#ifdef _WIN32
void AuthCache::pipeOutHandle(void *writeHandle)
{
  string data = StringConverter::toString(p_memcache.size()) + "\n";
  for (size_t idx = 0; idx < p_memcache.size(); idx++) {
    AuthTuple *cur = p_memcache[idx];
    data += cur->url + "|" + cur->user + "|" + cur->pass + "\n";
  }
  HANDLE h = (HANDLE)writeHandle;
  size_t done = 0;
  while (done < data.size()) {
    DWORD n = 0;
    if (!WriteFile(h, data.data() + done, (DWORD)(data.size() - done), &n, 0) ||
        n == 0)
      break;
    done += n;
  }
  CloseHandle(h);
}
#endif


/**
 * Remove a -pipe path once read, but only when it is what ECCE itself hands
 * over: a FIFO, or an AuthPipe.* file in this user's temp root.  A caller may pass any path (-pipe /dev/null, a file
 * of its own), and run as root an unconditional unlink would take a device
 * or someone's file with it.  lstat: a symlink is never followed.
 */
static void removeHandoffPath(const string& path)
{
  struct stat st;
  if (path.empty() || lstat(path.c_str(), &st) != 0) return;
#ifdef S_ISFIFO
  if (S_ISFIFO(st.st_mode)) {
    unlink(path.c_str());
    return;
  }
#endif
  if (!S_ISREG(st.st_mode)) return;
  string::size_type slash = path.find_last_of("/\\");
  string base = slash == string::npos ? path : path.substr(slash + 1);
  if (base.compare(0, 9, "AuthPipe.") != 0) return;
#ifndef _WIN32
  // Also this user's own, private, single-linked, and in the temp root
  // pipeName() uses (compared by inode, so spelling of the path is moot).
  // Windows has no inode numbers or owners to check; the name has to do.
  if (st.st_uid != geteuid() || (st.st_mode & 077) != 0 || st.st_nlink != 1)
    return;
  string dir = slash == string::npos ? "." : path.substr(0, slash);
  struct stat dst, rst;
  if (stat(dir.c_str(), &dst) != 0 ||
      stat(TempStorage::getTempRootPath().c_str(), &rst) != 0 ||
      dst.st_dev != rst.st_dev || dst.st_ino != rst.st_ino)
    return;
#endif
  unlink(path.c_str());
}


void AuthCache::pipeIn(const string& pipeName)
{
  if (pipeName.empty()) return;   // no safe name could be made
  FILE *fp = NULL;
  int it=0;
  string handed;                  // what a named pipe or FIFO brought
#ifdef _WIN32
  const bool named = pipeName.compare(0, 6, "npipe:") == 0;
  if (named) {
    WinPipe::receive(pipeName.substr(6), handed, 10000);
    it = 10;
  }
  if (pipeName.compare(0, 7, "handle:") == 0) {
    HANDLE h = (HANDLE)(uintptr_t)strtoull(pipeName.c_str() + 7, NULL, 10);
    int fd = _open_osfhandle((intptr_t)h, _O_RDONLY | _O_TEXT);
    fp = fd >= 0 ? _fdopen(fd, "r") : NULL;
    it = 10;   // nothing to wait for or remove
  }
#else
  bool socketArg = pipeName.compare(0, 7, "socket:") == 0;
  if (socketArg) {
    char *end = NULL;
    long fd = strtol(pipeName.c_str() + 7, &end, 10);
    if (end && *end == '\0' && fd >= 0 && fd <= 2147483647L) {
      fp = fdopen((int)fd, "r");
      if (fp == NULL) close((int)fd);
    }
  }
#endif
#ifdef _WIN32
  // Wait up to 10 seconds for the pipe to exist just in case the
  // child process is invoked first (e.g. launcher - > eccejobmaster)
  while (fp == NULL && it < 10 && (fp = fopen(pipeName.c_str(), "r"))==NULL) {
    it++;
    sleep(1);
  }
#else
  // A blocking fopen() of the FIFO waits for a writer with no limit, and
  // pipeOut() gives up after 10 s: an app that got here late (or whose
  // writer's non-blocking open never succeeded, as seen on macOS) hung
  // for good (#605).  Open without blocking and wait a bounded time.
  const int steps = 500;                      // 10 s at 20 ms
  int fd = -1;
  if (fp == NULL && !socketArg) {
    for (int s = 0; s < steps && fd < 0; s++) {
      fd = open(pipeName.c_str(), O_RDONLY | O_NONBLOCK);
      if (fd < 0) usleep(20000);                // not created yet
    }
    if (fd >= 0) {
      // Only a FIFO can return 0 before its writer has opened it; for a
      // file or device (-pipe /dev/null) 0 is a real end of data.
      struct stat st;
      bool fifo = fstat(fd, &st) != 0 || S_ISFIFO(st.st_mode);
      bool got = false, ended = false;
      char chunk[4096];
      for (int s = 0; s < steps; s++) {
        ssize_t n = read(fd, chunk, sizeof(chunk));
        if (n > 0) {
          if (handed.capacity() < handed.size() + n) {
            // By hand, so that the outgrown buffer is wiped.
            string more;
            more.reserve(2 * (handed.size() + n));
            more = handed;
            handed.swap(more);
            secureWipe(more);
          }
          handed.append(chunk, n);
          got = true;
          continue;
        }
        // 0 with data read: the writer closed.  0 before any data: no
        // writer yet.  EAGAIN: a writer, but nothing written yet.
        if (n == 0 && (got || !fifo)) { ended = true; break; }
        if (n < 0 && errno != EAGAIN && errno != EINTR) break;
        usleep(20000);
      }
      secureWipe(chunk, sizeof chunk);
      close(fd);
      if (!ended) secureWipe(handed);
    }
  }
  const bool named = fp == NULL;
  (void)it;
#endif
  // A writer that ended half way leaves fewer lines than it announced: a part
  // of the logins would look like wrong ones, so then none is taken.
  size_t handedAt = 0;
  if (named) {
    const long lines = std::count(handed.begin(), handed.end(), '\n');
    if (lines < 1 || handed[handed.size()-1] != '\n' ||
        strtol(handed.c_str(), NULL, 10) > lines - 1)
      secureWipe(handed);
  }
  auto nextLine = [&](string& line) -> bool {
    secureWipe(line);
    if (named) {
      const size_t nl = handed.find('\n', handedAt);
      if (nl == string::npos) return false;
      line.assign(handed, handedAt, nl - handedAt);
      handedAt = nl + 1;
      return true;
    }
    return fp != NULL && readLine(fp, line);
  };
  {
    string line;
    if (nextLine(line)) {
      int nlines = (int)strtol(line.c_str(), NULL, 10);
      for (int in=0; in<nlines; in++) {
        if (nextLine(line)) {
          const size_t a = line.find('|');
          const size_t b = a == string::npos ? a : line.find('|', a + 1);
          if (b == string::npos) continue;
          AuthTuple *tuple = new AuthTuple();
          tuple->url.assign(line, 0, a);
          tuple->user.assign(line, a + 1, b - a - 1);
          tuple->pass.assign(line, b + 1, string::npos);
          // The session store may already have supplied this url/user
          // when the cache was constructed. A duplicate is not merely
          // untidy: getAuthentication() walks the cache by retryCount,
          // so a second copy of the same credential burns one of the
          // three attempts WxDavAuth allows before it gives up. The
          // parent handing us this pipe is live, so where the two
          // disagree its value wins.
          int at = -1;
          for (int seen = 0; at < 0 && seen < (int)p_memcache.size(); seen++) {
            if (p_memcache[seen]->url == tuple->url &&
                p_memcache[seen]->user == tuple->user) {
              at = seen;
            }
          }
          if (at >= 0) {
            p_memcache[at]->pass = tuple->pass;
            delete tuple;
          } else {
            p_memcache.push_back(tuple);
          }
        } else
          break;
      }
    }
    secureWipe(line);
    secureWipe(handed);

    if (fp != NULL) fclose(fp);
  }
#ifdef _WIN32
  if (named) return;
#endif
  if (pipeName.compare(0, 7, "handle:") != 0 &&
      pipeName.compare(0, 7, "socket:") != 0)
    removeHandoffPath(pipeName);
}


/**
 * True when this session's message broker is the account's own mosquitto on
 * a Unix socket (local mode): only this user's processes can connect to it.
 */
bool AuthCache::privateBroker()
{
  if (getenv("ECCE_NO_MESSAGING") != NULL) return false;
  MqttLink& link = MqttLink::instance();
  return link.ensureConnected() && !link.config().socket.empty();
}


void AuthCache::msgIn(const JMSMessage& msg, const string& callerID)
{

  // already cached when the message is from the same app
  if (msg.getSender().getID() != callerID) {
    EcceURL url(msg.getProperty("url"));
    string pass;

    // A data server password comes from the session store (the sender
    // saved it before publishing); a compute machine's, which is never
    // stored, only with the message and only on the private broker.
    if (sessionLookup(url.getRef(), msg.getProperty("user"),
                      msg.getProperty("realm"), pass) ||
        (!sessionWorthy(url.getRef()) && privateBroker() &&
         (pass = msg.getProperty("auth")) != "")) {
      addAuthentication(url.getRef(), msg.getProperty("user"), pass,
                        msg.getProperty("realm"), false);
    }
  }
}


void AuthCache::pipeClean(const string& pipeName)
{
  if (pipeName != "") {
    FILE *fp = fopen(pipeName.c_str(), "r");
    if (fp != NULL) {
      string line;
      if (readLine(fp, line)) {
        int nlines = (int)strtol(line.c_str(), NULL, 10);
        for (int in=0; in<nlines; in++) {
          if (!readLine(fp, line))
            break;
        }
      }
      fclose(fp);
    }
    removeHandoffPath(pipeName);
  }
}


int AuthCache::size() const
{
  return p_memcache.size();
}


/**
 * The user has changed a password for a specific url/user so we need
 * to update our cache.
 */
void AuthCache::changePass(const string& urlbase, const string& user,
                           const string& newpass)
{
  vector<AuthTuple*>::const_iterator it;

  for (it = p_memcache.begin(); it!=p_memcache.end(); it++) {
    AuthTuple *cur = *it;
    if (cur->user==user && cur->url.find(urlbase)==0) {
      cur->pass = newpass;
    }
  }

  // The stored copy would otherwise still hand every later process the
  // password the user just replaced.
  sessionSave();
}

////////////////////////////////////////////////////////////////////////////
// Description
//  Looks up either compute server or data server passwords in the
//  current authentication cache.  
////////////////////////////////////////////////////////////////////////////
BasicAuth *AuthCache::getAuthentication
(
   const string& urlstr,
   const string& inituser,
   const string& realm,
   int retryCount
)
{
  BasicAuth *ret = NULL;
  string user = inituser;
  string pass = "";

  EcceURL url(urlstr);
  string machine = url.getHost();
  string protocol = url.getProtocol();

  RefMachine* machineReference = RefMachine::refLookup(machine);
  if (machineReference != (RefMachine*)0) {
    vector<string>* remshells = machineReference->remshells();

    int it, numShells = remshells->size();
    for (it=0; it<numShells && (*remshells)[it]!=protocol; it++);
    if (it < numShells)
      pass = forMachine(url.getRef(), user, retryCount);
  }

  if (pass == "") {
    string key = makeKey(urlstr, realm);
    pass = find(key, user, retryCount);

    /**
     * ANY_USER.  I think its a bit
     * confusing - the user doesn't know who they are authenticated as.
     */
    // Never for ssh: another user's password would be tried as this one's.
    if (pass=="" && p_userPolicy==ANY_USER && sessionWorthy(key)) {
      pass = findAny(key, user, retryCount);
    }

    if (pass=="" && p_URLPolicy==BEST_URL) {
      pass = findBest(key, user, retryCount);
    }

    // LAST_URL (the job store) widens only data-server lookups.  An ssh
    // password is offered to its own host[:port] and user alone (the exact
    // find above): sent to another sshd it would leak and be reported as a
    // wrong password there, so with none cached the login asks.
    if (pass=="" && p_URLPolicy==LAST_URL && ServerList::isAdded(url.getRef())) {
      // An added server: only its own credential, never another server's.
      const string server = makeKey(urlstr, "");
      for (size_t i = 0; i < p_memcache.size(); i++) {
        if (p_memcache[i]->user == user && p_memcache[i]->url.find(server) == 0) {
          pass = p_memcache[i]->pass;
          break;
        }
      }
    }
    // The session's own data server: its realm need not be the one the
    // password was cached under.
    if (pass=="" && p_URLPolicy==LAST_URL && sessionWorthy(key) &&
        !ServerList::isAdded(url.getRef())) {
      for (size_t i = 0; i < p_memcache.size(); i++) {
        if (sessionWorthy(p_memcache[i]->url)) {
          pass = p_memcache[i]->pass;
          break;
        }
      }
    }
  }

  if (pass != "") {
    ret = new BasicAuth();
    ret->m_user = user;
    ret->m_pass = pass;
  }

  return ret;
}

////////////////////////////////////////////////////////////////////////////
// Description
//  Return empty authentication because this should only be called in a
//  degenerate case (same user, same machine) so the password information
//  won't be used anyway.
////////////////////////////////////////////////////////////////////////////
BasicAuth *AuthCache::getBogusAuthentication()
{
  BasicAuth *ret = new BasicAuth();

  ret->m_user = "";
  ret->m_pass = "";

  return ret;
}

/////////////////////////////////////////////////////////////////////////////
// Description
//   Hack to use existing machine stuff
/////////////////////////////////////////////////////////////////////////////
string AuthCache::forMachine(const string& url, const string& user, int retryCount)
{
   string ret = "";
   AuthTuple *cur;
   int idx = 1;
   if (retryCount <= size()) {
      vector<AuthTuple*>::iterator it;

      for (it = p_memcache.begin(); it!=p_memcache.end();) {
         cur = *it;
         if (cur->url == url && cur->user == user) {
            if (retryCount == idx) {
               if (cur->pass.length() == 0) {
                  // erase(it) invalidates it, so it must be reseated from
                  // erase's return value rather than left to be reused by
                  // the loop's condition check.
                  it = p_memcache.erase(it);
                  delete cur;
               } else {
                  ret = cur->pass;
                  break;
               }
            } else {
               // only advance iterator if erase was not done
               it++;
               idx++;
            }
         } else {
           // only advance iterator if erase was not done
           it++;
         }
      }
   }
   return ret;
}


/**
 * Determine if an exact match for the given url and user exists in cache.
 */
bool AuthCache::exists(const string& url, const string& user) const
{
   bool ret = false;

   vector<AuthTuple*>::const_iterator it;
   for (it = p_memcache.begin(); it!=p_memcache.end(); it++) {
      AuthTuple *cur = *it;
      if (cur->url == url && cur->user == user) {
         ret = true;
         break;
      }
   }
   return ret;
}


/**
 * Determine if an exact match for the given url and user exists in cache.
 */
int AuthCache::index(const string& url, const string& user) const
{
   int ret = -1;
   vector<AuthTuple*>::const_iterator it;
   int idx = p_memcache.size()-1;
   for (it = p_memcache.begin(); it!=p_memcache.end(); it++) {
      AuthTuple *cur = *it;
      if (cur->url == url && cur->user == user) {
         ret = idx;
         break;
      }
      idx--;
   }
   return ret;
}



/**
 * Find exact match on user/url.
 */
string AuthCache::find(const string& url, const string& user, int retryCount)
{
   string ret = "";

   AuthTuple *cur;
   int idx = 1;
   if (retryCount <= size()) {
      vector<AuthTuple*>::iterator it;

      for (it = p_memcache.begin(); it!=p_memcache.end();) {
         cur = *it;
         if (cur->url == url && cur->user == user) {
            if (retryCount == idx) {
               if (cur->pass.length() == 0) {
                  // erase(it) invalidates it, so it must be reseated from
                  // erase's return value rather than left to be reused by
                  // the loop's condition check.
                  it = p_memcache.erase(it);
                  delete cur;
               } else {
                  ret = cur->pass;
                  break;
               }
            } else {
               // only advance iterator if erase was not done
               it++;
               idx++;
            }
         } else {
           // only advance iterator if erase was not done
           it++;
         }
      }
   }
   return ret;
}


/**
 * Find a match that considers the ulr string minus the realm that
 * is currently appended.
 * This is useful to avoid failures/reprompting if the same authentication
 * works for lots of realms.  Note that on mod_dav, each url can have
 * a unique realm name.
 */
string AuthCache::findBest(const string& url, string& user,
                           int retryCount)
{
   string ret = "";
   vector<AuthTuple*>::iterator it;
   int idx=1;

   AuthTuple *cur;
   for (it = p_memcache.begin(); it!=p_memcache.end();) {
      cur = *it;
      // Get server/port part (minus the realm)
      string server = cur->url;
      int pos = server.find('"');
      if (pos != string::npos) {
         server = server.substr(0,pos);
      }
      // Remote job control imports only credentials for this data-server
      // URL. Its Unix login can differ from the WebDAV login, so ANY_USER
      // may choose a different account for HTTP(S) URLs. Keep SSH strictly
      // bound to its original user and host.
      const bool anyDataServerUser = p_userPolicy == ANY_USER &&
                                     sessionWorthy(url) &&
                                     sessionWorthy(cur->url);
      if ((cur->user == user || anyDataServerUser) && url.find(server) == 0) {
         if (retryCount == idx) {
            if (cur->pass.length() == 0) {
               // erase(it) invalidates it, so it must be reseated from
               // erase's return value rather than left to be reused by
               // the loop's condition check.
               it = p_memcache.erase(it);
               delete cur;
            } else {
               ret = cur->pass;
               user = cur->user;
               break;
            }
         } else {
            it++;
            idx++;
         }
      } else {
         it++;
      }
   }
   return ret;
}



string AuthCache::findAny(const string& url, string& user, int retryCount)
{
   string ret = "";
   vector<AuthTuple*>::iterator it;
   int which = retryCount;
   int idx = 1;
   AuthTuple *cur;
   for (it = p_memcache.begin(); it!=p_memcache.end();) {
      cur = *it;
      if (cur->url == url) {
         if (which == idx) {
            if (cur->pass.length() == 0) {
               // erase(it) invalidates it, so it must be reseated from
               // erase's return value rather than left to be reused by
               // the loop's condition check.
               it = p_memcache.erase(it);
               delete cur;
            } else {
               user = cur->user;
               ret = cur->pass;
               break;
            }
         } else {
            it++;
            idx++;
         }
      } else {
         it++;
      }
   }
   return ret;
}


BasicAuth *AuthCache::createBasicAuth(const string& user, const string& password)
{
  BasicAuth *ret = new BasicAuth();
  ret->m_user = user;
  ret->m_pass = password;

  return ret;

}


/**
 * Add authentication to cache if a cache is being used.
 * If it already exists in the cache, it will be elevated to the most recent
 * entry.
 * When a password expires, it is in the cache but the value is incorrect
 * so we have to decide when to remove/replace it.
 */
bool AuthCache::addAuthentication
(
  const string& url,
  const string& user,
  const string& pass,
  const string& realm,
  const bool& publish
)
{
  return addAuthenticationImpl(url, user, pass, realm, publish, true);
}

bool AuthCache::addTransientAuthentication(const string& url,
                                           const string& user,
                                           const string& pass,
                                           const string& realm)
{
  return addAuthenticationImpl(url, user, pass, realm, false, false);
}

bool AuthCache::addAuthenticationImpl(const string& url,
                                      const string& user,
                                      const string& pass,
                                      const string& realm,
                                      bool publish, bool persist)
{
   bool ret = false;

   string key = makeKey(url, realm);
   int idx = index(key, user);
   if (idx < 0) {
      // Not found so just add it
      ret = true;

      // Always cache in memory even if disk cache
      addIt(key, user, pass);

   } else {
      if (idx != size()-1) {
         ret = true;
         //Found but we want it at the end
         // NOTE: Comment this whole block out to remove re-ordering
         // remove first so that it now will be at end of queue
         remove(url, user, realm);

         // Always cache in memory even if disk cache
         addIt(key, user, pass);

      } else {
         // Found it and its at the beginning but maybe the password changed
         vector<AuthTuple*>::iterator it = p_memcache.begin();
         AuthTuple *last = (*it);
         if (pass != last->pass) {
            ret = true;
            p_memcache.erase(it);
            // Always cache in memory even if disk cache
            addIt(key, user, pass);
         }
      }
   }

   // Persist for the rest of the session so that processes which start
   // later -- or which were already running and never heard the
   // broadcast below -- do not have to ask the user again.  Done on any
   // real change, not only on publish, so a process that learned the
   // credential over JMS also leaves the store correct if it happens to
   // be the first one to see it.
   if (ret && persist && sessionWorthy(key)) {
      sessionSave();
   }

   // ECCE_AUTHCACHE_NO_BROADCAST: tests run without a JMS session to publish to.
   if (ret && publish && getenv("ECCE_AUTHCACHE_NO_BROADCAST") == NULL) {
      JMSPublisher publisher("AuthCache");

      JMSMessage *msg = publisher.newMessage();
      msg->addProperty("url", url);
      msg->addProperty("user", user);
      msg->addProperty("realm", realm);
      // A compute machine's password stays out of the session store, so
      // without it in the message no other process learns it and every
      // Launcher asks again (#487).  Only over this account's private
      // Unix-socket broker; a TCP broker reaches other users and machines.
      if (!sessionWorthy(key) && privateBroker()) {
         msg->addProperty("auth", pass);
      }

      publisher.publish("ecce_auth_changed",*msg);
      delete msg;
   }

   return ret;
}


/**
 * Make the key into the cache.
 * The key currently consists of the server/port plus realm name.
 * In the past we kept the full url but that did not seem like the best
 * strategy for mod_dav with unique realms.
 */
string AuthCache::makeKey(const string& urlstr, const string& realm) const
{
   string ret;
   EcceURL url(urlstr);
   ret = url.getRef() + realm;
   return ret;
}



/**
 * Remove entry matching url, user, and realm.
 */
bool AuthCache::remove
(
  const string& url,
  const string& user,
  const string& realm
)
{
   bool ret = false;

   int size = p_memcache.size();
   vector<AuthTuple*>::iterator it = p_memcache.begin();
   string key = makeKey(url,realm);
   for (int idx=0; idx<size; idx++) {
      if (p_memcache[idx]->url == key && p_memcache[idx]->user == user) {
         delete (*(it+=idx));
         p_memcache.erase(it);
         ret = true;
         break;
      }
   }

   return ret;
}


/**
 * Add new entry to cache.
 * Currently, the cache has a hardwired size limit.  Once reached,
 * the oldest entry will be removed to make room for the new one.
 */
void AuthCache::addIt
(
  const string& url,
  const string& user,
  const string& pass
)
{
   AuthTuple *tuple = new AuthTuple();
   tuple->url = url;
   tuple->user = user;
   tuple->pass = pass;

   p_memcache.insert(p_memcache.begin(), tuple);
}



/**
 * Get singleton instance.
 */
AuthCache& AuthCache::getCache()
{
   if (p_singleton == NULL) {
      p_singleton = new AuthCache();
   }
   return *p_singleton;
}

