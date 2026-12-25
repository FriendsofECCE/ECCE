#ifndef AUTHCACHE_H
#define AUTHCACHE_H

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>
  using std::string;
  using std::vector;

#include "util/JMSMessage.H"

class AuthTuple;

/**
 * Hands the logins to a program that is about to be started: the pipe exists
 * once this is made, so nobody else can take its name, and a thread writes it
 * for one reader within 10 s, as long as a reader waits for one.
 */
class AuthHandOver
{
  public:
    AuthHandOver(const string& pipeName, string data);
    ~AuthHandOver();       // the hand-over goes on by itself
    void wait();           // until it was read or given up
    void giveUp();         // the reader has ended or was never started
  private:
    AuthHandOver(const AuthHandOver&);
    AuthHandOver& operator=(const AuthHandOver&);
    std::shared_ptr<std::atomic<bool> > p_stop;
    std::thread p_thread;
};


/** 
 * Structure for holding username and password.  Useful because
 * when prompting, the user name can be changed so both may need
 * to be returned.
 */
struct BasicAuth 
{
  string m_user;
  string m_pass;
};


/**
  This class provides caching of the tuples of url, user, and password.
  */
class AuthCache 
{
  public:
    /** 
     * BEST_USER - match url but any user. Useful because $USER and dav user
     * don't necessarily match up.
     * EXACT_USER - must match exactly.
     */
    enum UserPolicy { EXACT_USER, ANY_USER};

    /**
     * NOTE BEST_URL implies EXACT_USER.
     * LAST_URL - always use last entry in cache
     * BEST_URL - match url minum realm
     */
    enum URLPolicy { EXACT_URL, BEST_URL, LAST_URL};

    static AuthCache& getCache();

    void setURLPolicy(AuthCache::URLPolicy policy);

    void flushCache();

        // Update matching passwords when data server password changes
    void changePass(const string& urlbase, const string& user,
                    const string& newpass);

    static string pipeName();

    /**
     * Session credential store.  See AuthCache.C for the rationale and
     * the security properties of the file.
     */
    static string sessionFile();
    static string sessionFileFor(const string& sessionKey);
    /** The data server login a TCP message broker is opened with. */
    static bool brokerCredential(const string& sessionKey,
                                 string& user, string& password);
    static void sessionClear();
    void sessionLoad();
    void sessionSave() const;
    bool sessionLookup(const string& url, const string& user,
                       const string& realm, string& pass) const;

    void pipeOut(const string& pipeName);
    // pipeOut in two halves: the cache is read on the thread that owns it,
    // the pipe (which waits for its reader) may be written on another.
    string pipeData() const;
    // Serialize the most recently used credential for each data-server root;
    // compute-host and unrelated server credentials are omitted.
    string pipeDataFor(const vector<string>& urls) const;
    // Import the existing pipeData format directly into this process. Use for
    // encrypted control-session handoff so credentials need not touch disk.
    bool pipeInData(const string& data, const vector<string>& allowedUrls);
    static void pipeOutData(const string& pipeName, const string& data);
    void pipeIn(const string& pipeName);
    // The pipe is made before its reader's program is started, and written
    // (pipeOutMade) or given up (dropPipe) after that.  false: don't write.
    static bool makePipe(const string& pipeName);
    void pipeOutMade(const string& pipeName);
    static void dropPipe(const string& pipeName);
#ifndef _WIN32
    // POSIX Gateway launches pass an inherited socketpair endpoint as
    // "socket:<fd>", so the auth handoff needs no FIFO rendezvous.
    void pipeOutSocket(int writeFd);
#endif
#ifdef _WIN32
    // The cache for a child process through an inherited anonymous pipe:
    // the child is given "-pipe handle:<n>" (a handle number, no secret)
    // and pipeIn() reads that handle.  writeHandle is closed here.
    void pipeOutHandle(void *writeHandle);
#endif
    void msgIn(const JMSMessage& msg, const string& callerID);
    static bool privateBroker();
    static void pipeClean(const string& pipeName);

    virtual BasicAuth *getAuthentication(const string& url, 
                                         const string& user,
                                         const string& realm="",
                                         int retryCount=1);

    virtual BasicAuth *getBogusAuthentication();

    virtual bool addAuthentication(const string& url, const string& user,
                                   const string& pass, const string& realm,
                                   const bool& publish);
    // In-memory only: no session-file persistence and no messaging broadcast.
    bool addTransientAuthentication(const string& url, const string& user,
                                    const string& pass, const string& realm="");

    virtual bool remove(const string& url, const string& user, 
                        const string& realm="");

    static BasicAuth *createBasicAuth(const string& user, const string& password);

    virtual int size() const;

    // Login name stored for the data server ref (scheme://host:port/), or "".
    static string sessionLoginFor(const string& ref);


  protected:
    AuthCache();
    virtual ~AuthCache();
    AuthCache(const AuthCache& rhs);
    string find(const string& url, const string& user,int retryCount);
    bool exists(const string& url, const string& user) const;
    int  index(const string& url, const string& user) const;
    string findBest(const string& url, string& user, int retryCount);
    string findAny(const string& url, string& user, int retryCount);
    string forMachine(const string& machine, const string& user,
                          int retryCount);

    string makeKey(const string& url, const string& realm) const;

    void addIt(const string& url,const string& user, const string& pass);
    bool addAuthenticationImpl(const string& url, const string& user,
                               const string& pass, const string& realm,
                               bool publish, bool persist);

    static bool sessionWorthy(const string& url);
    static void sessionRead(vector<AuthTuple>& stored);
    static void sessionReadFile(const string& path, vector<AuthTuple>& stored);

    static AuthCache  *p_singleton;
    UserPolicy         p_userPolicy;
    URLPolicy          p_URLPolicy;
    vector<AuthTuple*> p_memcache;
};
#endif
