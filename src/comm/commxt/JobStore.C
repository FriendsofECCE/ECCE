//#define JSPERLTIMER
//#define JSDBTIMER
//#define BENCHMARK
#ifdef BENCHMARK
//#define DONT_STORE
#endif
///////////////////////////////////////////////////////////////////////////////
// SOURCE FILENAME: JobStore.C
//
//
// PURPOSE:
//  JobStore.C implements the client side of job monitoring.
//  It receives message blocks from eccejobmonitor running on the
//  compute server and processes them.  This includes parsing properties
//  into the database and sending messages to update other apps.
//
// DESCRIPTION:
//  (To be filled in later.)
///////////////////////////////////////////////////////////////////////////////

#include <stdlib.h> // exit
#include <stdio.h> // snprintf
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <algorithm>
#include <time.h>

#include <iostream>
  using std::cout;
  using std::endl;
  using std::ios;
#include <fstream>
#include <sstream>
  using std::ofstream;

#include "util/StalledRule.H"
#include "util/Ecce.H"
#include "util/ErrMsg.H"
#include "util/Preferences.H"
#include "util/PreferenceLabels.H"
#include "util/SFile.H"
#include "util/EcceURL.H"
#include "util/TDateTime.H"
#include "util/EcceException.H"
#include "util/TypedFile.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"
#include "util/ResourceUtils.H"
#include "util/StringTokenizer.H"
#include "util/DavException.H"
#include "util/MdAnalysisRun.H"

#include "util/JMSSubscriber.H"
#include "util/JMSMessage.H"
#include "util/JMSPublisher.H"

#include "tdat/AuthCache.H"
#include "tdat/RefMachine.H"
#include "tdat/DefaultDavAuth.H"
#include "tdat/ResultsFromCalc.H"
#include "dsm/IPropCalculation.H"

#include "dsm/MachinePreferences.H"
#include "dsm/JCode.H"
#include "dsm/TaskJob.H"
#include "dsm/UmbrellaWindows.H"
#include "dsm/EDSIFactory.H"
#include "dsm/ActivityLog.H"
#include "dsm/DavDebug.H"
#include "dsm/VDoc.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/EDSI.H" // MetaDataResult -- forward-declared elsewhere, need
                       // the full definition here to fill one in below.

#include "comm/RCommand.H"
#include "util/Filesystem.H"
#include "dsm/RunFolderCopy.H"
#include "comm/JobParser.H"
#include "comm/PropBatch.H"
#include "comm/JobFailureReason.H"
#include "comm/JobLogDates.H"
#include "comm/OutputCopyCheck.H"
#include "comm/CrestCheck.H"
#include "comm/HeldValues.H"
#include "tdat/TPerTab.H"
#include "tdat/Fragment.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintPick.H"
#include "tdat/GeomConstraintRules.H"
#include "tdat/GeomConstraintUse.H"
#include "tdat/GeomRestraint.H"
#include "tdat/LatticeDef.H"
#include "tdat/PropTSVecTable.H"
#include "tdat/TAtm.H"
#include "util/JobProgress.H"
#include "dsm/ICalculation.H"
#include "dsm/MdTrace.H"
#include <map>
#include <memory>
#include "comm/QueueWait.H"
#include "util/WaitingJobs.H"


//
// types
//
typedef struct _FileInfoStruct
{
  int                     callCount;
  bool                    dbStoreContents;
  bool                    dbStoreName;
  string                  fileName;
  string                  parseType;
  struct _FileInfoStruct* next;
} FileInfoStruct;

typedef struct
{
  int             count;
  FileInfoStruct* list;
} FileListStruct;

// Each named file's size on the compute host, from the monitor's file
// message (-1 or absent: an older monitor that does not send it).
static std::map<string, long long> gHostSize;
// The sizes were read from the run folder after the job ended, so they also
// hold for a file that the code rewrote or removed after the monitor's message.
static bool gHostSizeFinal = false;
// Files in the run folder from before the launch that this job left alone.
static std::map<string, long long> gEarlier;
// Those of them that were stored.
static vector<string> gMaybeOld;
// The copy failed and the host could not be asked what it has.
static bool gCopyFailed = false;
static bool copyOutputs(const vector<string>& files, const string& calcdir,
                        string& err, bool newLogin = true);

enum LogModeJobStore
{
  LOGMODE_YES,              //Do log.
  LOGMODE_REMOVE_IF_OK,     //Do log, but remove if no errors.
  LOGMODE_NO,               //Do not log. 
  LOGMODE_UNKNOWN
};

//
// function prototypes
//
void calcLoad(void);
JobParser* jobparserGet(void);
void calcPutOutFileName(const string& fileName, const string& parseType);
bool calcStoreData(string parseType, int callCount,
                   const char* data, bool fromFile,
                   bool quiet = false);
void calcUpdateState(ResourceDescriptor::RUNSTATE state);
int cleanup(int exitStatus);
static void propertiesStorePending();
static void noteNotStored(const string& name, const string& why);
static string storedName(const string& name);
static string maybeOldNote(size_t most);
static void forgetNotStored(const string& name);
static string oneLine(string text);
static void resultsFileStore();
string unsuccessfulReason(int status);
string gensubLogReason(const string& outputFilePath);
void recordStatusReason(const string& reason);
void queueWaitStore(const string& text);
void configRead(const string& fileName);
void envRead(void);
void fail(const char* name, const string& msg);
void fileAdd(int callCount, bool dbStoreContents,
             bool dbStoreName, string fileName, string parseType);
void goodbye(int exitStatus);
void init(void);
void initCache(void);
void initConn(void);
void initMon(void);
void initDAV(void);
void convertToNewlines(char* data);
void interactProperty(char* propData, char seqCode);
void interactStatus(char* statusData);
static bool gKilledLocally = false;   // ecce_ejs_kill: leave the remote alone
static bool gStateReported = false;   // the monitor has sent a job status
void interactUp(char* upData);
void interactError(char* errorData);
void interactFile(char* fileData);
void interactNode(char* nodeData);
void interactGetOutput(void);
void interactGetFiles(void);
static void mdAnalysisFallback(bool parsedMd);
void getJobMonitorInput(int fid);
void restart(const char* name, const string& msg);
void restartSystem(const char* name, const string& msg);
void park(const char* name, const string& msg, int exitStatus);
static bool parkAndWait(const string& why);
void setTimeout(const unsigned long& seconds);
void handleSignal(int signalValue);
void handleTimeout(unsigned long milliseconds);
void dispatchSignals(void);
extern "C" void signalHandler(int signalValue);
void initSignals();

string logModeJobStoreToString(LogModeJobStore mode);
LogModeJobStore logModeJobStoreValue(string& mode);

void logActivityBundle(const string& activities);
void logInfo(const char* event, const string& msg);
void logMessage(const char* event, const string& msg);
void logErr(const char* event, const string& msg);
void logPrint(const ActivityLog::EventType type,
              const char* event, const string& msg);
char* firstToken(char* data);
char* nextToken(void);
const char* strErrno(void);
string localDirectory(void);

// Messaging functions
void initMessaging(void);
void exitMessaging(void);
void msgDispatch(void);
void ejsKillMCB(JMSMessage& msg);
void calcRenamedMCB(JMSMessage& msg);
void calcRemovedMCB(JMSMessage& msg);
void authMCB(JMSMessage& msg);
void ecceExitMCB(JMSMessage& msg);
void sendNotify(const char* op, const string& key1="", const string& name = "",
                const string& key2 = "", const string& value = "");
void interactProgress(char* text);
void progressStore(bool force);
void progressClear(void);
void contactStore(const string& value);
void contactLost(void);
void contactHeard(void);
void contactInit(void);
void reconnectAfterSilence(void);

// Messaging state
static JMSSubscriber *vsubscriber = 0;
static int vMsgFd = -1;     // subscriber's wake-up pipe, -1 when closed

// communication protocol constants
static const char* MSG_TYPE_E_INFO  = "info";
static const char* MSG_TYPE_E_WARN  = "warn";
static const char* MSG_TYPE_E_FATAL = "fatal";
static const char* MSG_TYPE_F_PROP  = "prop";
static const char* MSG_TYPE_F_JOF   = "output";
static const char* MSG_TYPE_F_SCHED = "sched";
static const char  MSG_BLOCK_1_OF_N = '1';
static const char  MSG_BLOCK_M_OF_N = '2';
static const char  MSG_BLOCK_N_OF_N = '3';
static const char  MSG_BLOCK_1_OF_1 = '0';
static const int   MAX_BLOCK_LENGTH = 2048;

// timeouts and retries
static const int   MAX_READ_TRIES = 100;
static const unsigned long PROCESS_TIMEOUT_MILLISECONDS = 1800000; // 30 minutes
// Silence from the monitor (#284): after gContactSeconds the Organizer is
// told the job is out of contact; after the read timeout this store hands
// back to eccejobmaster for a fresh connection.  Both set in contactInit().
static unsigned long readTimeoutMilliseconds = 180000;
static int gContactSeconds = 60;
static bool gContactLost = false;
static time_t gLastHeard = 0;                 // wall clock, for the Organizer
// Stalled (#769): a note on a running job whose output stopped growing.
static StalledRule gStallRule;
static bool gStalled = false;
static string gStepKey;
static void stallLimits(void);
static void stallStrip(string& snapshot);
static struct timespec gLastHeardMono = {0, 0};

// file names
static const char* programName = "eccejobstore";

// global variables
static RCommand* remoteconn = 0;
static RCommand* localconn = 0;
static int gWorkerStartupFd = -1;
static string gWorkerStartupLog;
static int fdesc;
static TaskJob* calculation = 0;
static JobParser* jobparser = 0;
static bool restartFlag = false;
static bool doneFlag = false;
static bool filesFlag = false;
static string nodeForRestart = "";
static string tmpStorage;
static string bookmarkFileName;
static FileListStruct filesToGet;
static bool logIsOpen = false;
static int logNumErrors = 0;
static string parseIn;
static LogModeJobStore logModeJobStore;
// Self-pipe: the handler writes the signal number, the event loop reads
// it, so handlers run outside signal context (signalfd is Linux-only).
static int sigPipe[2] = {-1, -1};
// One pending timeout; 0 = none.  Monotonic, so clock changes do not fire it.
static unsigned long timeoutMilliseconds = 0;
static struct timespec timeoutDeadline;
static ResourceDescriptor::RUNSTATE endState=ResourceDescriptor::STATE_ILLEGAL;

// The numeric gensub exit code (211/221/231/other) behind the most recent
// STATE_UNSUCCESSFUL, 0 if the job hasn't gone unsuccessful.  Recorded by
// interactStatus() the instant the code is seen -- before the calc's own
// output file has been fetched back from the compute server, which
// happens later in run() -- so cleanup() can look for something more
// specific once that file is actually on disk (see gensubLogReason()).
static int gUnsuccessfulStatus = 0;

// Name of the queue system's stderr file when the monitor sent one.
static string gSchedulerErrFile;

// From the monitor's status message ("305 state=TIMEOUT end=<ISO>Z"): the
// scheduler's end state when it ended the job, and its end time (UTC ISO)
// when it knows one.  The latter dates a job whose script never got to
// write "Completed Job".
static string gSchedState;
static long gSchedEndTime = -1;

// Same idea as gUnsuccessfulStatus, for the STATE_FAILED/STATE_SYSTEM_FAILURE
// paths (fail()/restart()/restartSystem()): they already have a specific,
// human-written reason in hand (their own msg argument) at the point they
// call calcUpdateState() -- no output file or code to consult, unlike the
// gensub-detected STATE_UNSUCCESSFUL case above.
static string gFailReason;

// The job is gone with status 302 and nobody cancelled it in ECCE.
static bool gStatusUnavailable = false;

// What could not be written into the calculation, as "name (reason)": the
// data are then incomplete, which the end state must say (#1479).
static vector<string> gNotStored;
// The dates of the end, written again with the state when that is retried.
static string gStartDate;
static string gEndDate;

static string lastRestartFileName = "";
static int lastRestartCallCount = 0;

// The latest progress snapshot (#284) and the one last stored with the
// calculation.  Storing is a metadata write on the data server, so it
// happens at most every PROGRESS_STORE_SECONDS and once at the end;
// the broker gets every snapshot (the monitor sends at most one a second).
static string gProgress;
static string gProgressStored;
static time_t gProgressStoredAt = 0;
static const int PROGRESS_STORE_SECONDS = 10;

// Used for storing status information which
// will be saved as meta data for the calculation task 
static string eccejoblog = "";
static bool ecceJobLogAll = false;

// configuration parameters
static string cpConfigFileName;
static string cpCalcURL;
static string cpCodeName;
static string cpJobId;
static string cpRemoteDir;
static string cpServerRef;
static string cpServerName;
static string cpRemoteShell;
static string cpLocalShell;
static string cpUserName;
static string cpImportDir;
// Re-parse of the stored outputs: properties are replaced, but run state,
// dates, status reason and the run log stay as the real run left them.
static bool gReparse = false;
// An import or re-parse reads finished files in a scratch copy: there is no
// job to come back to, so it is never parked for a later catch-up and it
// ends with the session that started it (#1094).
static bool localParse(void) { return gReparse || !cpImportDir.empty(); }
static string cpMdStoreTrj;
static string cpRxnMetadynamicsTask;
// Space-separated wildcard patterns the launch found in the deck (a CP2K
// &PDOS or cube section); copied back in addition to the generic list.
static string cpExtraPatterns;

void jobstore_set_startup_channel(int fd, const string& logFile)
{
  gWorkerStartupFd = fd;
  gWorkerStartupLog = logFile;
}

static bool detachWorkerProcess(const string& logFile)
{
#ifdef _WIN32
  (void)logFile;
  return false;
#else
  bool detached = setsid() >= 0;
  int nullFd = open("/dev/null", O_RDONLY);
  int logFd = open(logFile.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0600);
  detached = detached && nullFd >= 0 && logFd >= 0;
  if (detached && dup2(nullFd, STDIN_FILENO) < 0) detached = false;
  if (logFd >= 0) {
    if (dup2(logFd, STDOUT_FILENO) < 0 ||
        dup2(logFd, STDERR_FILENO) < 0) detached = false;
    if (logFd > STDERR_FILENO) close(logFd);
  }
  if (nullFd >= 0) close(nullFd);
  return detached;
#endif
}

#ifdef JSPERLTIMER
ETimer perlTimer;
#endif
#ifdef JSDBTIMER
ETimer dbTimer;
#endif

void jobstore_main(RCommand* rconn, const string& jobId,
                   const string& configFileName, const bool& restart)
{
  remoteconn = rconn;
  cpJobId = jobId;
  cpConfigFileName = configFileName;
  restartFlag = restart;

  Ecce::initialize();

  // initialize everything but DB
  DavDebug::setDebugContext(DavDebug::defaultPath("davjobstore").c_str());

  DefaultDavAuth authhandler;
  EDSIFactory::addAuthEventListener(&authhandler);

  init();

  // connect to server
  initConn();

  initDAV();

  initSignals();

  // invoke eccejobmonitor
  initMon();

  // establish local RCommand connection for property parsing scripts
  initCache();

  // initialize Messaging and DAV after remote connection to avoid RCommand
  // hanging on initial connection.  This appears to be some kind of
  // resource allocation problem (fd's?) where expect trashes over what
  // Messaging and DAV allocate whereas Messaging and DAV don't trash what
  // expect allocates.  
  // 5/3/2002 - Don't know if this comment is relevent to new messaging
  // sytstem or not.
  initMessaging();

  // A new run starts without the last run's progress; a restarted job
  // store keeps it until the monitor sends more.
  if (!restartFlag)
    progressClear();

  // The parsed results are replaced, not added to: a property the new
  // parse no longer finds must not stay behind.
  if (gReparse && calculation)
    calculation->removeProperties();

  // A restart after a monitor error or a park sets the state back to
  // submitted; one after silence left the job running, which it stays
  // until the monitor reports otherwise (#284).
  if (restartFlag && calculation &&
      calculation->getState() != ResourceDescriptor::STATE_RUNNING)
    calcUpdateState(ResourceDescriptor::STATE_SUBMITTED);

  // cache store command args since storeProperty is called so often
  jobparser->cacheParseArgs(tmpStorage);

  // receive the output of the calculation
  logMessage("eccejobmonitor",
             "Receiving calculation output from eccejobmonitor"); 
  interactGetOutput();

  // issue a ctrl-C to break out of jobmonitor if necessary
  // this is commented out because it seems to work fine without it,
  // but just in case I need to revert, I'll leave it
  //(void)remoteconn->exec("\003"); 

  // mpp2 MD monitoring requires restart of ejm on the head compute node for
  // access to parse files
  if (nodeForRestart != "") {
    // hop to nodeForRestart
    initConn();

    // invoke eccejobmonitor, this time on head compute node
    initMon();

    // receive the output of the calculation
    string msg = "Receiving calculation output from eccejobmonitor "
                 "started on head compute node " + nodeForRestart;
    logMessage("eccejobmonitor", msg);

    interactGetOutput();

    // issue a ctrl-C to break out of jobmonitor if necessary
    // this is commented out because it seems to work fine without it,
    // but just in case I need to revert, I'll leave it
    //(void)remoteconn->exec("\003"); 
  }

  if (filesFlag)
    interactGetFiles();

#ifdef JSPERLTIMER
cout << "total JobParser::storeProperty perl parsing time (" << perlTimer.elapsedTime() << ")" << endl;
#endif
#ifdef JSDBTIMER
cout << "total JobParser::storeProperty DAV storage time (" << dbTimer.elapsedTime() << ")" << endl;
#endif

  propertiesStorePending();
  resultsFileStore();

  // clean up everything; 0 unless the end state could not be stored
  exit(cleanup(0));
}

// Keep a server-owned monitor independent of the short-lived SSH control
// process. jobstore_main exits with a status that tells its supervisor
// whether to restart; isolate every run so that exit cannot end this loop.
void jobstore_supervisor(RCommand* initialConnection, const string& jobId,
                         const string& configFileName,
                         const string& logFileName, int startupFd,
                         bool restartFirst)
{
  int maxRuns = 25;
  const char *configuredRuns = getenv("ECCE_JOB_MAXCONNECTS");
  if (configuredRuns) {
    const int value = atoi(configuredRuns);
    if (value > 0) maxRuns = value;
  }

  bool restart = restartFirst;
  for (int run = 0; run < maxRuns; ++run) {
    int monitorReady[2] = {-1, -1};
    const bool waitForLogin = startupFd >= 0 && run == 0;
    if (waitForLogin && pipe(monitorReady) != 0) {
      const char failed = 'E';
      (void)write(startupFd, &failed, 1);
      close(startupFd);
      startupFd = -1;
      break;
    }
    const pid_t child = fork();
    if (child < 0) {
      if (monitorReady[0] >= 0) close(monitorReady[0]);
      if (monitorReady[1] >= 0) close(monitorReady[1]);
      if (startupFd >= 0) {
        const char failed = 'E';
        (void)write(startupFd, &failed, 1);
        close(startupFd);
        startupFd = -1;
      }
      ofstream log(logFileName.c_str(), ios::app);
      if (log) log << "unable to fork jobstore monitor; stopping supervisor"
                   << endl;
      break;
    }
    if (child == 0) {
      if (waitForLogin) {
        close(monitorReady[0]);
        jobstore_set_startup_channel(monitorReady[1], logFileName);
      }
      // Reuse the authenticated submit connection for the first monitor.
      // Later runs create a fresh connection with this user's transient
      // AuthCache. If that is insufficient, jobstore's existing recovery
      // path parks the job for login instead of resubmitting it.
      jobstore_main(restart ? (RCommand*)0 : initialConnection,
                    jobId, configFileName, restart);
      _exit(0);
    }

    bool startupFailed = false;
    if (waitForLogin) {
      close(monitorReady[1]);
      char workerReady = 0;
      ssize_t count;
      do { count = read(monitorReady[0], &workerReady, 1); }
      while (count < 0 && errno == EINTR);
      close(monitorReady[0]);

      bool detached = count == 1 && workerReady == 'R' &&
                      detachWorkerProcess(logFileName);
      const char ready = detached ? 'R' : 'E';
      (void)write(startupFd, &ready, 1);
      close(startupFd);
      startupFd = -1;
      startupFailed = !detached;
      if (startupFailed) kill(child, SIGTERM);
    }

    int status = 0;
    pid_t waited;
    do { waited = waitpid(child, &status, 0); }
    while (waited < 0 && errno == EINTR);

    int code = 2;
    if (waited == child && WIFEXITED(status)) code = WEXITSTATUS(status);
    {
      ofstream log(logFileName.c_str(), ios::app);
      if (log) log << "jobstore run " << run << " exited with status "
                   << code << endl;
    }

    if (startupFailed) break;

    // Match eccejobmaster: success, terminal failure, and parked waiting for
    // login are final. Lost-monitor status 4 and unexpected failures restart.
    if (code == 0 || code == 3 || code == 5 || run + 1 >= maxRuns) break;
    restart = true;
    sleep(15);
  }
}


string logModeJobStoreToString(LogModeJobStore mode)
{
  string ret;

  if (mode == ::LOGMODE_YES )
    ret = "yes";
  else if (mode == ::LOGMODE_NO)
    ret = "no";
  else if (mode == ::LOGMODE_REMOVE_IF_OK)
    ret = "rmifok";

  return ret;
}


LogModeJobStore logModeJobStoreValue(string& mode)
{
  LogModeJobStore ret;

  if (mode.find("yes")!=string::npos || mode.find("true")!=string::npos)
    ret = ::LOGMODE_YES;
  else if (mode.find("no")!=string::npos || mode.find("false")!=string::npos)
    ret = ::LOGMODE_NO;
  else if (mode.find("rmifok") != string::npos)
    ret = ::LOGMODE_REMOVE_IF_OK;
  else 
    ret = ::LOGMODE_UNKNOWN;
  return ret;
}


// ------------------------------------------------------------------------- //
// Retrieve the calculation from the database.
// ------------------------------------------------------------------------- //
void calcLoad(void)
{
  EcceURL loadTmp(cpCalcURL);

  // GDB 9/6/02
  // This fixes a nasty bug where eccejobstore will fail to authenticate
  // if you have never started another app like builder (the first thing
  // you do when you run Ecce for a new install is import a calc is the
  // biggee) and you run jobstore.  It fails down the line (actually just
  // goes out to lunch forever) when accessing the calculation due to
  // authentication failing.  This fix causes it to use any password for
  // the server that at least matches the user name.
  AuthCache& auth = AuthCache::getCache();
  auth.setURLPolicy(AuthCache::LAST_URL);

  calculation = dynamic_cast<TaskJob*>(EDSIFactory::getResource(loadTmp));

  if (!calculation) {
    string errMsg = "EDSIFactory::getResource(" + cpCalcURL + ") failed";
    fail("DAV Server", errMsg);
  }

  if (logModeJobStore!=::LOGMODE_NO && !gReparse) {
    // don't start a new job log when it is a restart
    if (restartFlag) {
      logIsOpen = true;
      logMessage("Appending to job log after monitoring restart of calculation",
                 calculation->getURL().toString());
    } else {
      if (calculation->startJobLog("eccejobstore")) {
        logIsOpen = true;
        logMessage("Job log started for calculation",
                   calculation->getURL().toString());
        logMessage("eccejobstore running on client",
                   RCommand::whereami());
      } else
        logErr("DAV Server", "Could not open job log");
    }
  }
}

// ------------------------------------------------------------------------- //
// Retrieve the jobparser.
// ------------------------------------------------------------------------- //

JobParser* jobparserGet(void)
{
  EcceURL loadTmp(cpCalcURL);
  JobParser* ret = new JobParser(loadTmp);
  if (!ret) {
    string errMsg = "Failed to create JobParser for " + cpCalcURL;
    fail("Property Parser", errMsg);
  }
  return ret;
}


/**
 * Record an output file name in the database.  If there is a parse type, 
 * publish an "ecce_url_property_data" message (file contains property data)
 */
void calcPutOutFileName(const string& fileName, const string& parseType)
{ 
  string outputFile = tmpStorage + "/" + fileName; 
  string key, value;
  // A file that did not arrive, or arrived empty although the host has
  // data, is not stored: it would replace any earlier copy with nothing.
  {
    long long local = OutputCopyCheck::localSize(outputFile);
    std::map<string, long long>::const_iterator h = gHostSize.find(fileName);
    long long host = h == gHostSize.end() ? -1 : h->second;
    if (local < 0 || (local == 0 && host > 0)) {
      logErr("File Copy", fileName + " not stored: " +
             (local < 0 ? string("it did not arrive")
                        : "it arrived empty, the compute host has " +
                          OutputCopyCheck::sizeText(host)));
      return;
    }
  }
  ifstream ifs(outputFile.c_str(), ios::in | ios::binary);
  VDoc *vdoc = EDSIFactory::getVdoc(calculation->getURL());
  if (vdoc != 0) {

    // Get suffix mappings and see if there is a match
    // If a match is found then rename fileName
    // so that when stored on dav server it will be correctly
    // mime-typed.
    const string newFileName = storedName(fileName);

    try {
       if (calculation->putOutputFile(newFileName, &ifs)) {
          forgetNotStored(newFileName);
          // GDB 2/26/13  Sending out this property message can result in non-
          // XML data based being run through the XML parser resulting in a
          // crash.  This came up with parsing the meta.dat file data from
          // a condensed phase metadynamics calculation, but no idea why
          // this hasn't been a problem before.  Just comment out the code
          // instead of getting rid of it in case it is discovered that
          // there really is a purpose in sending out these messages and a
          // different solution needs to be devised.
          //if (!parseType.empty()) {
          //   key = parseType;
          //   value = vdoc->getOutput(newFileName).toString();
          //   sendNotify("ecce_url_property_data", "name", key, "value", value);
          //}
       }
       else {
          logErr("DAV Server", "Attempt to save output file:: "
                "BEGIN EDSI Message :: " +
                calculation->messages() +
                "END EDSI Message " + 
                newFileName + 
                " failed");
          noteNotStored(newFileName, calculation->messages());
       }
    } catch (DavException& ex) {
          logErr("DAV Server", "Attempt to save output file:: "
                "BEGIN EDSI Message :: " +
                calculation->messages() +
                "END EDSI Message " + 
                newFileName + 
                " failed. " + ex.what());
          noteNotStored(newFileName, ex.what());
    }
    delete vdoc;
  }
  else {
    logErr("DAV Server", "VDoc retrieval failed:: "
                         "BEGIN EDSI Message :: " +
                         calculation->messages() +
                         "END EDSI Message " + 
                         calculation->getURL().toString() +
                         " (" + fileName + ")" +
                         " failed");
    noteNotStored(fileName, calculation->messages());
  }
  ifs.close();

}


// Messages of the data store come with line ends; a reason is one line.
static string oneLine(string text)
{
  for (size_t i = 0; i < text.size(); i++)
    if (text[i] == '\n' || text[i] == '\r') text[i] = ' ';
  while (!text.empty() && text[text.size()-1] == ' ')
    text.erase(text.size()-1);
  return text;
}


// A code's output is often stored twice (its primary and its parse file are
// the same), so only the last try counts, and a file is named once.
static void forgetNotStored(const string& name)
{
  for (size_t i = gNotStored.size(); i-- > 0; )
    if (gNotStored[i] == name || gNotStored[i].compare(0, name.size() + 2, name + " (") == 0)
      gNotStored.erase(gNotStored.begin() + i);
}


static void noteNotStored(const string& name, const string& why)
{
  forgetNotStored(name);
  gNotStored.push_back(why.empty() ? name : name + " (" + oneLine(why) + ")");
}


// The text for the calculation's status; "" when everything was stored.
static string notStoredReason(void)
{
  if (gNotStored.empty()) return "";
  const size_t most = 3;
  string ret = "Results could not be saved in the calculation: ";
  for (size_t i = 0; i < gNotStored.size() && i < most; i++)
    ret += (i ? ", " : "") + gNotStored[i];
  if (gNotStored.size() > most)
    ret += " and " + std::to_string(gNotStored.size() - most) +
           " more (see the run log)";
  ret += localParse()
    ? ".  Correct this and read the files again."
    : ".  Correct this, then Run Management > Reconnect reads the job's "
      "files again.";
  return ret;
}


// ------------------------------------------------------------------------- //
// Store the data for the calculation in the database.
// ------------------------------------------------------------------------- //
bool calcStoreData(string parseType, int callCount,
                   const char* data, bool fromFile, bool quiet)
{
  string storedProps;
  propertyMapPairToValue properties;
  pair < string, int > mapPair;
  const size_t logged = eccejoblog.length();
  if (data == NULL || fromFile)
    jobparser->replaceSteps(cpCodeName, parseType, fromFile);
  const bool ok =
      jobparser->storeProperty(localconn, cpCodeName.c_str(),
                               parseType.c_str(), properties, callCount, data,
                               eccejoblog, fromFile);
  if (!ok && quiet) eccejoblog.resize(logged);
  if (!eccejoblog.empty()) {
    logActivityBundle(eccejoblog);
    eccejoblog.clear();
  }
  propertyMapPairToValue::iterator p;
  string key;
  string value;
  for (p = properties.begin(); p != properties.end(); p++) {
    mapPair = (*p).first;
    key = mapPair.first;
    value = (*p).second; 
    if (!key.empty() && !value.empty()) 
      sendNotify("ecce_url_property_data", "name", key, "value", value);
  }
  return ok;
}


// ------------------------------------------------------------------------- //
// Update the state of the calculation in the database,
// and notify other client applications.
// ------------------------------------------------------------------------- //
void calcUpdateState(ResourceDescriptor::RUNSTATE state)
{
  // calculation stays NULL until calcLoad() successfully assigns it --
  // fail()/restart()/restartSystem() call calcUpdateState()
  // unconditionally, though, including on calcLoad()'s own
  // EDSIFactory::getResource() failure path, where calculation is still
  // NULL. Confirmed live via a real core dump. Nothing meaningful to
  // update if the calc resource itself never loaded.
  if (!calculation || gReparse) return;

  if (state != ResourceDescriptor::STATE_SUBMITTED)
    queueWaitStore("");

  if (state < ResourceDescriptor::STATE_COMPLETED) {
    // Only the first "running" is the start: a restarted monitor reports
    // running again, which must not move the start to the restart (#463).
    // A new run starts with no date, as setState(<= READY) clears it.
    if (state == ResourceDescriptor::STATE_RUNNING &&
        calculation->startDate().empty()) {
      TDateTime sdate;
      calculation->startDate(sdate.toString());
    }

    // One try: a later state follows, and the monitor's stream is waiting.
    string stateStr = ResourceUtils::stateToString(state);
    if (calculation->setState(state))
      logMessage("Calculation State Change", stateStr);
    else
      logErr("Calculation State Change", stateStr + " could not be stored: " +
             oneLine(calculation->messages()));
  } else {
    // A job that ends while stalled gets no snapshot with the stall cleared,
    // which is where "Output resumed" is logged: close the Stalled line here.
    if (gStalled) {
      gStalled = false;
      stallStrip(gProgress);
      logMessage("eccejobmonitor", "Output resumed until the job ended");
    }
    TDateTime edate;
    gEndDate = edate.toString();
    calculation->completionDate(gEndDate);

    endState = state;
  }
}


// ------------------------------------------------------------------------- //
// Look for gensub's own "...setting status to..." line inside the calc's
// primary output file, in the "-----ECCE Log Information-----" block that
// gensub's submit script appends to it after the job exits (see
// scripts/gensub's determineStatus()/getSubmitScript()). This names the
// actual file/marker that tripped (e.g. "Output file orca.orcaout does
// not exist - setting status to failed"), which is strictly more useful
// than the generic numeric-code decode in unsuccessfulReason() above, so
// callers should prefer it when it's present. Returns "" if the file
// can't be read or has no such line (e.g. a code's own plain nonzero
// exit, which gensub doesn't annotate beyond logging the exit status).
// ------------------------------------------------------------------------- //
string gensubLogReason(const string& outputFilePath)
{
  ifstream ifs(outputFilePath.c_str());
  if (!ifs)
    return "";

  string line, lastReason;
  bool inLogBlock = false;
  while (getline(ifs, line)) {
    if (line.find("-----ECCE Log Information-----") != string::npos)
      inLogBlock = true;
    else if (inLogBlock && line.find("setting status") != string::npos)
      lastReason = line;
  }
  return lastReason;
}


// ------------------------------------------------------------------------- //
// Record (or, given "", clear) why the calc ended up unsuccessful as
// metadata on the calc itself -- same namespaced-key convention
// TaskJob::setState() already uses for "state" -- and tell other running
// client apps (Organizer, Launcher) about it the same way state changes
// themselves are announced, so a lamp-only "incomplete"/"failed" icon
// isn't the only place the reason can be seen.
// ------------------------------------------------------------------------- //
// Shown while the calculation is Submitted; cleared when it starts (#641).
void queueWaitStore(const string& text)
{
  if (!calculation || gReparse) return;
  const string key = VDoc::getEcceNamespace() + ":queueWait";
  if (calculation->getProp(key) == text) return;
  vector<MetaDataResult> results(1);
  results[0].name = key;
  results[0].value = text;
  try {
    calculation->addProps(results);
    calculation->notifyProperty("queueWait", text);
  } catch (DavException& ex) {
    logErr("DAV Server", string("storing the queue wait: ") + ex.what());
  }
}


static string crestWarning(const string& outPath)
{
  std::ifstream ifs(outPath.c_str());
  std::ostringstream oss;
  oss << ifs.rdbuf();
  TPerTab tpt;
  return CrestCheck::warning(oss.str(), [&tpt](const string& symbol) {
    const int num = tpt.atomicNumber(symbol);
    return tpt.covalentRadius(num) * tpt.covalentRadiusTolerance(num);
  });
}


// The Geometry Constraints against the final structure (#1514).  False when
// that cannot be judged (no structures were read, the run did not end
// normally); text is then left alone.  Every program's results pass here.
static bool heldValuesCheck(ResourceDescriptor::RUNSTATE state, string& text)
{
  if (state != ResourceDescriptor::STATE_COMPLETED &&
      state != ResourceDescriptor::STATE_LOADED) return false;
  const JCode* jc = calculation->application();
  IPropCalculation* props = dynamic_cast<IPropCalculation*>(calculation);
  ICalculation* chem = dynamic_cast<ICalculation*>(calculation);
  if (jc == 0 || props == 0 || chem == 0) return false;
  const string runtype = chem->runtype().name();
  const GeomConstraintUse use = jc->constraintUse();
  if (runtype.compare(0, 3, "Geo") != 0 || !use.usedBy(runtype) ||
      use.takes("none")) return false;

  std::unique_ptr<Fragment> frag(chem->fragment());
  if (!frag || frag->numBeads() > 0) return false;
  GeomConstraintModel model(*frag, GeomConstraintRules());
  if (!chem->getGeomConstraintModel(model) || model.size() == 0)
    return false;
  std::vector<GeomConstraint*> all;
  static const char* const kinds[4] = {"fixed", "bond", "angle", "torsion"};
  for (int k = 0; k < 4; k++) {
    std::unique_ptr<std::vector<GeomConstraint*> > some(
        k == 0 ? model.getAtomConstraints() : k == 1 ? model.getBondConstraints()
      : k == 2 ? model.getAngleConstraints() : model.getTorsionConstraints());
    for (size_t i = 0; some && i < some->size(); i++) {
      if ((*some)[i]->getScanSteps() > 0) return false;
      // A restraint is a spring: it may give way.
      if (use.takes(kinds[k]) && !dynamic_cast<GeomRestraint*>((*some)[i]))
        all.push_back((*some)[i]);
    }
  }
  if (all.empty()) return false;

  JobProgress progress;
  if (progress.parse(calculation->getProp(VDoc::getEcceNamespace() + ":progress"))) {
    const JobProgress::Stage* opt = progress.stage("opt");
    if (opt && opt->field("converged") == "no") return false;
  }
  TypedFile oFile;
  calculation->getDataFile(JCode::PRIMARY_OUTPUT, oFile);
  if (state == ResourceDescriptor::STATE_LOADED && !oFile.name().empty() &&
      !HeldValues::endedNormally(tmpStorage + "/" + oFile.name(), jc->name()))
    return false;

  PropTSVecTable* trace = dynamic_cast<PropTSVecTable*>(props->getProperty("GEOMTRACE"));
  if (trace == 0 || trace->tables() < 1) return false;
  const std::vector<double>& last = trace->values(trace->tables() - 1);
  // Some codes leave the dummy atoms out of the table.
  const int atoms = (int)frag->numAtoms();
  std::vector<int> row(atoms, -1);
  int real = 0;
  for (int i = 0; i < atoms; i++)
    if (!frag->atomRef(i)->isDummy()) row[i] = real++;
  if (last.size() == 3 * (size_t)atoms) {
    for (int i = 0; i < atoms; i++) row[i] = i;
  } else if (last.size() != 3 * (size_t)real) {
    return false;
  }

  std::vector<HeldValues::Held> held;
  std::vector<HeldValues::Fixed> fixed;
  for (size_t i = 0; i < all.size(); i++) {
    std::unique_ptr<std::vector<TAtm*> > of(all[i]->getAtoms());
    HeldValues::Held h;
    h.value = all[i]->getConstraintValue();
    for (size_t k = 0; k < of->size(); k++) {
      const int at = (*of)[k]->index();
      if (at < 0 || at >= atoms) return false;
      h.rows.push_back(row[at]);
      h.label += (k ? "-" : "") + constraintAtomName(*frag, at);
    }
    if (std::find(h.rows.begin(), h.rows.end(), -1) != h.rows.end())
      continue;   // on a dummy atom the results do not hold
    if (h.rows.size() == 1) {
      HeldValues::Fixed f = {h.rows[0], h.label};
      fixed.push_back(f);
    } else {
      held.push_back(h);
    }
  }

  std::vector<double> cell;
  if (LatticeDef* lattice = frag->getLattice()) {
    std::unique_ptr<std::vector<MPoint> > v(lattice->toVectors());
    for (size_t k = 0; v && k < v->size() && k < 3; k++) {
      cell.push_back((*v)[k].x());
      cell.push_back((*v)[k].y());
      cell.push_back((*v)[k].z());
    }
    // Atoms fixed in a cell that changes its shape move with it.
    PropTSVecTable* cells = dynamic_cast<PropTSVecTable*>(props->getProperty("LATTICEVEC"));
    std::vector<double> before, after;
    if (MdTrace::cellOfStep(cells, 0, before) &&
        MdTrace::cellOfStep(cells, trace->tables() - 1, after) && before != after)
      fixed.clear();
  }
  // The structure in the calculation can be the final one: the start is the
  // table's first.  With one table there is nothing to compare.
  text = HeldValues::text(held, fixed, trace->values(0), last, cell);
  return true;
}


static void storeStatusReason(const string& reason)
{
  vector<MetaDataResult> results(1);
  results[0].name = VDoc::getEcceNamespace() + ":runStatusReason";
  results[0].value = reason;
  calculation->addProps(results);
  calculation->notifyProperty("runStatusReason", reason);
}


// A re-parse changes no state and keeps the other warnings of the run; only
// what this check says is replaced.
static void heldValuesReparsed()
{
  string held;
  if (!heldValuesCheck(calculation->getState(), held)) return;
  const string was = calculation->getProp(VDoc::getEcceNamespace() + ":runStatusReason");
  const string now = HeldValues::with(was, held);
  if (now != was) storeStatusReason(now);
}


void recordStatusReason(const string& reason)
{
  if (gReparse) return;
  //  NEVER DOWNGRADE.  A job store can run more than once for one job (a
  //  restart), and a later pass that could not see the cause recorded
  //  gensub's generic "... setting status to failed" line over the
  //  specific one -- so the Launcher showed both.  A generic reason
  //  (gensub's echo, or a bare exit-code decode) does not replace a
  //  specific one already recorded; an empty reason (success) still
  //  clears it.
  if (!reason.empty() &&
      (reason.find("setting status") != string::npos ||
       reason.find("(exit code") != string::npos)) {
    const string existing =
        calculation->getProp(VDoc::getEcceNamespace() + ":runStatusReason");
    if (!existing.empty() &&
        !OutputCopyCheck::isContactReason(existing) &&
        existing.find("setting status") == string::npos &&
        existing.find("(exit code") == string::npos) {
      return;
    }
  }
  storeStatusReason(reason);
}


// ------------------------------------------------------------------------- //
// Clean up everything in preparation for termination.
// ------------------------------------------------------------------------- //
// results.h5 from what was just parsed (#690), before the final state is
// set.  Whatever happens here the job's own result stands.
//  Opt-in (Preferences > Data): once results.h5 holds orbitals that passed
//  its checks it can stand in for the Gaussian 16 checkpoint, which goes.
static void discardBinaries(IPropCalculation *props)
{
  bool on = false;
  Preferences prefs(PrefLabels::GLOBALPREFFILE);
  if (!prefs.getBool(PrefLabels::DISCARDBINARIES, on) || !on) return;
  const JCode *code = calculation->application();
  if (code == 0 || code->getCodeName() != "Gaussian-16") return;
  ResultsFromCalc::forget(props);
  if (!ResultsFromCalc::stored(props)) return;
  vector<EcceURL> kept = calculation->getDataFiles(JCode::AUXILIARY_OUTPUT);
  for (size_t i = 0; i < kept.size(); i++)
    if (kept[i].getFilePathTail() == "g16.chk") {
      const bool gone = props->removeStoredFile("g16.chk");
      logMessage("results.h5", gone ? "g16.chk discarded: results.h5 holds the orbitals"
                                    : "g16.chk could not be discarded");
    }
}


// A property the calculation did not take waits in the cache.  Try it a last
// time and note what is lost.
static void propertiesStorePending()
{
  if (jobparser == 0 || calculation == 0) return;
  propertyMapPairToValue properties;
  vector<string> notStored;
  jobparser->storePending(properties, notStored, eccejoblog);
  if (!eccejoblog.empty()) {
    logActivityBundle(eccejoblog);
    eccejoblog.clear();
  }
  propertyMapPairToValue::iterator p;
  for (p = properties.begin(); p != properties.end(); p++)
    if (!p->first.first.empty() && !p->second.empty())
      sendNotify("ecce_url_property_data", "name", p->first.first,
                 "value", p->second);
  for (size_t i = 0; i < notStored.size(); i++) {
    noteNotStored("property " + notStored[i], "");
    logErr("Property not stored", notStored[i]);
  }
}


static void resultsFileStore()
{
  if (calculation == 0) return;
  IPropCalculation *props = dynamic_cast<IPropCalculation*>(calculation);
  if (props == 0) return;
  try {
    props->flushPropertyCache();
    string line;
    bool refused = false;
    ResultsFromCalc::store(props, line, &refused);
    if (refused) {
      noteNotStored("results.h5", calculation->messages());
      logErr("results.h5", line + ": " + calculation->messages());
    } else
      logMessage("results.h5", line);
    discardBinaries(props);
  } catch (...) {
    logMessage("results.h5", "results.h5 not written: an error while reading the properties");
  }
}


// After the store, the run folder's copy of the calculation (#1083) gets the
// final state, the parsed properties and the outputs kept.  Over the
// monitor's login when it allows, else a new one, as the output copy does.
static void updateRunFolderCopy(void)
{
  if (!calculation || gReparse || !cpImportDir.empty() ||
      endState < ResourceDescriptor::STATE_COMPLETED ||
      cpRemoteShell.find("shellcp") != string::npos ||
      !RunFolderCopy::applies(EcceURL(cpCalcURL)))
    return;
  vector<string> keep;
  keep.push_back("Parameters");
  keep.push_back("Inputs");
  keep.push_back("Props");
  keep.push_back("Outputs");
  string err;
  const string parent = tmpStorage + "/.ecce-runcopy";
  // The end state is stored after this (see leaveRunFolder), so it is given.
  const string root = RunFolderCopy::stage(EcceURL(cpCalcURL), parent, keep,
                                           RCommand::whereami(),
                                           ResourceUtils::stateToString(endState), err);
  bool ok = !root.empty();
  vector<RunFolderCopy::Batch> bs;
  if (ok) bs = RunFolderCopy::batches(root);
  for (size_t i = 0; ok && i < bs.size(); i++) {
    if (bs[i].files.empty()) continue;
    const string to = cpRemoteDir +
                      (bs[i].dir.empty() ? string("") : "/" + bs[i].dir);
    if (!bs[i].dir.empty())   // the connection is in the run folder
      (void)remoteconn->exec("mkdir -p " + RCommand::quotePath(bs[i].dir));
    ok = (remoteconn->sshBackend() != "" &&
          remoteconn->copyOnLogin(true, bs[i].files, to, err)) ||
         RCommand::put(err, cpServerName, cpRemoteShell, cpUserName, "",
                       bs[i].files, to);
  }
  std::error_code ec;
  ecce::fs::remove_all(parent, ec);
  if (ok) logMessage("File System", "Run folder copy updated");
  else logMessage("File System", "Run folder copy not updated: " + err);
}


// Write the end state and its dates.  Nothing follows it, so a failure
// (a full disk, a data server restarting) is tried again for up to a minute
// (ECCE_STORE_RETRY_SECONDS) before it is given up; not when eccejobmaster
// starts the store again anyway (exit 2).
static bool endStateStore(int exitStatus)
{
  const char* e = getenv("ECCE_STORE_RETRY_SECONDS");
  const time_t limit = exitStatus == 2 ? 0 : e ? atol(e) : 60;
  const time_t start = time(0);
  const string stateStr = ResourceUtils::stateToString(endState);
  string why;
  for (int tries = 1, pause = 1; ; tries++, pause = std::min(pause * 2, 15)) {
    try {
      if ((gEndDate.empty() || calculation->completionDate(gEndDate)) &&
          (gStartDate.empty() || calculation->startDate(gStartDate)) &&
          calculation->setState(endState)) {
        logMessage("Calculation State Change", tries == 1 ? stateStr :
                   stateStr + " (stored at try " + std::to_string(tries) + ")");
        return true;
      }
      why = oneLine(calculation->messages());
    } catch (DavException& ex) {
      why = oneLine(ex.what());
    }
    const bool last = time(0) - start + pause > limit;
    if (tries == 1 && !last)
      logErr("Calculation State Change", stateStr + " could not be stored: " +
             why + "; trying again for " + std::to_string(limit) + " s");
    if (last) break;
    sleep(pause);
  }
  logErr("Calculation State Change", stateStr + " was not stored, the "
         "calculation keeps its earlier state: " + why);
  return false;
}


// Done with the run folder before the final state is stored: Reset for Rerun
// and Launch can follow the moment it shows, and the new job's monitor files
// go where this store's rm would take them.
static void leaveRunFolder(void)
{
  if (remoteconn == (RCommand*)0) return;
  if (gKilledLocally) {
    // A newer store owns the run directory and the login; this one only
    // lets go of its own stream.
    remoteconn->stopStream();
    return;
  }
  if (!remoteconn->isOpen()) return;
  // The monitor stream may still hold the login (a kill message).
  remoteconn->stopStream();
  updateRunFolderCopy();
  (void)remoteconn->exec("\\rm -f eccejobmonitor eccejobmonitor.pl eccejobmonitor.conf "
                         "eccejobmonitor.propbuf *.desc");
  delete remoteconn;
  remoteconn = (RCommand*)0;
}


int cleanup(int exitStatus)
{
  bool stateStored = true;
  // Stored before the state, so that a reader never sees a final state
  // without its reason.
  bool haveReason = false;
  string finalReason;

  // Before the final state: the Organizer reads the snapshot when the
  // state change arrives.
  progressStore(true);

  if (gReparse && calculation && exitStatus == 0 && gNotStored.empty())
    heldValuesReparsed();

  // A re-parse changes no state, so nothing else tells the Organizer it
  // has ended.
  if (gReparse && calculation)
    calculation->notifyProperty("reparse", exitStatus == 0 && gNotStored.empty()
                                           ? "done" : "failed");

  // Set the final run state (if set) just before exitting to guarantee
  // output files have been uplodaed to data server
  if (endState != ResourceDescriptor::STATE_ILLEGAL) {
    // Dates from the job script's own log block, else the scheduler's end
    // time; calcUpdateState() left "now", which is wrong on a Reconnect of
    // a finished job (#650).
    {
      TypedFile dFile;
      calculation->getDataFile(JCode::PRIMARY_OUTPUT, dFile);
      long endT = -1, startT = -1;
      if (!dFile.name().empty()) {
        const string dPath = tmpStorage + "/" + dFile.name();
        endT = JobLogDates::logBlockTime(dPath, "Completed Job");
        startT = JobLogDates::logBlockTime(dPath, "Starting Job");
      }
      if (endT < 0)
        endT = gSchedEndTime;
      if (endT >= 0) {
        TDateTime edate;
        edate.setFromTimeT((time_t)endT);
        gEndDate = edate.toString();
      }
      // The log's start is the job's own; the date stored at the first
      // "running" is when the monitor noticed it, after the end for a job of
      // a few seconds, so the log's time replaces it.
      if (startT >= 0) {
        TDateTime sdate;
        sdate.setFromTimeT((time_t)startT);
        gStartDate = sdate.toString();
      }
    }

    // A job of all umbrella windows that was told to stop, not by the user's
    // cancel (STATE_KILLED) nor by a scheduler (305): its finished windows
    // are results, as after a time limit.
    if (endState == ResourceDescriptor::STATE_SYSTEM_FAILURE && gStatusUnavailable) {
      TypedFile wFile;
      calculation->getDataFile(JCode::PRIMARY_OUTPUT, wFile);
      if (!wFile.name().empty() &&
          JobFailureReason::windowsStopped(tmpStorage + "/" + wFile.name()) &&
          !JobFailureReason::windowsNote(tmpStorage + "/ecce-windows.txt").empty()) {
        endState = ResourceDescriptor::STATE_UNSUCCESSFUL;
        gUnsuccessfulStatus = 302;
      }
    }

    // The state follows the output that was stored, not only the job's exit
    // status: an output that did not come back whole, or lacks the code's
    // normal-end line, is not a Complete result (#732).
    string incomplete;
    if ((endState == ResourceDescriptor::STATE_COMPLETED ||
         endState == ResourceDescriptor::STATE_UNSUCCESSFUL) && !gReparse &&
        cpImportDir.empty()) {
      TypedFile oFile;
      calculation->getDataFile(JCode::PRIMARY_OUTPUT, oFile);
      const JCode* jc = calculation->application();
      if (!oFile.name().empty() && jc != 0) {
        const string marker = OutputCopyCheck::normalTerminationMarker(jc->name());
        const string oPath = tmpStorage + "/" + oFile.name();
        long long local = OutputCopyCheck::localSize(oPath);
        std::map<string, long long>::const_iterator h = gHostSize.find(oFile.name());
        long long host = h == gHostSize.end() ? -1 : h->second;
        // Without the host's size (an older monitor, or none was named) only
        // the marker can tell.
        bool shortCopy = host >= 0 && OutputCopyCheck::copyIsShort(local, host);
        bool noMarker = endState == ResourceDescriptor::STATE_COMPLETED &&
                        !OutputCopyCheck::hasMarker(oPath, marker);
        if (shortCopy || noMarker) {
          incomplete = OutputCopyCheck::incompleteOutputReason(
              oFile.name(), noMarker ? marker : string(""),
              local, host);
          logErr("Calculation Incomplete", incomplete);
        }
      }
    }
    const string notStored = notStoredReason();
    if (!notStored.empty())
      incomplete += (incomplete.empty() ? "" : " ") + notStored;
    const bool wasComplete = endState == ResourceDescriptor::STATE_COMPLETED;
    if (wasComplete && !incomplete.empty())
      endState = ResourceDescriptor::STATE_UNSUCCESSFUL;

    haveReason = true;
    if (wasComplete && !incomplete.empty()) {
      if (!gMaybeOld.empty()) incomplete += " " + maybeOldNote(3);
      finalReason = incomplete;
    } else if (endState == ResourceDescriptor::STATE_UNSUCCESSFUL) {
      // By now interactGetFiles() (called from run(), before cleanup())
      // has already fetched the calc's output files into tmpStorage, so
      // the log-block line -- unlike at the point interactStatus() first
      // saw the status code -- is actually readable here.
      string reason = unsuccessfulReason(gUnsuccessfulStatus);

      TypedFile outFile;
      calculation->getDataFile(JCode::PRIMARY_OUTPUT, outFile);
      if (gUnsuccessfulStatus == 305) {
        // The scheduler's verdict names the cause, its own slurm.err line
        // follows.  The code's output is not scanned for an error -- it only
        // stopped early -- but an OOM kill gets CP2K's HFX estimate from it.
        reason = JobLogDates::schedulerEndReason(gSchedState);
        if (reason.empty())
          reason = "The scheduler ended the job (" + gSchedState + ")";
        const string errName =
            gSchedulerErrFile.empty() ? string("slurm.err") : gSchedulerErrFile;
        reason += JobFailureReason::schedulerErrNote(
                      errName, tmpStorage + "/" + errName, true);
        if (gSchedState == "OUT_OF_MEMORY" && !outFile.name().empty()) {
          std::ifstream ifs((tmpStorage + "/" + outFile.name()).c_str());
          std::ostringstream oss;
          oss << ifs.rdbuf();
          const string note = JobFailureReason::hfxMemoryNote(oss.str());
          if (!note.empty())
            reason += " " + note;
        }
      } else if (gUnsuccessfulStatus == 302) {
        reason = "The job was stopped on the machine, not by a cancel in ECCE.";
        logMessage("Calculation Incomplete", reason);
      } else if (!outFile.name().empty()) {
        string outPath = tmpStorage + "/" + outFile.name();

        string logReason = gensubLogReason(outPath);
        if (!logReason.empty())
          reason = logReason;

        // gensub's line names the symptom it detected (missing marker,
        // missing file, unexpected core) not the underlying cause --
        // look for something more specific in the code's own output
        // (and slurm.err alongside it, if that happened to be fetched
        // too) and prefer it when found.  Andy, 2026-09-27: the
        // "no ORCA TERMINATED NORMALLY" message "doesn't tell us WHY".
        vector<string> scanFiles;
        scanFiles.push_back(outPath);
        if (!gSchedulerErrFile.empty())
          scanFiles.push_back(tmpStorage + "/" + gSchedulerErrFile);
        scanFiles.push_back(tmpStorage + "/slurm.err");
        scanFiles.push_back(tmpStorage + "/slurm.out");
        string specificReason = JobFailureReason::extractReason(scanFiles);
        if (!specificReason.empty())
          reason = specificReason;

        if (reason != unsuccessfulReason(gUnsuccessfulStatus)) {
          // Only worth a second run-log line when it adds real detail
          // beyond the coarse decode interactStatus() already logged.
          logMessage("Calculation Incomplete", reason);
        }
      }

      //  A job of all umbrella windows: which are finished says more than
      //  the job's own line, and is wanted beside the scheduler's verdict.
      const string windows =
          JobFailureReason::windowsNote(tmpStorage + "/ecce-windows.txt");
      if (!windows.empty())
        reason = (gUnsuccessfulStatus == 231 ? string() : reason + " ") + windows;

      if (gUnsuccessfulStatus != 305 && !gSchedulerErrFile.empty())
        reason += JobFailureReason::schedulerErrNote(
                      gSchedulerErrFile, tmpStorage + "/" + gSchedulerErrFile);
      if (!incomplete.empty())
        reason += " " + incomplete;
      if (!gMaybeOld.empty())
        reason += " " + maybeOldNote(3);

      finalReason = reason;
    } else if ((endState == ResourceDescriptor::STATE_FAILED ||
                endState == ResourceDescriptor::STATE_SYSTEM_FAILURE) &&
               !gFailReason.empty()) {
      finalReason = gFailReason + (notStored.empty() ? "" : "  ") + notStored;
    } else if (endState == ResourceDescriptor::STATE_KILLED) {
      // The reason given with the user's cancel (ecce-terminate --reason);
      // empty when none was given, which clears any earlier text as before.
      finalReason = calculation->killReason();
    } else {
      // A normal CREST end can still be a result to question (#831); the
      // state stays Complete (Loaded for an import), the reason is shown as
      // a warning.
      string warn;
      if ((endState == ResourceDescriptor::STATE_COMPLETED ||
           endState == ResourceDescriptor::STATE_LOADED) && !gReparse) {
        const JCode* jc = calculation->application();
        TypedFile oFile;
        calculation->getDataFile(JCode::PRIMARY_OUTPUT, oFile);
        if (jc != 0 && !oFile.name().empty() && jc->name() == "CREST")
          warn = crestWarning(tmpStorage + "/" + oFile.name());
      }
      // An import stays Loaded; what is missing is shown as its warning.
      if (!notStored.empty())
        warn += (warn.empty() ? "" : " ") + notStored;
      if (!gMaybeOld.empty())
        warn += (warn.empty() ? "" : " ") + maybeOldNote(3);
      string held;
      if (heldValuesCheck(endState, held)) warn = HeldValues::with(warn, held);
      finalReason = warn;
    }
  }

  if (haveReason)
    recordStatusReason(finalReason);
  if (exitStatus == 0)
    leaveRunFolder();

  if (endState != ResourceDescriptor::STATE_ILLEGAL) {
    stateStored = endStateStore(exitStatus);

    // special STTR reaction rate study logic to reset the state of all
    // follow-on tasks to force input file regeneration because it's likely
    // the chemical system has changed (GEOMTRACE property)
    Resource* parent =
              EDSIFactory::getResource(calculation->getURL().getParent());
    if (parent && endState>=ResourceDescriptor::STATE_COMPLETED &&
        parent->getApplicationType()==ResourceDescriptor::AT_REACTION_STUDY) {
      calculation->resetReactionTasks();
    }
  }

  // Monitoring ended for good (done, or failed beyond retrying), unless the
  // calculation does not know it: then the next session start or Reconnect
  // reads the job's files again.  An import has no job to go back to.
  int finalStatus = exitStatus;
  if (!stateStored || !calculation) {
    if (exitStatus == 0)
      finalStatus = localParse() ? 3 : 5;
    if (!localParse() && !gKilledLocally && !cpCalcURL.empty())
      WaitingJobs::add(cpCalcURL);
  } else if ((exitStatus == 0 || exitStatus == 3) && !gKilledLocally)
    WaitingJobs::remove(cpCalcURL);

  if (exitStatus == 0) {
    exitMessaging();

    if (localconn != (RCommand*)0)
      delete localconn;
  }

  delete jobparser;
  goodbye(finalStatus);

  // don't add the "close document" tags for a restart. calculation can
  // still be NULL here (calcLoad()'s own getResource() failure reaching
  // cleanup() via fail()) -- confirmed live via a real core dump, same
  // shape as the other calculation-NULL fixes in this file.
  if (exitStatus != 2 && calculation)
    calculation->endJobLog("eccejobstore");
  return finalStatus;
}


// ------------------------------------------------------------------------- //
// Read the configuration file.
//
// The configuration file should contain the following parameters:
//
// codeName
//     Name of the computational code.
// host
//     Name of server.
// calcURL
//     URL of calculation.
// remoteDir
//     Full pathname of directory on compute server in which the
//     the calculation will be run.
// remoteShell
//     Remote communications shell (ssh, rsh) to be used.
// userName
//     Login name of user running the computation.
// importDir
//     For an import, the full pathname of directory where the input file
//     was selected, empty otherwise.
// ------------------------------------------------------------------------- //

void configRead(const string& fileName)
{
  // see if the configuration file exists
  string message;
  SFile configFile(fileName.c_str());
  if (!configFile.exists()) {
    message = "Configuration file '" + fileName + "' does not exist";
    fail("Configuration Parameter", message);
  }

  // read the configuration file
  EcceMap *param = EcceMap::load(fileName);

  // parse the configuration file and check for missing parameters
  message = "";

  if (!param->findValue("calcURL", cpCalcURL)) {
    message += "\nMissing 'calcURL' parameter";
  }
  if (!param->findValue("codeName", cpCodeName)) {
    message += "\nMissing 'codeName' parameter";
  }
  if (!param->findValue("remoteDir", cpRemoteDir)) {
    message += "\nMissing 'remoteDir' parameter";
  }
  if (!param->findValue("host", cpServerRef)) {
    message += "\nMissing 'host' parameter";
  }
  if (!param->findValue("remoteShell", cpRemoteShell)) {
    message += "\nMissing 'remoteShell' parameter";
  }
  if (!param->findValue("userName", cpUserName)) {
    message += "\nMissing 'userName' parameter";
  }
  string reparseStr;
  gReparse = param->findValue("reparse", reparseStr) && reparseStr == "yes";
  if (!param->findValue("importDir", cpImportDir)) {
    message += "\nMissing 'importDir' parameter";
  }
  string mdStoreTrjStr;
  if (!param->findValue("mdStoreTrj", mdStoreTrjStr)) {
    message += "\nMissing 'mdStoreTrj' parameter";
  } else {
    cpMdStoreTrj = mdStoreTrjStr;
    if (mdStoreTrjStr=="server" && !Ecce::ecceStoreTrajectories())
      cpMdStoreTrj = "none";
  }
  if (!param->findValue("rxnMetadynamicsTask", cpRxnMetadynamicsTask)) {
    message += "\nMissing 'rxnMetadynamicsTask' parameter";
  }
  param->findValue("cp2kGetPatterns", cpExtraPatterns);
  delete param;

  if (message != "") {
    string errMsg = "Errors in configuration file '" +
                    fileName + "':" + message;
    fail("Configuration File", errMsg);
  }
}


// ------------------------------------------------------------------------- //
// Read environment variables of interest.
// ------------------------------------------------------------------------- //
void envRead(void)
{
  char* value;

  // set default values
  logModeJobStore = ::LOGMODE_REMOVE_IF_OK;

  // ECCE_JOB_LOGMODE has one of the following forms:
  //
  // jobstoreMode
  // ,jobmonitorMode
  // jobstoreMode,jobmonitorMode
  //
  // jobstoreMode and jobmonitorMode each have one of the following values:
  //
  // value    meaning
  // -----    -------
  // yes      do log
  // rmifok   do log but remove if no errors
  // no       do not log
  //
  // Note that jobmonitorMode can be ignored by eccejobmonitor if
  // eccejobmonitor is configured to override that eccejobstore parameter.
  
  if ((value = getenv("ECCE_JOB_LOGMODE")) != NULL) {
    // parse value
    string modeString;
    string modes = value;
    int it;
    if ((it = modes.find(',')) == string::npos)
      modeString = modes;
    else
      modeString = modes.substr(0, it);

    // set and verify value
    if ((logModeJobStore = logModeJobStoreValue(modeString))
         == ::LOGMODE_UNKNOWN)
      logModeJobStore = ::LOGMODE_REMOVE_IF_OK;
  }

  if ((value = getenv("ECCE_JOB_LOGALL")) != NULL)
    ecceJobLogAll = true; 
}


// ------------------------------------------------------------------------- //
// Log the given message, clean up, and exit--4 variations:
// fail => immediate exit with email for things to investigate
// restart => invoke eccejobstore again with email
// restartSystem => the job was lost: park it, invoke ejs again
// park => the job was lost: "waiting for login", exit 4 (retry) or 5
// ------------------------------------------------------------------------- //
void fail(const char* name, const string& msg)
{
  logPrint(ActivityLog::FATAL, name, msg);
  logNumErrors++;

  // initialize messaging if needed
  initMessaging();

  gFailReason = msg;
  calcUpdateState(ResourceDescriptor::STATE_FAILED);
  cleanup(3);
  exit(3);
}

void restart(const char* name, const string& msg)
{
  logPrint(ActivityLog::FATAL, name, msg);
  logNumErrors++;

  logInfo("eccejobstore", "returning to eccejobmaster for restart");

  // initialize messaging if needed
  initMessaging();

  gFailReason = msg;
  calcUpdateState(ResourceDescriptor::STATE_FAILED);
  cleanup(2);
  exit(2);
}

// The job store lost the job (connection, monitor or login), which says
// nothing about the job itself: park it rather than fail it (#208).
void restartSystem(const char* name, const string& msg)
{
  logInfo("eccejobstore", "returning to eccejobmaster for restart");
  park(name, msg, 4);
}

// Stop monitoring with the calculation "waiting for login": recorded in
// WaitingJobs, so that the next session start or Reconnect catches it up
// from the job's own files.  Exit 4 lets eccejobmaster try again, 5 not.
// Set when another process of the session asked for the login that this one
// waited for: it told the user, this one only parks.
static bool parkQuiet = false;

void park(const char* name, const string& msg, int exitStatus)
{
  if (localParse())
    fail(name, msg);
  if (parkQuiet)
    logMessage(name, msg);
  else {
    logPrint(ActivityLog::WARNING, name, msg);
    logNumErrors++;
  }

  initMessaging();

  WaitingJobs::add(cpCalcURL);
  // An end state the monitor reported is not final until the outputs are
  // stored, which has not happened.
  endState = ResourceDescriptor::STATE_ILLEGAL;
  calcUpdateState(ResourceDescriptor::STATE_WAITING);
  if (calculation)
    recordStatusReason("Monitoring stopped (" + msg + "); the job may still "
                       "be running or finished.  ECCE checks it at the next "
                       "session start, or on Run Management > Reconnect.");
  cleanup(exitStatus);
  exit(exitStatus);
}

// The compute server does not answer (network down, host rebooting).  Wait
// here, not in eccejobmaster: this process hears ecce_ejs_kill (Reconnect)
// and ecce_quit through the subscriber's wake-up fd, which a sleeping
// eccejobmaster would not.  Retries back off from 15 s to 300 s (+-20 %
// jitter, so the stores of one host do not all knock at once) and give up
// after ECCE_SSH_RETRY_HOURS (default 24): the caller then parks with 5.
static bool parkAndWait(const string& why)
{
  const char* e = getenv("ECCE_SSH_RETRY_HOURS");
  double hours = e ? atof(e) : 24.0;
  if (hours <= 0) hours = 24.0;
  logMessage("System", "waiting for " + cpServerName + " to answer: " + why);

  initMessaging();
  WaitingJobs::add(cpCalcURL);
  endState = ResourceDescriptor::STATE_ILLEGAL;
  calcUpdateState(ResourceDescriptor::STATE_WAITING);

  const time_t giveUpAt = time(0) + (time_t)(hours * 3600);
  // ECCE_SSH_RETRY_SECONDS fixes the interval (tests); default 15 s doubling to 300 s.
  const char* fixed = getenv("ECCE_SSH_RETRY_SECONDS");
  const int fixedSec = fixed ? atoi(fixed) : 0;
  int backoff = fixedSec > 0 ? fixedSec : 15;
  srand((unsigned)(getpid() ^ time(0)));
  while (time(0) < giveUpAt) {
    int ms = (int)(backoff * 1000 * (0.8 + 0.4 * (rand() / (double)RAND_MAX)));
    struct timespec t0;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
      struct timespec t1;
      clock_gettime(CLOCK_MONOTONIC, &t1);
      long left = ms - ((t1.tv_sec - t0.tv_sec) * 1000 +
                        (t1.tv_nsec - t0.tv_nsec) / 1000000);
      if (left <= 0) break;
      struct pollfd pfd = {vMsgFd, POLLIN, 0};
      int n = poll(&pfd, vMsgFd >= 0 ? 1 : 0, (int)left);
      if (n > 0 && (pfd.revents & POLLIN) && vMsgFd == pfd.fd)
        msgDispatch();  // a kill or quit message exits from here
    }
    if (fixedSec <= 0 && backoff < 300) backoff = std::min(backoff * 2, 300);
    delete remoteconn;
    remoteconn = (RCommand*)0;
    initConn();
    if (remoteconn->isOpen()) {
      logMessage("System", cpServerName + " answers again; reconnected");
      return true;
    }
    if (!(remoteconn->loginUnreachable() ||
          RCommand::hostDidNotAnswer(remoteconn->commError())))
      return false;  // now a login question, which parks as usual
  }
  return false;
}


void handleSignal(int signalValue)
{
  switch (signalValue)
  {
    // custom signals
    case SIGCONT  :
      logMessage("Signal", "SIGCONT: Connect to new messaging session");
      initMessaging();
      break;

    // fatal signals
    case SIGINT   :
      restart("Signal", "SIGINT: Interrupt received"); break;
    case SIGSEGV  :
      restart("Signal", "SIGSEGV: Segmentation fault received"); break;
    case SIGBUS   :
      restart("Signal", "SIGBUS: Bus error"); break;
    // the client is shutting down or logging out; the job goes on
    case SIGTERM  :
      park("Signal", "SIGTERM: the client is going away", 5); break;

    // warning signals
    case SIGPIPE  :
      logMessage("Signal", "SIGPIPE: Write on a pipe with no one to read it");
      break;
    case SIGFPE   :
      logMessage("Signal", "SIGFPE: Floating point exception"); break;
    case SIGSYS   :
      logMessage("Signal", "SIGSYS: Bad argument to system call"); break;
    case SIGTSTP  :
      logMessage("Signal", "SIGTSTP: User stop requested from tty"); break;
    case SIGXFSZ  :
      logMessage("Signal", "SIGXFSZ: Exceeded file size limit"); break; 
  }
}

extern "C" void signalHandler(int signalValue)
{
  int savedErrno = errno;

  // re-establish the signal handler--only applicable to warning signals
  signal(signalValue, signalHandler);

  // queue the signal for the event loop; a full pipe drops it
  unsigned char byte = (unsigned char)signalValue;
  ssize_t ignored = write(sigPipe[1], &byte, 1);
  (void)ignored;

  errno = savedErrno;
}

// Handle every signal queued since the last call, in arrival order.
void dispatchSignals(void)
{
  unsigned char buf[64];
  ssize_t n;
  while ((n = read(sigPipe[0], buf, sizeof(buf))) > 0)
    for (ssize_t i = 0; i < n; i++)
      handleSignal(buf[i]);
}

void handleTimeout(unsigned long milliseconds)
{
  if (milliseconds == PROCESS_TIMEOUT_MILLISECONDS)
    restart("eccejobstore",
            "Processing timeout--eccejobstore hung while processing message");
  else
    reconnectAfterSilence();
}

// The monitor fell silent (no heartbeat, no output) for the read timeout.
// That says nothing about the job, so its state stays as it is (running,
// shown "running?") and eccejobmaster starts a fresh store and monitor,
// which read on from the bookmark (#284, #208).  Only the last try parks
// the job waiting for login, since nothing will watch it after that.
void reconnectAfterSilence(void)
{
  const string msg =
      "Read timeout--job monitor failed to send heartbeat message";
  if (localParse())
    fail("eccejobstore", msg + " while reading the imported files");
  const char* left = getenv("ECCE_JOB_TRIES_LEFT");
  if (left && atoi(left) <= 0) {
    restartSystem("eccejobstore", msg);
    return;
  }
  logPrint(ActivityLog::WARNING, "eccejobstore", msg);
  logMessage("eccejobstore", "reconnecting; the run state is left as it is");
  logNumErrors++;
  initMessaging();
  if (!gContactLost)
    contactLost();
  WaitingJobs::add(cpCalcURL);
  endState = ResourceDescriptor::STATE_ILLEGAL;
  cleanup(4);
  exit(4);
}

void ecceExitMCB(JMSMessage& msg)
{
  if (localParse())
    fail("Messaging", "ECCE quit before the imported files were read; "
                      "import them again");
  logMessage("Messaging",
             "ECCE quit message--messaging closed");
  exitMessaging();
}

void ejsKillMCB(JMSMessage& msg)
{
  if (calculation) {
    string urlstr = msg.getProperty("url");

    string calcURL = calculation->getURL().toString();
    if (calcURL == urlstr) {
      logMessage("Messaging",
                 "Job monitoring kill (reconnect or terminate import) message");

      // The new store has been (or is being) started in the same run
      // directory and owns the state: this one, possibly from an earlier
      // session with its own login, must not touch the remote host.  The
      // old monitor ends on SIGPIPE at its next write.
      gKilledLocally = true;
      endState = ResourceDescriptor::STATE_ILLEGAL;
      const char* delay = getenv("ECCE_TEST_EJS_KILL_DELAY_MS");
      if (delay && atoi(delay) > 0)
        usleep(atoi(delay) * 1000);
      cleanup(0);
      exit(0);
    }
  }
}

void calcRenamedMCB(JMSMessage& msg)
{
  string oldURL = msg.getProperty("oldurl");
  string newURL = msg.getProperty("newurl");

  if (calculation && calculation->getURL().isChildOrMe(oldURL)) {
    EDSIFactory::renamePoolResource(oldURL, newURL);
    string calcurl = calculation->getURL().toString();

    // just to stay consistent -- not currently used at this point
    cpCalcURL = calcurl;
    jobparser->setURL(calcurl);
    
    string message = "Calculation renamed to " + calcurl;
    logMessage("Messaging", message);

    logMessage("Cache",
               "Successfully updated property parsing cache to new URL");
  }
}

void calcRemovedMCB(JMSMessage& msg)
{
  string urlstr = msg.getProperty("url");

  if (calculation && calculation->getURL().isChildOrMe(urlstr)) {
    // it's already over--just die as quickly and quietly as possible
    exit(0);
  }
}

void authMCB(JMSMessage& msg)
{
  // fake the callerID argument because jobstore never prompts for passwords
  // anyway so we will never send an auth_changed message
  AuthCache::getCache().msgIn(msg, "");
}


void initSignals()
{
  // Non-blocking so a flood cannot block the handler or the drain; close-
  // on-exec so the ssh/bash children RCommand starts do not inherit it.
  if (pipe(sigPipe) != 0)
    fail("System", string("Could not create signal pipe: ") + strErrno());
  for (int i = 0; i < 2; i++) {
    fcntl(sigPipe[i], F_SETFL, fcntl(sigPipe[i], F_GETFL) | O_NONBLOCK);
    fcntl(sigPipe[i], F_SETFD, FD_CLOEXEC);
  }

  // These should be failures/restarts
  signal(SIGINT, signalHandler); 
  signal(SIGSEGV, signalHandler);
  signal(SIGBUS, signalHandler);
  signal(SIGTERM, signalHandler);

  // These should just be logged but should not cause death
  signal(SIGPIPE, signalHandler);
  signal(SIGFPE, signalHandler);
  signal(SIGSYS, signalHandler);
  signal(SIGTSTP, signalHandler);
  signal(SIGXFSZ, signalHandler);

  // Override system signal for reconnecting messaging
  // Originally SIGUSR1 was used but this killed vim sessions
  signal(SIGCONT, signalHandler);
}


// ------------------------------------------------------------------------- //
// Store the given file info.
// ------------------------------------------------------------------------- //
void fileAdd(int callCount, bool dbStoreContents, bool dbStoreName,
             string fileName, string parseType)
{
  // store the highest restart file sequence number between invocations
  static int maxSeq = -1;

  // create new object
  FileInfoStruct* fileInfo = new FileInfoStruct;
  if (fileInfo == (FileInfoStruct *)0)
    fail("System", "Could not get new FileInfoStruct object");

  // hardwired file name matching for MD restart files because of the
  // fancy logic to keep track of which one is last in the sequence
  if (fileName.find(".rst")==string::npos) {
    // copy info into new object
    fileInfo->callCount       = callCount;
    fileInfo->dbStoreContents = dbStoreContents;
    fileInfo->dbStoreName     = dbStoreName;
    fileInfo->fileName        = fileName;
    fileInfo->parseType       = parseType;

    // prepend this object to list
    fileInfo->next = filesToGet.list;
    filesToGet.list = fileInfo;

    // count this file
    filesToGet.count++;

  } else if (cpMdStoreTrj != "server") {
    // smarts to hold onto the highest sequence number restart file
    int dot = fileName.find('.');
    if (dot != string::npos) {
      string base = fileName.substr(0, dot);
      int idx;
      // set idx to the first digit in the restart file sequence
      for (idx = base.length(); idx>0 && isdigit(base[idx-1]); idx--);

      int seqIndex = atoi((char*)&(base.c_str()[idx]));

      if (seqIndex > maxSeq) {
        maxSeq = seqIndex;
        lastRestartFileName = fileName;
        lastRestartCallCount = callCount;
      }
    }
  }
}


// Copy files (full paths on the compute host) into calcdir, over the
// monitor's login when there is one, else a new login if that is allowed.
static bool copyOutputs(const vector<string>& files, const string& calcdir,
                        string& err, bool newLogin)
{
  bool status = false;
  RefMachine* refMachine = RefMachine::refLookup(cpServerRef);
  EE_RT_ASSERT(refMachine,EE_FATAL,"No RefMachine object");

  if (cpRemoteShell.find("shellcp")!=string::npos ||
      refMachine->singleConnect() ||
      (refMachine->frontendMachine()!="" &&
       (refMachine->frontendBypass()=="" ||
        !RCommand::isSameDomain(refMachine->frontendBypass())))) {
    if (remoteconn != (RCommand*)0 && remoteconn->isOpen()) {
      status = remoteconn->shellget(files, calcdir);
      if (!status) err = "shell based file transfer failed";
    } else {
      err = "remote shell connection not available";
    }
    return status;
  }
  // A new login would ask a two-factor site for another code.
  if (remoteconn != (RCommand*)0 && remoteconn->isOpen() &&
      remoteconn->sshBackend() != "") {
    status = remoteconn->copyOnLogin(false, files, calcdir, err);
    if (!status)
      logMessage("File System", "Copy over the monitor's login failed (" +
                 err + ")" + (newLogin ? "; logging in again to copy" : ""));
    if (!newLogin) return status;
  }
  if (!status)
    status = RCommand::get(err, cpServerName, cpRemoteShell, cpUserName, "",
                           files, calcdir);
  return status;
}


static bool isWindowResult(const string& name);

// Its name in the calculation, which the code's suffix mapping may change.
static string storedName(const string& name)
{
  const JCode* jc = calculation->application();
  return jc ? OutputCopyCheck::storedName(name, jc->getSuffixMapping()) : name;
}

// The sizes in the run folder now, of the files the patterns match, over the
// monitor's login; no new login is made for it.  False: the host was not asked.
static bool askHostSizes(const vector<string>& patterns)
{
  if (remoteconn == (RCommand*)0 || !remoteconn->isOpen()) return false;
  string list;
  for (size_t i = 0; i < patterns.size(); i++)
    list += " " + RCommand::quoteGlob(patterns[i]);
  string out;
  std::map<string, long long> sizes;
  if (!remoteconn->execout(
          OutputCopyCheck::sizesScript(RCommand::quotePath(cpRemoteDir), list),
          out, "", 120) ||
      !OutputCopyCheck::readSizes(out, sizes))
    return false;
  // A main output that the monitor saw and that is gone now is still missed.
  TypedFile main;
  calculation->getDataFile(JCode::PRIMARY_OUTPUT, main);
  std::map<string, long long>::const_iterator h = gHostSize.find(main.name());
  // Its size is the monitor's, so a larger copy of it is no fault.
  if (h != gHostSize.end() && sizes.count(h->first) == 0)
    sizes[h->first] = std::max(h->second, OutputCopyCheck::localSize(
                                              tmpStorage + "/" + h->first));
  gHostSize.swap(sizes);
  gHostSizeFinal = true;
  if (!remoteconn->execout(
          OutputCopyCheck::earlierScript(RCommand::quotePath(cpRemoteDir), list),
          out, "", 120) ||
      !OutputCopyCheck::readSizes(out, gEarlier))
    gEarlier.clear();
  return true;
}


// Remembers a stored file that the job left as it was before.  A finished
// umbrella window from an earlier run is wanted, so it is not named.
static void noteEarlier(const string& name)
{
  if (gEarlier.count(name) == 0 || isWindowResult(name)) return;
  for (size_t i = 0; i < gMaybeOld.size(); i++)
    if (gMaybeOld[i] == name) return;
  gMaybeOld.push_back(name);
}


// The sentence about them, with at most so many names; "" without any.
static string maybeOldNote(size_t most)
{
  if (gMaybeOld.empty()) return "";
  string ret;
  for (size_t i = 0; i < gMaybeOld.size() && i < most; i++)
    ret += (i ? ", " : "") + gMaybeOld[i];
  if (gMaybeOld.size() > most)
    ret += " and " + std::to_string(gMaybeOld.size() - most) +
           " more (see the run log)";
  return ret + (gMaybeOld.size() == 1 ? " was" : " were") +
         " in the folder before this run and may be old.";
}


// wNN_<file>: one window of a job that runs all umbrella windows.
static bool isWindowResult(const string& name)
{
  size_t digits = 1;
  while (digits < name.size() && isdigit((unsigned char) name[digits])) digits++;
  return digits > 2 && name[0] == 'w' && name[digits] == '_';
}


// Whether a file is still not the host's after the second copy: then
// it is named in the calculation's status and not stored, and an earlier copy
// stays only when it is whole.  With only the monitor's sizes this holds for a
// finished window's files alone: they are written once, while another code may
// rewrite or remove a file after its size was sent.
static bool arrivedNotWhole(const string& name)
{
  if (!gHostSizeFinal && !gCopyFailed &&
      (!isWindowResult(name) || !UmbrellaWindows::runsAll(calculation))) return false;
  std::map<string, long long>::const_iterator h = gHostSize.find(name);
  if (h == gHostSize.end() || h->second < 0) return false;
  const long long host = h->second;
  const long long local = OutputCopyCheck::localSize(tmpStorage + "/" + name);
  if (!OutputCopyCheck::copyIsNotWhole(local, host, gHostSizeFinal)) return false;

  const string why = OutputCopyCheck::notWholeText(local, host);
  logErr("File Copy", name + " not stored: " + why);
  SFile *stored = TempStorage::getTempFile();
  const string kept = storedName(name);
  const EcceURL url = calculation->getURL().getChild("Outputs").getChild(kept);
  const bool had = calculation->getAnyFile(url, stored) != 0;
  if (had && OutputCopyCheck::localSize(stored->path()) == host) {
    forgetNotStored(kept);
  } else {
    // After a failed copy the monitor's size is no proof against an old copy.
    if (had && gHostSizeFinal) calculation->putOutputFile(kept, 0);
    noteNotStored(kept, why);
  }
  stored->remove();
  delete stored;
  return true;
}


// ------------------------------------------------------------------------- //
// Copy the files remembered via fileAdd() into the current directory.
// ------------------------------------------------------------------------- //
void interactGetFiles(void)
{
  filesFlag = false;

  FileInfoStruct* fi;
  string fileNames;

  // add the highest sequence number restart file
  if (lastRestartFileName!="") {
    // copy info into new object

    // create new object
    FileInfoStruct* fileInfo = new FileInfoStruct;
    if (fileInfo == (FileInfoStruct *)0)
      fail("System", "Could not get new FileInfoStruct object");

    fileInfo->callCount       = lastRestartCallCount;
    fileInfo->dbStoreContents = false;
    fileInfo->dbStoreName     = true;
    fileInfo->fileName        = lastRestartFileName;
    fileInfo->parseType       = "";

    // prepend this object to list
    fileInfo->next = filesToGet.list;
    filesToGet.list = fileInfo;

    // count this file
    filesToGet.count++;
  }

  if (filesToGet.count == 0)
    // nothing to do
    return;

  // retrieve files locally or remotely
  string calcdir = tmpStorage;

  // create extra space in the array for .cub, .cube, .file30, one slot per
  // space-separated CP2K pattern the deck asked for, possibly MD Traject.trj,
  // .rst, and .pmf dependent upon whether trajectories will be stored, and
  // the null entry at the end of the array
  int extraCount = 5;  // .cub, .cube, .file30, results.h5, and the null entry
  for (size_t start = 0; start < cpExtraPatterns.size(); ) {
    size_t sp = cpExtraPatterns.find(' ', start);
    if (sp != start)
      extraCount++;
    if (sp == string::npos)
      break;
    start = sp + 1;
  }
  if (cpMdStoreTrj != "none")
    extraCount += 3;
  if (cpRxnMetadynamicsTask == "yes")
    extraCount += 5;

  char **fileStrs = (char**)malloc((filesToGet.count+extraCount)*sizeof(char*));
  int it=0;

  // construct list of full pathnames.  There can be duplicates (parse and
  // output file are the same) but we don't want to transfer a file more
  // than once so add special logic.
  string fullFile;
  for (fi = filesToGet.list; fi; fi = fi->next) {
    fullFile = cpRemoteDir + "/" + fi->fileName;
    bool addit=true;
    // The whole path: a name may occur in the folder's path or in another name.
    for (int idx=0; idx<it; idx++) 
      if (fullFile == fileStrs[idx]) {
        addit=false;
        break;
      }

    if (addit) {
      fileStrs[it++] = strdup((char*)fullFile.c_str());
    }
  }

  // add the extra files
  fullFile = cpRemoteDir + "/*.cub";
  fileStrs[it++] = strdup((char*)fullFile.c_str());

  fullFile = cpRemoteDir + "/*.cube";
  fileStrs[it++] = strdup((char*)fullFile.c_str());
  // ECCE-QM's own results.h5 (#690); resultsFileStore keeps it if it passes.
  fullFile = cpRemoteDir + "/results.h5";
  fileStrs[it++] = strdup((char*)fullFile.c_str());

  // The CP2K wildcard the deck asked for (.pdos), added only if not already
  // in the list; it was moved here so an ordinary CP2K run does not ask for
  // a pattern it can never produce (#720).
  {
    size_t start = 0;
    while (start < cpExtraPatterns.size()) {
      size_t sp = cpExtraPatterns.find(' ', start);
      string pat = cpExtraPatterns.substr(start, sp == string::npos
                                                   ? sp : sp - start);
      if (!pat.empty()) {
        string want = cpRemoteDir + "/" + pat;
        bool have = false;
        for (int k = 0; k < it; k++)
          if (strcmp(fileStrs[k], want.c_str()) == 0) { have = true; break; }
        if (!have)
          fileStrs[it++] = strdup(want.c_str());
      }
      if (sp == string::npos)
        break;
      start = sp + 1;
    }
  }

  if (cpMdStoreTrj != "none") {
    fullFile = cpRemoteDir + "/*.trj";
    fileStrs[it++] = strdup((char*)fullFile.c_str());

    fullFile = cpRemoteDir + "/*.rst";
    fileStrs[it++] = strdup((char*)fullFile.c_str());

    fullFile = cpRemoteDir + "/*.pmf";
    fileStrs[it++] = strdup((char*)fullFile.c_str());
  }

  if (cpRxnMetadynamicsTask == "yes") {
    fullFile = cpRemoteDir + "/*.db";
    fileStrs[it++] = strdup((char*)fullFile.c_str());

    fullFile = cpRemoteDir + "/*.movecs";
    fileStrs[it++] = strdup((char*)fullFile.c_str());

    fullFile = cpRemoteDir + "/*.vmovecs";
    fileStrs[it++] = strdup((char*)fullFile.c_str());

    fullFile = cpRemoteDir + "/*.vpp";
    fileStrs[it++] = strdup((char*)fullFile.c_str());

    fullFile = cpRemoteDir + "/*.psp";
    fileStrs[it++] = strdup((char*)fullFile.c_str());
  } 

  // last char* must be NULL
  fileStrs[it] = NULL;

  string copyFileName = calcdir + "/.eccejobstore.copy";
  ofstream copyfile;
  copyfile.open(copyFileName.c_str(), (ios::out | ios::trunc));
  if (!copyfile) {
    string errMsg = "Could not open copy log file '" + copyFileName +
                    "' for writing";
    logErr("File System", errMsg);
  }

  string copyErrMessage;
  vector<string> allFiles;
  for (int n = 0; fileStrs[n] != NULL; n++) allFiles.push_back(fileStrs[n]);
  logMessage("Benchmark", "Before file copy of output files");
  bool status = copyOutputs(allFiles, calcdir, copyErrMessage);
  logMessage("Benchmark", "After file copy of output files");

  // A copy that "succeeded" has still been seen to leave a named output
  // missing or shorter than on the host, or larger, and one file that cannot
  // be read ends the copy of all after it: check each, copy those again once.
  if (cpImportDir.empty() && !gReparse) {
    vector<string> patterns;
    for (size_t k = 0; k < allFiles.size(); k++)
      patterns.push_back(allFiles[k].substr(cpRemoteDir.size() + 1));
    const bool asked = askHostSizes(patterns);
    vector<string> again;
    if (asked) {
      for (const auto& h : gHostSize)
        if (OutputCopyCheck::copyIsNotWhole(
                OutputCopyCheck::localSize(calcdir + "/" + h.first), h.second, true))
          again.push_back(cpRemoteDir + "/" + h.first);
    } else if (status) {
      for (fi = filesToGet.list; fi; fi = fi->next) {
        std::map<string, long long>::const_iterator h = gHostSize.find(fi->fileName);
        long long host = h == gHostSize.end() ? -1 : h->second;
        long long local = OutputCopyCheck::localSize(calcdir + "/" + fi->fileName);
        if (!OutputCopyCheck::copyIsShort(local, host)) continue;
        string full = cpRemoteDir + "/" + fi->fileName;
        bool dup = false;
        for (size_t k = 0; k < again.size(); k++) dup = dup || again[k] == full;
        if (!dup) again.push_back(full);
      }
    }
    if (!again.empty()) {
      string names;
      for (size_t k = 0; k < again.size(); k++)
        names += " " + again[k].substr(again[k].rfind('/') + 1);
      logErr("File Copy", "Copied back missing or not the size it has "
             "on the compute host, copying again:" + names);
      string err2;
      if (!asked) {
        if (!copyOutputs(again, calcdir, err2))
          logErr("File Copy", "The second copy failed: " + err2);
      } else {
        // One by one: a file that can't be read ends the copy of the others.
        // Each new login may ask for a code, so only a few may fail.
        int logins = 3;
        for (size_t k = 0; k < again.size() && remoteconn->isOpen(); k++) {
          const vector<string> one(1, again[k]);
          err2 = "";
          if (copyOutputs(one, calcdir, err2, logins > 0)) continue;
          logins--;
          logErr("File Copy", "The second copy of " + again[k] + " failed" +
                 (err2.empty() ? "" : ": " + err2));
        }
        // Larger now: damaged, or the file grew since the host was asked.
        bool larger = false;
        for (const auto& h : gHostSize)
          larger = larger ||
              OutputCopyCheck::localSize(calcdir + "/" + h.first) > h.second;
        const std::map<string, long long> before = gHostSize;
        if (larger && askHostSizes(patterns))
          for (auto& h : gHostSize) {
            const auto b = before.find(h.first);
            if (b != before.end())
              h.second = OutputCopyCheck::sizeAfterRecopy(
                  OutputCopyCheck::localSize(calcdir + "/" + h.first), b->second,
                  h.second);
          }
      }
    }
    if (!status && asked) {
      // What arrived whole is stored below, what did not is named.
      logErr("File Copy", "The copy of the output files failed: " + copyErrMessage);
      status = true;
    } else if (!status) {
      // Nobody can say what is whole, but what arrived is kept, and named.
      for (size_t k = 0; k < patterns.size() && !gCopyFailed; k++) {
        string listing;
        gCopyFailed = localconn->execout("\\ls -d -- " +
                          RCommand::quoteGlob(patterns[k]), listing) &&
                      !listing.empty();
      }
      if (gCopyFailed) {
        logErr("File Copy", "The copy of the output files failed: " + copyErrMessage);
        noteNotStored("some output files", "the copy from " + cpServerName +
                      " failed; what arrived is stored, but its last file may "
                      "be cut off");
        status = true;
      }
    }
  }

  if (status) {
    // One line per requested pattern: a wildcard that matched nothing is
    // normal (CP2K rarely writes *.cub or *.file30) and must read as such,
    // not as a copy that succeeded while files went missing (#720).
    string msg = "Successfully copied files from server";
    for (it=0; fileStrs[it]!=NULL; it++) {
      string base = fileStrs[it];
      base = base.substr(base.rfind('/') + 1);
      string listing;
      bool matched = localconn->execout(string("\\ls -d -- ") + RCommand::quoteGlob(base),
                                        listing);
      string line;
      if (matched && !listing.empty()) {
        for (size_t c = 0; c < listing.size(); c++)
          if (listing[c] == '\n' || listing[c] == '\r') listing[c] = ' ';
        line = base + ": " + listing;
      } else {
        line = "no files matched " + base;
      }
      msg += "\n" + line;
    }

    if (copyfile) {
      copyfile << msg << endl;
      copyfile.close();
    }

    logMessage("File Copy", msg);
  }
  else {
    string errMsg = "Could not get files from server--\nRCommand::get(" +
                    cpServerName + ", " + cpRemoteShell + ", " + cpUserName +
                    ", <elided>, {";
    for (it=0; fileStrs[it]!=NULL;  it++) {
      errMsg += fileStrs[it];
      errMsg += ",";
      // free memory now because we return before it is free'd otherwise
      free(fileStrs[it]);
    }
    free((char*)fileStrs);

    errMsg.resize(errMsg.length() - 1);
    errMsg += "}, " + calcdir + ") failed: " + copyErrMessage;

    if (copyfile) {
      copyfile << errMsg << endl;
      copyfile.close();
    }
    logErr("File Copy", errMsg);
    if (cpImportDir.empty())
      noteNotStored("the output files",
                    "the copy from " + cpServerName + " failed");

    return;
  }

  for (it=0; fileStrs[it]!=NULL; it++)
    free(fileStrs[it]);

  free((char*)fileStrs);

  // store files in database
  bool parsedMd = false;
  for (fi = filesToGet.list; fi; fi = fi->next) {
    if (fi->fileName == "ecce-parse-md.txt") parsedMd = true;
    if (fi->dbStoreContents) {

      // store data in database
      calcStoreData(fi->parseType, fi->callCount,
                    fi->fileName.c_str(), true);
    }

    if ((fi->dbStoreName || fi->dbStoreContents) &&
        !arrivedNotWhole(fi->fileName) && fi->dbStoreName) {
      noteEarlier(fi->fileName);
      // store file name in database
      calcPutOutFileName(fi->fileName, fi->parseType);
    }
  }

  // .cub, .cube, .trj, .rst, and .pmf files must be handled specially
  // because they were copied over from the compute server with a wildcard.
  // Need to figure out what got copied over with a local ls command
  // and then upload each of those to the data server
  //  One ls per pattern: ls exits non-zero when any of its patterns matches
  //  nothing, and execout then drops the files the others did match.
  string lsout, fileName;
  string storedExtra;
  auto storeMatches = [&](const char* pattern) {
    if (!localconn->execout(string("\\ls -d -- ") + pattern, lsout)) return;
    StringTokenizer files(lsout, "\n\r");
    while (!(fileName=files.next()).empty()) {
      if (arrivedNotWhole(fileName)) continue;
      noteEarlier(fileName);
      calcPutOutFileName(fileName, "");
      storedExtra += " " + fileName;
    }
  };
  storeMatches("*.cub");
  storeMatches("*.cube");
  storeMatches("*.pdos");
  storeMatches("results.h5");
  mdAnalysisFallback(parsedMd);
  // A file of these patterns that did not arrive at all is in no local list.
  // Only what ECCE stores is missed: the copy also brings files it does not.
  if (gHostSizeFinal)
    for (const auto& h : gHostSize) {
      bool named = false;
      for (fi = filesToGet.list; fi && !named; fi = fi->next)
        named = fi->fileName == h.first;
      if (!named && OutputCopyCheck::storedByPattern(
                        h.first, cpMdStoreTrj == "server",
                        cpRxnMetadynamicsTask == "yes"))
        (void)arrivedNotWhole(h.first);
    }

  //  The auxiliary output a code asks to keep (ORCA's .gbw).  Only a
  //  file that really arrived is stored; a failed job may leave none.
  {
    const JCode *jc = calculation->application();
    string retain;
    string only;
    if (jc != 0 && jc->get_string("RetainOutputFile", only) && !only.empty()) {
      std::istringstream names(only);
      while (names >> only)
        if (!arrivedNotWhole(only) && localconn->exists(tmpStorage + "/" + only)) {
          noteEarlier(only);
          calcPutOutFileName(only, "");
        }
    } else if (jc != 0 && jc->get_string("RetainAuxiliaryOutput", retain) &&
        retain == "yes") {
      vector<TypedFile> aux = jc->getCodeFiles(JCode::AUXILIARY_OUTPUT);
      for (size_t a = 0; a < aux.size(); a++) {
        if (!aux[a].name().empty() && !arrivedNotWhole(aux[a].name()) &&
            localconn->exists(tmpStorage + "/" + aux[a].name())) {
          noteEarlier(aux[a].name());
          calcPutOutFileName(aux[a].name(), "");
        }
      }
    }
  }

  if (cpRxnMetadynamicsTask == "yes") {
    for (const char* pattern : {"*.db", "*.movecs", "*.vmovecs", "*.vpp", "*.psp"})
      storeMatches(pattern);
  }
  logMessage("File Copy", storedExtra.empty()
             ? string("No cube, PDOS or other wildcard output files arrived")
             : "Wildcard output files stored:" + storedExtra);
  if (!gMaybeOld.empty())
    logMessage("File Copy", maybeOldNote(gMaybeOld.size()));

  if (cpMdStoreTrj != "none") {
    bool uploadTrj = false;
    bool uploadRst = false;
    bool uploadPmf = false;
    if (localconn->execout("\\ls -d -- *.trj", lsout)) {
      StringTokenizer trjFiles(lsout, "\n\r");
      while (!(fileName=trjFiles.next()).empty()) {
        if (cpMdStoreTrj == "server") {
          if (!arrivedNotWhole(fileName)) {
            noteEarlier(fileName);
            calcPutOutFileName(fileName, "");
          }
        } else
          uploadTrj = true;
      }
    }

    if (localconn->execout("\\ls -d -- *.rst", lsout)) {
      StringTokenizer rstFiles(lsout, "\n\r");
      while (!(fileName=rstFiles.next()).empty()) {
        if (cpMdStoreTrj == "server") {
          if (!arrivedNotWhole(fileName)) {
            noteEarlier(fileName);
            calcPutOutFileName(fileName, "");
          }
        } else
          uploadRst = true;
      }
    }

    if (localconn->execout("\\ls -d -- *.pmf", lsout)) {
      StringTokenizer pmfFiles(lsout, "\n\r");
      while (!(fileName=pmfFiles.next()).empty()) {
        if (cpMdStoreTrj == "server") {
          if (!arrivedNotWhole(fileName)) {
            noteEarlier(fileName);
            calcPutOutFileName(fileName, "");
          }
        } else
          uploadPmf = true;
      }
    }

    int uploadCount = 0;
    if (uploadTrj)
      uploadCount++;
    if (uploadRst)
      uploadCount++;
    if (uploadPmf)
      uploadCount++;

    if (uploadCount > 0) {
      fileStrs = (char**)malloc((uploadCount+1)*sizeof(char*));
      uploadCount = 0;
      string fileStr;
      if (uploadTrj) {
        fileStr = calcdir + "/*.trj";
        fileStrs[uploadCount++] = strdup(fileStr.c_str());
      }
      if (uploadRst) {
        fileStr = calcdir + "/*.rst";
        fileStrs[uploadCount++] = strdup(fileStr.c_str());
      }
      if (uploadPmf) {
        fileStr = calcdir + "/*.pmf";
        fileStrs[uploadCount++] = strdup(fileStr.c_str());
      }
      fileStrs[uploadCount] = NULL;

      // upload files to NWFS archive
      logMessage("Benchmark", "Before upload to NWFS archive");

      // JACK:  These "cp..." variables are the ones that need to be
      // derived from the user's nwfs configuration rather than being
      // hardwired like they are now.  At least these three should not
      // be hardwired:  cpArchiveUserName, cpArhiveRootDir, <password>
      // The <password> I didn't put in a variable name for slightly
      // better security

      string msg;
      MachinePreferences *prefs = MachinePreferences::lookup("nwfs");
      if (prefs != NULL) {
        const string cpArchiveName = "n2.emsl.pnl.gov";
        const string cpArchiveShell = "sftp";
        string cpArchiveRootDir = prefs->getRemoteDirectory();
        string cpArchiveUserName = prefs->getUsername();
      
        cpArchiveRootDir += TempStorage::getJobRunDirectoryPath(
                                                  calculation->getURL());
        status = RCommand::put(copyErrMessage, cpArchiveName, cpArchiveShell,
                               cpArchiveUserName, "",
                               (const char**)fileStrs, cpArchiveRootDir);
        logMessage("Benchmark", "After upload to NWFS archive");
 
        if (status) {
          msg = "Successfully copied files to NWFS archive--\nRCommand::put(" +
                       cpArchiveName + ", " + cpArchiveShell + ", " +
                       cpArchiveUserName + ", <elided>, {";
          msg.resize(msg.length() - 1);
          msg += "}, " + calcdir + ") succeeded";
        } else {
          msg = "Could not copy files to NWFS archive--\nRCommand::put(" +
                       cpArchiveName + ", " + cpArchiveShell + ", " +
                       cpArchiveUserName + ", <elided>, {";
          msg.resize(msg.length() - 1);
          msg += "}, " + calcdir + ") failed: " + copyErrMessage;
        }
      } else {
        msg ="Could not copy files to NWFS archive: NWFS access not configured";
      }
 
      string nwfsFileName = calcdir + "/.eccejobstore.nwfs";
      ofstream nwfsfile;
      nwfsfile.open(copyFileName.c_str(), (ios::out | ios::trunc));
      if (!nwfsfile) {
        string errMsg = "Could not open archive log file '" + nwfsFileName +
                        "' for writing";
        logErr("File System", errMsg);
      }
 
      if (nwfsfile) {
        nwfsfile << msg << endl;
        nwfsfile.close();
      }
 
      logMessage("File Archive", msg);
 
      for (it=0; fileStrs[it]!=NULL; it++)
        free(fileStrs[it]);
 
      free((char*)fileStrs);
   
    }
  }
}

// ------------------------------------------------------------------------- //
// Log a goodbye message.
// ------------------------------------------------------------------------- //
void goodbye(int exitStatus)
{
  // construct the message
  string msg = programName;
  if (exitStatus == 0) 
    msg += " terminating normally, exit status ";
  else
    msg += " terminating abnormally, exit status ";

  char buf[8];
  (void)sprintf(buf, "%d", exitStatus);
  msg += buf;

  logMessage("eccejobstore exit", msg);
}


// ------------------------------------------------------------------------- //
// Initialize everything but RCommand connection, Messaging, and DB.
// ------------------------------------------------------------------------- //
void init(void)
{
  // read environment variables
  envRead();

  //Setup EDSI communications to begin working with server.

  // read parameters from the configuration file
  configRead(cpConfigFileName);

  // initialize other global variables
  filesToGet.count = 0;
  filesToGet.list = (FileInfoStruct *)0;
}

void msgDispatch(void)
{
  vsubscriber->processMessage();
}

// ------------------------------------------------------------------------- //
// Initialize Messaging.
// ------------------------------------------------------------------------- //
void initMessaging(void)
{
  if (vsubscriber == (JMSSubscriber*)0) {

    vsubscriber = new JMSSubscriber("EcceJobStore");

    bool status = true;
    status &= vsubscriber->subscribe("ecce_url_renamed",calcRenamedMCB);
    status &= vsubscriber->subscribe("ecce_url_removed",calcRemovedMCB);
    status &= vsubscriber->subscribe("ecce_quit",ecceExitMCB);
    status &= vsubscriber->subscribe("ecce_ejs_kill",ejsKillMCB);
    // Subscribes at the broker (must happen AFTER all subscribe calls).
    // The socket below is the subscriber's wake-up pipe: libmosquitto's
    // thread never calls into this loop, which polls the pipe instead.
    status &= vsubscriber->startSubscriber();

    if (!status)
      logErr("Messaging", "Unable to subscribe to one or more message types");

    int msgsocket = vsubscriber->getSocketID();

    if (msgsocket == -1)
      // Should this result in calling fail()?
      logErr("Messaging", "Subscriber socket is -1");

    vMsgFd = msgsocket;
  }
}

void exitMessaging(void)
{
  if (vsubscriber != (JMSSubscriber*)0) {
    // Have to remove from event loop
    vMsgFd = -1;
    delete vsubscriber;
    vsubscriber = (JMSSubscriber*)0;
  }
}

// ------------------------------------------------------------------
//
void initCache(void)
{
  // localconn may be corrupted so just don't even mess with looking at
  // the old one--leave it as a memory leak
  // Only exec/execout/cd go through localconn, so direct mode can serve it.
  localconn = new RCommand("system", "", "bash", "", "", "", "", "", "", "");
  if (localconn->isOpen())
    logMessage("System", "Started local RCommand connection");
  else
    restart("System", "Unable to establish local RCommand connection");

  if (!localconn->cd(tmpStorage)) {
    string message =  "Unable to cd to local calculation cache directory " +
                      tmpStorage;
    fail("Cache not found ", message);
  }
}  

// ------------------------------------------------------------------------- //
// Initialize DAV
// ------------------------------------------------------------------------- //
void initDAV(void)
{
  calcLoad();

  jobparser = jobparserGet();
  logMessage("Cache", "Successfully started property parsing cache");
}

// ------------------------------------------------------------------------- //
// Establish RCommand connection with the compute server and start the
// job monitor.  Also start local RCommand for invoking parsing scripts.
// ------------------------------------------------------------------------- //
void initConn(void)
{
  RefMachine* refMachine = RefMachine::refLookup(cpServerRef);
  EE_RT_ASSERT(refMachine,EE_FATAL,"No RefMachine object");

  cpServerName = refMachine->fullname();

  string message;
  if (nodeForRestart == "")
    message = "Connecting to compute server " + cpServerName + " as " +
              cpUserName + " via " + cpRemoteShell;
  else
    message = "Connecting to head compute node " + nodeForRestart +
              " of compute server " + cpServerName + " as " + cpUserName +
              " via " + cpRemoteShell;

  logMessage("Compute Server", message);

  cpLocalShell = refMachine->shell();

  string shellPath = refMachine->shellPath();
  string libPath = refMachine->libPath();
  string sourceFile = refMachine->sourceFile();
  string frontendMachine = refMachine->frontendMachine();
  string frontendBypass = refMachine->frontendBypass();

  const char* comms = getenv("ECCE_JOB_COMMS");
  if (comms && (string(comms) == "socket" || string(comms) == "socketlocal"))
    logMessage("Compute Server", string("ECCE_JOB_COMMS=") + comms +
               " is no longer supported; monitoring over stdio");

  if (nodeForRestart == "") {
    if (remoteconn == (RCommand*)0)
      remoteconn = new RCommand(cpServerName, cpRemoteShell, cpLocalShell,
                                cpUserName, "", frontendMachine, frontendBypass,
                                shellPath, libPath, sourceFile);
  } else
    (void)remoteconn->hop(nodeForRestart, cpLocalShell, cpUserName,
                          "", shellPath, libPath, sourceFile);

  if (remoteconn->commError() != "") {
    message = "Failure to connect to compute server: " +
              remoteconn->commError();
    logMessage("Compute Server", message);
  }

  // A reconnecting control client stays attached while this first monitor
  // login performs any password/TOTP exchange. Once the compute connection
  // is live, detach this monitor's streams and let its supervisor report
  // readiness before the client closes SSH.
  if (gWorkerStartupFd >= 0) {
    const int readyFd = gWorkerStartupFd;
    gWorkerStartupFd = -1;
    const bool connected = remoteconn && remoteconn->isOpen();
    const bool detached = connected &&
        detachWorkerProcess(gWorkerStartupLog);
    const char ready = detached ? 'R' : 'E';
    (void)write(readyFd, &ready, 1);
    close(readyFd);
    if (!detached) exit(4);
  }
}


void initMon(void)
{
  string message;

  if (remoteconn->isOpen()) {
    // specify command to invoke eccejobmonitor
    // -progress: this job store relays jmPROG; an older one would treat it
    // as a protocol error, so the monitor sends it only when asked.
    // python3 3.6 or newer runs eccejobmonitor; a host without it runs the
    // Perl twin eccejobmonitor.pl (Launch copies both). Chosen here, not at
    // launch, so a reconnect picks it again.
    string monitorCmd = "python3 eccejobmonitor";
    string interpreter = "python3";
    // ECCE_MONITOR_INTERPRETER=perl skips the python3 test (tests, and a
    // host whose python3 is unsuitable in a way the version test cannot see).
    const char* forced = getenv("ECCE_MONITOR_INTERPRETER");
    const bool skipPython = forced != NULL && string(forced) == "perl";
    if (skipPython || !remoteconn->exec("python3 -c 'import sys; "
                          "sys.exit(0 if sys.version_info >= (3, 6) else 1)'")) {
      if (remoteconn->exec("perl -e 'exit 0'")) {
        monitorCmd = "perl eccejobmonitor.pl";
        interpreter = "perl";
      } else {
        fail("eccejobstore", "The compute host " + cpServerName +
             " has neither python3 (version 3.6 or newer) nor perl, so the "
             "job monitor cannot run there");
      }
    }
    logMessage("Job Monitor", "Compute host runs the job monitor with " +
               interpreter);
    string cmd = monitorCmd + " -configFile eccejobmonitor.conf"
                 " -progress 1";

    if (cpJobId != "")
      cmd += " -jobId " + cpJobId;

    string bookmarkStr = "0";

    tmpStorage = localDirectory();
    logMessage("Local cache directory", tmpStorage);
    bookmarkFileName = tmpStorage + "/bookmark";
    parseIn = tmpStorage + "/parseIn";

    if (restartFlag) {
      ifstream bookmarkFile(bookmarkFileName.c_str());
      if (bookmarkFile) {
        char buf[64];
        bookmarkFile.getline(buf, 64);
        bookmarkStr = buf;
        bookmarkFile.close();

        if (bookmarkStr == "EOF")
          fail("eccejobstore",
               "Cannot re-parse frequency 'last' type properties");
      }
    } else
      // make sure nothing is left over from previous invocations
      (int)unlink(bookmarkFileName.c_str());

    cmd += " -bookmark " + bookmarkStr;

    // The value echoed below serves as the indicator in output that something
    // went wrong--unexpected exit from eccejobmonitor.  It is more reliable
    // than looking for a "+go+" prompt, which a bumped connection could send
    // while the monitor is still running fine
    cmd += "; echo eccejobmonitor_went_bye_bye";

    // cd to the calculation directory so all paths can be relative
    if (!remoteconn->cd(cpRemoteDir)) {
      message = "Unable to cd on the compute server to calculation directory "+
                cpRemoteDir + " " + remoteconn->commError();
      restartSystem("System", message);
    }

    // A Reconnect of another calculation that ran here before must not take
    // this job's files (Launch::runFolderHolds).
    // Only into the empty file the launch left.
    if (cpJobId != "" && cpImportDir.empty() && !gReparse)
      (void)remoteconn->exec("[ -e .ecce.job ] && [ ! -s .ecce.job ] && echo " +
                             RCommand::quotePath(cpJobId) + " > .ecce.job");

    {
      // infinite timeout
      remoteconn->streamTimeout(-1);

      // The monitor's stdout/stderr come back on a pipe and the framed
      // protocol is read from it as usual.
      // On the login initConn() made: a second login would cost a
      // two-factor site another code for every monitored job.
      if (!remoteconn->startStream(cmd, true))
        restartSystem("System", remoteconn->commError());
      logMessage("Job Monitor",
                 "Started job monitor (stdio comms) with command: " + cmd);

      // set file descriptor for stdio monitoring
      fdesc = remoteconn->streamFd();
    }
  } else {
    string why = remoteconn->commError();
    // An unanswering host is waited for, not parked as a refused login.
    if (nodeForRestart == "" && !remoteconn->loginCancelled() &&
        !remoteconn->loginRefused() &&
        (remoteconn->loginUnreachable() || RCommand::hostDidNotAnswer(why))) {
      if (parkAndWait(why)) {
        initMon();
        return;
      }
      why = remoteconn->commError();
    }
    // A cancelled or refused login parks the job for good (5): a restart
    // would only put the same question to the user again.
    if (remoteconn->loginCancelled() || remoteconn->loginRefused()) {
      if (remoteconn->loginCancelled())
        why = "login to " + cpServerName + " cancelled or not answered; jobs on " +
              cpServerName + " wait for a new login";
      parkQuiet = !remoteconn->loginPrompted();
      logInfo("eccejobstore", "parked until Reconnect or the next session start");
      park("System", why, 5);
    }
    restartSystem("System", why);
  }
}


// Replace the pending timeout; 0 clears it.
void setTimeout(const unsigned long& milliseconds)
{
  timeoutMilliseconds = milliseconds;
  if (milliseconds != 0) {
    clock_gettime(CLOCK_MONOTONIC, &timeoutDeadline);
    timeoutDeadline.tv_sec += milliseconds / 1000;
    timeoutDeadline.tv_nsec += (long)(milliseconds % 1000) * 1000000L;
    if (timeoutDeadline.tv_nsec >= 1000000000L) {
      timeoutDeadline.tv_sec++;
      timeoutDeadline.tv_nsec -= 1000000000L;
    }
  }
}

// Milliseconds until the pending timeout (0 if due), -1 if none.
static int timeoutRemaining(void)
{
  if (timeoutMilliseconds == 0)
    return -1;
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  long long ns = (long long)(timeoutDeadline.tv_sec - now.tv_sec) * 1000000000LL +
                 (timeoutDeadline.tv_nsec - now.tv_nsec);
  if (ns <= 0)
    return 0;
  return (int)((ns + 999999) / 1000000);
}

// Milliseconds until the monitor's silence counts as out of contact (0 if
// it does now), -1 when already reported.
static int contactRemaining(void)
{
  if (gContactLost || gLastHeard == 0)
    return -1;
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  long long ms = (long long)(gLastHeardMono.tv_sec + gContactSeconds -
                             now.tv_sec) * 1000LL +
                 (gLastHeardMono.tv_nsec - now.tv_nsec) / 1000000LL;
  return ms <= 0 ? 0 : (int)ms;
}

// ------------------------------------------------------------------------- //
// Get the calculation output from eccejobmonitor.
// Return if successful, exit otherwise.
// ------------------------------------------------------------------------- //
// Blocks of a Batch=yes parse type wait here while the monitor has more to
// send: a finished log's 10001 energy frames were 20000 script runs (#545).
static vector<PropBatch> gBatches;
static int gBatchBlocks = 0;
static size_t gBatchBytes = 0;
static string gBookmark;
static const int BATCH_MAX_BLOCKS = 2000;
static const size_t BATCH_MAX_BYTES = 4*1024*1024;
static const int BATCH_IDLE_MILLISECONDS = 200;

static void bookmarkWrite(void)
{
  ofstream bookmarkFile(bookmarkFileName.c_str(), (ios::out | ios::trunc));
  if (bookmarkFile) bookmarkFile << gBookmark << endl;
}

// The bookmark moves only here for waiting blocks, so a store that stops
// before this has the monitor send them again.  It is written before the
// scripts run, as for a single block: steps are appended, so blocks sent
// again after a stop half way would be stored twice.
static void storeBatches(void)
{
  if (gBatches.empty()) return;
  vector<PropBatch> batches;
  batches.swap(gBatches);
  gBatchBlocks = 0;
  gBatchBytes = 0;
  bookmarkWrite();
#ifndef DONT_STORE
  for (size_t i = 0; i < batches.size(); i++) {
    const string& type = batches[i].parseType;
    const vector<int> lost = batches[i].store(
        [&type](const string& data, int callCount, bool quiet) {
          return calcStoreData(type, callCount, data.c_str(), false, quiet);
        });
    if (lost.size() > PropBatch::MAX_REPORTED)
      logPrint(ActivityLog::ERROR, "Parser",
               std::to_string(lost.size()) + " of " +
               std::to_string(batches[i].blocks.size()) + " blocks of " +
               type + " could not be parsed; the last is block " +
               std::to_string(lost.back()));
  }
#endif
}

static void batchAdd(const string& parseType, int callCount, const string& data)
{
  size_t i = 0;
  while (i < gBatches.size() && gBatches[i].parseType != parseType) i++;
  if (i == gBatches.size()) {
    gBatches.push_back(PropBatch());
    gBatches[i].parseType = parseType;
  }
  gBatches[i].add(callCount, data);
  gBatchBytes += data.length();
  if (++gBatchBlocks >= BATCH_MAX_BLOCKS || gBatchBytes >= BATCH_MAX_BYTES)
    storeBatches();
}


// Declare static data buffer for performance
static char databuf[MAX_BLOCK_LENGTH];

enum ReadState {idState, countState, dataState};

void getJobMonitorInput(int fid)
{
  static enum ReadState readState = idState;
  static int needRead = 1;
  static int readTries = 0;
  static char* dataptr = databuf;
  static string nonMonStr = "";
  static char seqCode;
  static bool ignoreFlag = false;

  int nbytes = read(fid, dataptr, needRead);
  if (nbytes > 0)
    contactHeard();

  if (nbytes == needRead) {
    readTries = 0;

    if (readState == idState) {
      if (*databuf == '\001') {
        ignoreFlag = false;
        readState = countState;
        needRead = 5;

        if (nonMonStr != "") {
          logErr("Skipped output not from eccejobmonitor", nonMonStr);
          nonMonStr = "";
        }
      } else if (!ignoreFlag) {
        // append a single character
        nonMonStr += *databuf;

        if (nonMonStr.find("eccejobmonitor_went_bye_bye") != string::npos) {
          logErr("Unexpected eccejobmonitor exit", nonMonStr);
          restartSystem("eccejobmonitor", "Job monitor has died");
        }
      }
    } else if (readState == countState) {
      readState = dataState;
      dataptr = databuf;
      seqCode = *databuf;
      databuf[5] = '\0';
      needRead = atoi(&databuf[1]);

      if (needRead <= 0) {
        string msg = "eccejobmonitor message has invalid "
                     "continuation/length field: ";
        msg += databuf;
        restart("eccejobmonitor", msg);
      }
    } else {
      // null terminate the data even for partial reads
      dataptr[needRead] = '\0';

      readState = idState;
      dataptr = databuf;
      needRead = 1;

      // process the message
      setTimeout(PROCESS_TIMEOUT_MILLISECONDS);

      // Results stay in the order of the output; progress is no result.
      if (seqCode!=MSG_BLOCK_M_OF_N && seqCode!=MSG_BLOCK_N_OF_N &&
          strcmp(databuf, "jmPROP") != 0 && strcmp(databuf, "jmPROG") != 0)
        storeBatches();

      if (seqCode==MSG_BLOCK_M_OF_N || seqCode==MSG_BLOCK_N_OF_N)
        interactProperty(databuf, seqCode);
      else if (strcmp(databuf, "jmPROP") == 0)
        interactProperty(&databuf[7], seqCode);
      else if (strcmp(databuf, "jmPROG") == 0)
        interactProgress(&databuf[7]);
      else if (strcmp(databuf, "jmUP") == 0)
        interactUp(&databuf[5]);
      else if (strcmp(databuf, "jmSTATUS") == 0)
        interactStatus(&databuf[9]);
      else if (strcmp(databuf, "jmFILE") == 0)
        interactFile(&databuf[7]);
      else if (strcmp(databuf, "jmEOFS") == 0)
        filesFlag = true;
      else if (strcmp(databuf, "jmERROR") == 0)
        interactError(&databuf[8]);
      else if (strcmp(databuf, "jmNODE") == 0) {
        interactNode(&databuf[7]);
        doneFlag = true;
      } else if (strcmp(databuf, "jmDONE") == 0) {
        doneFlag = true;
      } else {
        if (*databuf != '\0') {
          string msg = "Unrecognized eccejobmonitor message type: '";
          msg += databuf;
          msg += "'";
          restart("eccejobmonitor", msg);
        } else
          restartSystem("eccejobmonitor",
                        "Possible eccejobmonitor exception (killed?)");
      }
    }

  } else if (nbytes > 0) {
    readTries = 0;

    // partial message read, update counts and keep trying for remainder
    needRead -= nbytes;
    dataptr += nbytes;
  } else {
    readTries++;

    if (nbytes == 0)
      logErr("eccejobmonitor", "Read failed (read of 0 bytes)--retrying");
    else if (errno == EINTR)
      logErr("eccejobmonitor", "Read failed (caused by signal)--retrying");
    else
      logErr("eccejobmonitor", "Read failed (not a signal)--retrying");

    if (readTries >= MAX_READ_TRIES)
      restartSystem("eccejobmonitor",
                    "Job monitor has died (exceeded maximum read retries)");
  }

  setTimeout(readTimeoutMilliseconds);
}


#ifdef _WIN32
// poll() for CRT pipe descriptors, which WSAPoll cannot watch: a pipe is ready
// when it holds data or its writer has gone; anything else is a socket.
static int winPoll(struct pollfd* fds, int n, int timeoutMs)
{
  ULONGLONG start = GetTickCount64();
  for (;;) {
    int ready = 0;
    for (int i = 0; i < n; i++) {
      fds[i].revents = 0;
      if (fds[i].fd < 0) continue;
      HANDLE h = (HANDLE)_get_osfhandle(fds[i].fd);
      DWORD avail = 0;
      if (h != INVALID_HANDLE_VALUE && GetFileType(h) == FILE_TYPE_PIPE) {
        if (PeekNamedPipe(h, 0, 0, 0, &avail, 0))
          fds[i].revents = avail > 0 ? POLLIN : 0;
        else
          fds[i].revents = POLLHUP;
      } else {
        struct pollfd one = fds[i];
        if (poll(&one, 1, 0) > 0) fds[i].revents = one.revents;
      }
      if (fds[i].revents) ready++;
    }
    if (ready > 0 || timeoutMs == 0) return ready;
    if (timeoutMs > 0 && GetTickCount64() - start >= (ULONGLONG)timeoutMs)
      return 0;
    Sleep(10);
  }
}
#define poll winPoll
#endif

// Wait for and handle one round of events: queued signals first, then an
// expired timeout, then input from the monitor and the broker.
static void processEvents(int monFd)
{
  const short ready = POLLIN | POLLHUP | POLLERR | POLLNVAL;
  for (;;) {
    struct pollfd fds[3] = {
      {sigPipe[0], POLLIN, 0}, {monFd, POLLIN, 0}, {vMsgFd, POLLIN, 0}};

    int wait = timeoutRemaining();
    const int contact = contactRemaining();
    if (contact >= 0 && (wait < 0 || contact < wait))
      wait = contact;
    const bool batchWait = !gBatches.empty() &&
                           (wait < 0 || wait > BATCH_IDLE_MILLISECONDS);
    const int nready = poll(fds, 3, batchWait ? BATCH_IDLE_MILLISECONDS : wait);
    if (nready == 0 && batchWait) {
      setTimeout(PROCESS_TIMEOUT_MILLISECONDS);
      storeBatches();
      setTimeout(readTimeoutMilliseconds);
      return;
    }
    if (nready < 0) {
      if (errno == EINTR)
        continue;
      restartSystem("eccejobstore", string("poll failed: ") + strErrno());
    }

    if (fds[0].revents & POLLIN) {
      dispatchSignals();
      return;
    }

    if (timeoutRemaining() == 0) {
      unsigned long ms = timeoutMilliseconds;
      timeoutMilliseconds = 0;
      handleTimeout(ms);
      return;
    }

    // Only while nothing is waiting from the monitor: a backlog read after
    // a long property store is contact, not silence.
    if (!(fds[1].revents & ready) && contactRemaining() == 0)
      contactLost();

    bool handled = false;
    if (fds[1].revents & ready) {
      getJobMonitorInput(monFd);
      handled = true;
    }
    // vMsgFd may have been closed by a callback above.
    if (!doneFlag && (fds[2].revents & ready) && vMsgFd == fds[2].fd) {
      msgDispatch();
      handled = true;
    }
    if (handled)
      return;
  }
}

void interactGetOutput(void)
{
  doneFlag = false;
  contactInit();
  setTimeout(readTimeoutMilliseconds);

#ifdef BENCHMARK
  ETimer time;
  time.start();
#endif

  while (!doneFlag)
    processEvents(fdesc);

#ifdef BENCHMARK
  time.stop();
  message =  "Parsing output file took ";
  message += time.elapsedTime();
  logInfo("Benchmark", message);
#endif

  // clear timeout
  setTimeout(0);

  if (remoteconn != (RCommand*)0)
    remoteconn->stopStream();
}


// ------------------------------------------------------------------------- //
// Print the given communications message to the log file.
// ------------------------------------------------------------------------- //
void logMessage(const char* event, const string& msg)
{
  logPrint(ActivityLog::MESSAGE, event, msg);
}

// ------------------------------------------------------------------------- //
// Print the given information message to the log.
// ------------------------------------------------------------------------- //
void logInfo(const char* event, const string& msg)
{
  if (ecceJobLogAll)
    logPrint(ActivityLog::INFO, event, msg);
}

// ------------------------------------------------------------------------- //
// Print the given message to the log file,
// prefixed by an error indication and followed by a newline.
// ------------------------------------------------------------------------- //
void logErr(const char* event, const string& msg)
{
  logPrint(ActivityLog::ERROR, event, msg);
  logNumErrors++;
}

// ------------------------------------------------------------------------- //
// Print the given prefix and message to the log file,
// followed by a newline.
// ------------------------------------------------------------------------- //

void logPrint(const ActivityLog::EventType type,
              const char* event, const string& msg)
{
  if (logModeJobStore!=::LOGMODE_NO && event && !msg.empty()) {
    TDateTime date;
    string logEntry = ActivityLog::entry(type, event, date, msg.c_str());
    // Always echo to stderr too, not just as a fallback when the DAV job
    // log write itself fails below. fail()/restart()/restartSystem() can
    // all be reached before logIsOpen is ever set true (any early
    // failure in init()/initConn()/initDAV(), before the calc's own DAV
    // resource has loaded) -- previously logIsOpen==false meant the
    // *entire* failure reason was silently dropped, with nothing written
    // anywhere: eccejobstore.log (stdout+stderr, captured by
    // eccejobmaster's own redirect) came back completely empty even for
    // a real, specific failure, making this class of bug nearly
    // impossible to diagnose after the fact from the logs alone.
    cerr << programName << ": " << logEntry << endl;
    if (logIsOpen) {
      if (!calculation->appendJobLog(logEntry.c_str())) {
        // don't set logIsOpen to false--make it try to append to the log
        // each time because on calc renames it can fail intermittently
        // logIsOpen = false;
      }
    }
  }
}


// ------------------------------------------------------------------------- //
// Print bundle of messages received from the cache when the parser returns.
// We will trust that the entries have already been put in an Activity Log
// format.
// ------------------------------------------------------------------------- //
void logActivityBundle(const string& activities)
{
  if (logModeJobStore!=::LOGMODE_NO && !activities.empty()) {
    if (logIsOpen) {
      if (!calculation->appendJobLog(activities.c_str())) {
        // don't set logIsOpen to false--make it try to append to the log
        // each time because on calc renames it can fail intermittently
        // logIsOpen = false;
        cerr << programName << ": " << activities << endl;
      }
    }
  }
}


void convertToNewlines(char* data)
{
  char* ptr;
  for (ptr=data; *ptr != '\0'; ptr++)
    if (*ptr == '\002')
      *ptr = '\n';
}


void interactProperty(char* propData, char seqCode)
{
  static bool batch;
  static string block;
  static int callCount;
  static string parseType;
  FILE* parseInFile = NULL;
  char *props;

  if (seqCode==MSG_BLOCK_1_OF_1 || seqCode==MSG_BLOCK_1_OF_N) {
    // get bookmark file position and save it to a file for restarting
    string bookmarkStr = firstToken(propData);
    if (bookmarkStr == "")
      restart("eccejobmonitor",
              "Unexpected end of calculation output (wanted bookmark)");

    parseType = nextToken();
    if (parseType == "")
      restart("eccejobmonitor",
              "Unexpected end of calculation output (wanted parse type)");

    // get call count
    char* countStr = nextToken();
    if (countStr==NULL || *countStr=='\0')
      restart("eccejobmonitor",
              "Unexpected end of calculation output (wanted count)");

    callCount = atoi(countStr);

    props = nextToken();

    batch = jobparser->takesBatch(cpCodeName, parseType);
    block.clear();
    if (!batch) {
      storeBatches();
      gBookmark = bookmarkStr;
      bookmarkWrite();
    } else {
      gBookmark = bookmarkStr;
    }

    if (!batch && (parseInFile = fopen(parseIn.c_str(), "w")) == NULL) {
      string errMsg = "Could not open property parse input file '" + parseIn +
                      "' for write";
      restart("System", errMsg);
    }
  } else {
    props = firstToken(propData);

    if (!batch && (parseInFile = fopen(parseIn.c_str(), "a+")) == NULL) {
      string errMsg = "Could not open property parse input file '" + parseIn +
                      "' for append";
      restart("System", errMsg);
    }
  }

  if (props==NULL || *props=='\0')
    restart("eccejobmonitor",
            "Unexpected end of calculation output (wanted property data)");

  convertToNewlines(props);

  if (batch) {
    block += props;
    if (seqCode==MSG_BLOCK_1_OF_1 || seqCode==MSG_BLOCK_N_OF_N)
      batchAdd(parseType, callCount, block);
    return;
  }

  int proplen = strlen(props);
  if (fwrite(props, 1, proplen, parseInFile) != proplen) {
    string errMsg = "Could not write data to property parse input file '" +
                    parseIn + "'";
    restart("System", errMsg);
  }

  fclose(parseInFile);
  parseInFile = NULL;

  if (seqCode==MSG_BLOCK_1_OF_1 || seqCode==MSG_BLOCK_N_OF_N) {
#if (!defined(INSTALL) && defined(DEBUG))
    ETimer time;
    time.start();
#endif

#ifdef BENCHMARK
    string message = "storing property (count): " + parseType + " (";
    message += countStr;
    message +=  ")";
    logInfo("Benchmark", message); 
#endif
#ifndef DONT_STORE
    // store data in database
    calcStoreData(parseType, callCount, NULL, false);
#endif

#if (!defined(INSTALL) && defined(DEBUG))
    time.stop();
    cout << "Storing data took " << time.elapsedTime() << endl;
#endif
  }
}


void interactUp(char* upData)
{
  string msg = firstToken(upData);

  const string second = nextToken();
  if (second == "queue") {
    // Why the pending job waits (#641); the monitor sends it on a change.
    const char *value = nextToken();
    queueWaitStore(QueueWait::text(value ? value : ""));
    return;
  }
  msg += ": job monitor running on ";
  msg += second;

  logMessage("eccejobmonitor", msg);

  // A queued job sends no progress, so the heartbeat is what tells the
  // Organizer the queue state is fresh ("updated n s ago", #606).  Older
  // Organizers read any value but "lost <epoch>" as in contact.
  static time_t sent = 0;
  const time_t now = time(0);
  if (calculation && !gContactLost && now - sent >= 50 &&
      calculation->getState() == ResourceDescriptor::STATE_SUBMITTED) {
    sent = now;
    const string value = "ok " + std::to_string((long)now);
    sendNotify("ecce_url_progress", "contact", value);
    contactStore(value);
  }
}


// scripts/gensub's determineStatus()/defineStatusSymbols() write one of
// these numeric exit codes into the job's status file when the code did
// not finish cleanly; the codes themselves never reach any UI (#--- job
// shows only "incomplete" in Organizer, see gensub's own comments beside
// each "setting status to failed" echo).  This is the same set of codes
// gensub defines -- keep it in sync with scripts/gensub's
// defineStatusSymbols() if a new one is ever added there.
string unsuccessfulReason(int status)
{
  switch (status) {
    case 211:
      return "the job's input/output file did not exist when it "
             "finished (exit code 211)";
    case 221:
      return "an unexpected core file was found after the job exited "
             "(exit code 221)";
    case 231:
      return "the code exited 0 but printed no normal-termination line "
             "(exit code 231)";
    case 241:
      return "the code stopped without converging (exit code 241)";
    case 251:
      return "a module could not be loaded on the node the job ran on "
             "(exit code 251)";
    default: {
      char buf[64];
      snprintf(buf, sizeof(buf), "job exited with status %d", status);
      return string(buf);
    }
  }
}

void interactStatus(char* statusData)
{
  // cleanup temp properties before updating state

  static int lastStatus = -1;
  gStateReported = true;

  int status = 0;
  bool emptyStatus = (statusData==NULL || *statusData=='\0');

  if (emptyStatus)
    status = 302;
  else
    status = atoi(statusData);

  if (!emptyStatus) {
    const string sd = statusData;
    size_t p = sd.find(" state=");
    if (p != string::npos)
      gSchedState = sd.substr(p + 7, sd.find(' ', p + 7) - (p + 7));
    p = sd.find(" end=");
    if (p != string::npos)
      gSchedEndTime = JobLogDates::parse(sd.substr(p + 5));
  }

  if (lastStatus != status) {
    lastStatus = status;
    // update state in database
    if (status == 305) {
      // The scheduler ended the job (out of memory, time limit, ...): the
      // output and properties are kept, as for a run that did not
      // converge; the reason is made in cleanup() (#649).
      gUnsuccessfulStatus = status;
      calcUpdateState(ResourceDescriptor::STATE_UNSUCCESSFUL);
      logMessage("Calculation Incomplete",
                 JobLogDates::schedulerEndReason(gSchedState));
    } else if (status == 0) {
      gUnsuccessfulStatus = 0;
      calcUpdateState(ResourceDescriptor::STATE_COMPLETED);
    } else if (status == 301) {
      gUnsuccessfulStatus = 0;
      queueWaitStore("");
      calcUpdateState(ResourceDescriptor::STATE_RUNNING);

      // special STTR reaction rate study logic to reset the state of all
      // follow-on tasks to force input file regeneration because it's likely
      // the chemical system has changed (GEOMTRACE property)
      Resource* parent =
                EDSIFactory::getResource(calculation->getURL().getParent());
      if (parent && parent->getApplicationType()==ResourceDescriptor::AT_REACTION_STUDY) {
        calculation->resetReactionTasks();
      }
    } else if (status == 302) {
      gUnsuccessfulStatus = 0;
      // 302 only means the job is gone.  It is a cancel only if the user
      // asked for one (RunMgmt::terminate); read it fresh, the request was
      // made by another process.
      if (calculation && calculation->killRequested()) {
        calcUpdateState(ResourceDescriptor::STATE_KILLED);
      } else {
        gFailReason = emptyStatus
          ? "The job monitor sent an empty status (possible file system "
            "problem on the compute server, disk full?) and the job was "
            "not cancelled by the user"
          : "The job ended with neither an output file nor a status file, "
            "and was not cancelled by the user";
        logErr("eccejobmonitor", gFailReason);
        gStatusUnavailable = !emptyStatus;
        calcUpdateState(ResourceDescriptor::STATE_SYSTEM_FAILURE);
      }
    } else if (status == 303) {
      gUnsuccessfulStatus = 0;
      calcUpdateState(ResourceDescriptor::STATE_LOADED);
    } else if (status == 304) {
      // The scheduler says the job was cancelled (scancel on the machine):
      // a user's cancel, made outside ECCE (#636).
      gUnsuccessfulStatus = 0;
      recordStatusReason("cancelled on " + cpServerName +
                         " (the queue system reports it cancelled)");
      calcUpdateState(ResourceDescriptor::STATE_KILLED);
    } else {
      gUnsuccessfulStatus = status;
      calcUpdateState(ResourceDescriptor::STATE_UNSUCCESSFUL);

      // Say why, in the calc's run log (already viewable from Organizer
      // via "View Run Log"/CalcMgr::viewRunLog) -- otherwise the only
      // trace of the reason is gensub's own log text buried inside the
      // output file's "-----ECCE Log Information-----" block, which
      // nothing else reads. This is only the coarse, code-decoded reason;
      // cleanup() below refines it once the output file itself is back,
      // and that's also what ends up in the calc's runStatusReason
      // metadata / JMS notification that Organizer and Launcher read.
      logMessage("Calculation Incomplete", unsuccessfulReason(status));
    }
  }

}

// ------------------------------------------------------------------------- //
// Process an error message by echoing it to the log file,
// and terminating if dieViaProgram is true or the message is fatal.
// ------------------------------------------------------------------------- //
void interactError(char* errorData)
{
  bool dieViaMsg = false;
  string message;

  // decode severity of error
  string severity = firstToken(errorData);

  if (severity == MSG_TYPE_E_FATAL) {
    message = "ECCE JOB MONITOR ERROR: ";
    dieViaMsg = true;
  }
  else if (severity == MSG_TYPE_E_WARN)
    message = "ECCE JOB MONITOR WARNING: ";
  else if (severity == MSG_TYPE_E_INFO)
    message = "ECCE JOB MONITOR INFO: ";
  else
    message = "ECCE JOB MONITOR MESSAGE: ";

  message += nextToken();
  logMessage("eccejobmonitor", message);

  // Before any job state the monitor has not got as far as looking at the
  // job (a missing or half-copied script or configuration): park, never
  // fail the job.
  if (dieViaMsg && !gStateReported)
    restartSystem("eccejobmonitor", "FATAL error message from eccejobmonitor "
                  "before the job was examined");
  if (dieViaMsg)
    restart("eccejobmonitor", "FATAL error message from eccejobmonitor");
}


// ------------------------------------------------------------------------- //
// Process a file message by echoing it to the log file, adding the file to
// the list of those to be copied, and storing the data in the database.
// ------------------------------------------------------------------------- //
// ------------------------------------------------------------------------- //
// The GROMACS files Launch asks the monitor to send back (filesToTransfer),
// or the trajectory a code names in its <code>.mdsystem.
// ------------------------------------------------------------------------- //
static bool isMdResult(const string& name)
{
  if (isWindowResult(name)) return true;

  MdAnalysisRun::Offer offer;
  return name == "traj.xtc" || name == "traj.trr" || name == "ener.edr" ||
         name == "topol.tpr" || name == "ecce_pp.top" ||
         name == "pullx.xvg" || name == "pullf.xvg" ||
         (MdAnalysisRun::offer(cpCodeName, offer) && name == offer.trajectory);
}

// ------------------------------------------------------------------------- //
// An MD run whose host has no ECCE mdanalysis sends no ecce-parse-md.txt;
// with the trajectory and (GROMACS) resolved topology here, it is made on
// this side as an import does, so Speed Distribution and Displacement still appear.
// ------------------------------------------------------------------------- //
static void mdAnalysisFallback(bool parsedMd)
{
  string code = cpCodeName;
  for (char& c : code) c = toupper(c);
  MdAnalysisRun::Offer offer;
  const bool offered = MdAnalysisRun::offer(code, offer);
  if (parsedMd || !(offered || code == "GROMACS") || !calculation) return;
  const string xtc = tmpStorage + "/" + (offered ? offer.trajectory : string("traj.xtc"));
  const string top = tmpStorage + "/ecce_pp.top";
  if (!localconn->exists(xtc) || (!offered && !localconn->exists(top))) return;
  const string mda = MdAnalysisRun::program();
  if (access(mda.c_str(), X_OK) != 0) return;
  istream *is = calculation->getDataFile(JCode::PRIMARY_INPUT);
  if (!is) return;
  const string mdp = tmpStorage + "/ecce_md_input.mdp";
  {
    ofstream out(mdp.c_str());
    out << is->rdbuf();
  }
  delete is;
  //  The job script skips minimisations, which have no dynamics to analyse;
  //  for the other codes mdanalysis or the describing script refuses them.
  if (!offered) {
    std::ifstream in(mdp.c_str());
    string line, integrator;
    while (std::getline(in, line)) {
      line = line.substr(0, line.find(';'));
      const size_t eq = line.find('=');
      if (eq == string::npos) continue;
      std::istringstream k(line.substr(0, eq)), v(line.substr(eq + 1));
      string key;
      k >> key;
      if (key == "integrator") v >> integrator;
    }
    for (char& c : integrator) c = tolower(c);
    for (const char* m : {"steep", "cg", "l-bfgs", "nm", "tpi", "tpic"})
      if (integrator == m) { unlink(mdp.c_str()); return; }
  }
  const string trr = localconn->exists(tmpStorage + "/traj.trr")
                     ? tmpStorage + "/traj.trr" : string();
  const string md = offered ? MdAnalysisRun::run(mda, offer, mdp, xtc, tmpStorage)
                            : MdAnalysisRun::run(mda, top, mdp, xtc, trr, tmpStorage);
  unlink(mdp.c_str());
  if (md.empty()) {
    logMessage("MD analysis", "mdanalysis on the client gave no data");
    return;
  }
  const string file = "ecce-parse-md.txt";
  ofstream(tmpStorage + "/" + file) << md;
  logMessage("MD analysis", "ecce-parse-md.txt made on the client: the compute "
             "host did not run mdanalysis");
  calcStoreData("MDSPEED", 1, file.c_str(), true);
}

// An import copies from its staging directory, which holds links to the
// parse file and its companion only; the monitor found this file in the
// import folder, so it is linked in beside them.  A sibling the monitor took
// for the kept file (NWChem's methane.movecs for nwchem.movecs) gets the
// kept name, the one the results read.
static string importLink(const string& fileName)
{
  string name = fileName;
  string keep;
  const JCode* jc = calculation ? calculation->application() : 0;
  string::size_type a = fileName.rfind('.');
  if (jc != 0 && jc->get_string("RetainOutputFile", keep) && !keep.empty() &&
      a != string::npos) {
    std::istringstream names(keep);
    while (names >> keep) {
      string::size_type b = keep.rfind('.');
      if (b != string::npos && keep.substr(b) == fileName.substr(a))
        name = keep;
    }
  }
  const string to = RCommand::quotePath(cpRemoteDir + "/" + name);
  (void)localconn->exec("test -e " + to + " || ln -s " +
                        RCommand::quotePath(cpImportDir + fileName) + " " + to);
  return name;
}

void interactFile(char* fileData)
{
  filesFlag = false;

  string fileType = firstToken(fileData);

  string parseType = nextToken();

  // get call count
  char* countStr = nextToken();
  if (countStr==NULL || *countStr=='\0')
    restart("eccejobmonitor", "Unexpected end of message (wanted count)");

  long long hostSize;
  int callCount = OutputCopyCheck::parseCountToken(countStr, hostSize);

  // get file name
  string fileName = nextToken();
  if (fileName == "")
    restart("eccejobmonitor", "Unexpected end of message (wanted file name)");
  if (hostSize >= 0)
    gHostSize[fileName] = hostSize;

  bool dbStoreContents;
  bool dbStoreName;

  // decode type of message
  if (fileType == MSG_TYPE_F_PROP) {
    dbStoreContents = true;
    //  "ecce-parse-*" files exist only to be parsed (a GROMACS trajectory
    //  becomes GEOMTRACE); keeping them as outputs would store the data twice.
    dbStoreName = fileName.compare(0, 11, "ecce-parse-") != 0;

    // for imports, create a symbolic link immediately to the specified file
    if (cpImportDir != "") {
      // if the operation fails (file doesn't exist) just ignore
      string cmd = "ln -s " + RCommand::quotePath(cpImportDir + fileName) + " " + RCommand::quotePath(fileName);
      (void)localconn->exec(cmd);
    }
  }
  else if (fileType == MSG_TYPE_F_JOF || fileType == MSG_TYPE_F_SCHED) {
    dbStoreContents = false;
    dbStoreName = true;
    if (fileType == MSG_TYPE_F_SCHED)
      gSchedulerErrFile = fileName;
  }
  else {
    dbStoreContents = false;
    //  GROMACS's binary results and the trajectories of other codes stay
    //  with the calculation, for the MD Analysis panel and ecce-gmxanalysis.
    dbStoreName = isMdResult(fileName);
    if (cpImportDir != "") {
      string name = importLink(fileName);
      if (name != fileName && hostSize >= 0) gHostSize[name] = hostSize;
      fileName = name;
    }
  }
  string message = "File marked to copy from compute host: " + fileName;
  logMessage("eccejobmonitor", message); 

  // store info for later retrieval
  fileAdd(callCount, dbStoreContents, dbStoreName, fileName, parseType);
}

void interactNode(char* nodeData)
{
  string node = firstToken(nodeData);
  if (node == "")
    restart("eccejobmonitor", "Unexpected end of message (wanted node)");
  else
    nodeForRestart = node;
}


// ------------------------------------------------------------------------- //
// Tokenizing methods.  Tokens are delimited by NULL characters.
// ------------------------------------------------------------------------- //
static char* tokenStr = NULL;

char* firstToken(char* data)
{
  tokenStr = data;

  return tokenStr;
}

char* nextToken(void)
{
  tokenStr += strlen(tokenStr) + 1;

  return tokenStr;
}


// ------------------------------------------------------------------------- //
// ------------------------------------------------------------------------- //
void sendNotify(const char* topic, const string& key1, const string& name, 
                const string& key2, const string& value)
{
  string message;
  JMSPublisher pub("eccejobstore");
  JMSMessage* msg = pub.newMessage();

  // add message contents as properties:
  msg->addProperty("url", calculation->getURL().toString());
  if (!key1.empty())
    msg->addProperty(key1, name);
  if (!key2.empty())
    msg->addProperty(key2, value);

  if (!pub.publish(topic, *msg)) {
    message = "Publish failed.";
    logMessage("Messaging",  message);
  }
  delete msg;

  if (ecceJobLogAll) {
    message = "Sent ";
    message += topic;
    message += " message for ";
    message += name;
    if (!value.empty()) {
      message += ", value ";
      message += value;
    }
    logInfo("Messaging",  message);
  }
}


// ------------------------------------------------------------------------- //
// A progress snapshot from eccejobmonitor (#284): relay it on the broker
// as ecce_url_progress (the owner's own topic, FILTER BY: NONE) and keep
// it for storing.  Not a property: nothing of it goes to Props/.
// ------------------------------------------------------------------------- //
void interactProgress(char* text)
{
  convertToNewlines(text);
  string snap = text;
  stallLimits();
  const string key = StalledRule::stepKey(snap);
  if (!key.empty() && key != gStepKey) {
    gStepKey = key;
    gStallRule.step((double)time(0));
  }
  const double idle = StalledRule::idleOf(snap);
  const bool stalledNow = gStallRule.stalled(idle, gContactLost);
  if (stalledNow != gStalled) {
    gStalled = stalledNow;
    if (stalledNow)
      logPrint(ActivityLog::WARNING, "eccejobmonitor",
               "Stalled: " + StalledRule::text(idle) +
               "; the job is still running");
    else
      logMessage("eccejobmonitor", "Output resumed");
  }
  // When this job store relayed it, for "updated n s ago" after a restart
  // of the Organizer (the monitor's own clock may be another machine's).
  const string::size_type eol = snap.find('\n');
  if (snap.compare(0, 2, "# ") == 0 && eol != string::npos) {
    char at[32];
    if (gStalled)
      snprintf(at, sizeof at, " at=%ld stall=%ld", (long)time(0), (long)idle);
    else
      snprintf(at, sizeof at, " at=%ld", (long)time(0));
    snap.insert(eol, at);
  }
  gProgress = snap;
  if (calculation)
    sendNotify("ecce_url_progress", "progress", gProgress);
  progressStore(false);
}


// ECCE_JOB_STALL_SECONDS (floor, default 1800) and
// ECCE_JOB_STALL_FEWSTEPS_SECONDS (fewer than 3 steps seen, default 7200).
static void stallLimits(void)
{
  static bool done = false;
  if (done) return;
  done = true;
  double floor = 1800, few = 7200;
  const char* env = getenv("ECCE_JOB_STALL_SECONDS");
  if (env && atof(env) > 0) floor = atof(env);
  env = getenv("ECCE_JOB_STALL_FEWSTEPS_SECONDS");
  if (env && atof(env) > 0) few = atof(env);
  gStallRule.setLimits(floor, few);
}


// The note leaves the snapshot when contact is lost: silence is then the
// monitor's, not the job's.
static void stallStrip(string& snapshot)
{
  const string::size_type eol = snapshot.find('\n');
  const string::size_type at = snapshot.find(" stall=");
  if (at == string::npos || at > eol) return;
  string::size_type end = at + 1;
  while (end < snapshot.size() && snapshot[end] != ' ' && snapshot[end] != '\n')
    end++;
  snapshot.erase(at, end - at);
}


void progressStore(bool force)
{
  if (!calculation || gProgress.empty() || gProgress == gProgressStored)
    return;
  const time_t now = time(0);
  if (!force && now - gProgressStoredAt < PROGRESS_STORE_SECONDS)
    return;
  vector<MetaDataResult> results(1);
  results[0].name = VDoc::getEcceNamespace() + ":progress";
  results[0].value = gProgress;
  try {
    calculation->addProps(results);
    gProgressStored = gProgress;
    gProgressStoredAt = now;
  } catch (DavException& ex) {
    logErr("DAV Server", string("storing the progress snapshot: ") +
           ex.what());
  }
}


void progressClear(void)
{
  gStalled = false;
  gStallRule.reset();
  gStepKey.clear();
  if (!calculation)
    return;
  // A new run is in contact until its own monitor falls silent.
  if (!calculation->getProp(VDoc::getEcceNamespace() + ":contact").empty()) {
    contactStore("");
    sendNotify("ecce_url_progress", "contact", "ok");
  }
  const string key = VDoc::getEcceNamespace() + ":progress";
  if (calculation->getProp(key).empty())
    return;
  vector<MetaDataResult> results(1);
  results[0].name = key;
  results[0].value = "";
  try {
    calculation->addProps(results);
  } catch (DavException& ex) {
    logErr("DAV Server", string("clearing the progress snapshot: ") +
           ex.what());
  }
  sendNotify("ecce_url_progress", "progress", "");
}


// ------------------------------------------------------------------------- //
// Out of contact (#284).  The monitor sends a heartbeat (jmUP) every sixth
// job check, one check per timePauseReadLine (10 s, 2 s for a local job),
// besides its output.  Three heartbeats missed (at least a minute, for
// slow property scripts) and the Organizer shows the job "running?"; the
// run state itself is not touched.  ECCE_JOB_CONTACT_SECONDS and
// ECCE_JOB_RECONNECT_SECONDS override both times (tests, slow schedulers).
// ------------------------------------------------------------------------- //
void contactInit(void)
{
  if (gLastHeard != 0)
    return;
  int pause = 10;
  ifstream conf((localDirectory() + "/eccejobmonitor.conf").c_str());
  string key;
  while (conf >> key) {
    string value;
    getline(conf, value);
    if (key == "timePauseReadLine" && atoi(value.c_str()) > 0)
      pause = atoi(value.c_str());
  }
  gContactSeconds = std::max(60, 3 * 6 * pause);
  int reconnect = std::max(180, gContactSeconds + 120);
  const char* env = getenv("ECCE_JOB_CONTACT_SECONDS");
  if (env && atoi(env) > 0)
    gContactSeconds = atoi(env);
  env = getenv("ECCE_JOB_RECONNECT_SECONDS");
  if (env && atoi(env) > 0)
    reconnect = atoi(env);
  readTimeoutMilliseconds = (unsigned long)reconnect * 1000UL;

  gLastHeard = time(0);
  clock_gettime(CLOCK_MONOTONIC, &gLastHeardMono);
  // A store restarted after silence carries on from the last one: the
  // Organizer already shows the job out of contact since then.
  if (restartFlag && calculation) {
    const string stored =
        calculation->getProp(VDoc::getEcceNamespace() + ":contact");
    if (stored.compare(0, 5, "lost ") == 0) {
      gContactLost = true;
      gLastHeard = (time_t)atol(stored.c_str() + 5);
    }
    if (gProgress.empty()) {
      gProgress = calculation->getProp(VDoc::getEcceNamespace() +
                                       ":progress");
      gProgressStored = gProgress;
    }
  }
  char buf[128];
  snprintf(buf, sizeof buf, "out of contact after %d s of silence, "
           "reconnect after %d s", gContactSeconds, reconnect);
  logMessage("eccejobstore", buf);
}


// The monitor's state as the Organizer sees it: "lost <epoch last heard>"
// or "" (in contact).  Stored so that a restarted Organizer shows it too.
void contactStore(const string& value)
{
  if (!calculation)
    return;
  const string key = VDoc::getEcceNamespace() + ":contact";
  if (value.empty() && calculation->getProp(key).empty())
    return;
  vector<MetaDataResult> results(1);
  results[0].name = key;
  results[0].value = value;
  try {
    calculation->addProps(results);
  } catch (DavException& ex) {
    logErr("DAV Server", string("storing the contact state: ") + ex.what());
  }
}


void contactLost(void)
{
  gContactLost = true;
  if (gStalled) {
    gStalled = false;
    stallStrip(gProgress);
  }
  char lost[64];
  snprintf(lost, sizeof lost, "lost %ld", (long)gLastHeard);
  char msg[160];
  snprintf(msg, sizeof msg, "No message from the job monitor for %ld s; "
           "the job may still be running", (long)(time(0) - gLastHeard));
  logPrint(ActivityLog::WARNING, "eccejobmonitor", msg);
  if (calculation)
    sendNotify("ecce_url_progress", "contact", lost, "progress", gProgress);
  contactStore(lost);
}


void contactHeard(void)
{
  if (gLastHeard == 0)
    return;
  gLastHeard = time(0);
  clock_gettime(CLOCK_MONOTONIC, &gLastHeardMono);
  if (!gContactLost)
    return;
  gContactLost = false;
  logMessage("eccejobmonitor", "Job monitor in contact again");
  if (calculation)
    sendNotify("ecce_url_progress", "contact", "ok", "progress", gProgress);
  contactStore("");
}


// ------------------------------------------------------------------------- //
// Return a string describing the current errno.
// The returned value points to a static buffer that is overwritten
// by each call to this function.
// ------------------------------------------------------------------------- //
const char* strErrno(void)
{
  static char buf[256];
  (void)sprintf(buf, "errno=%d (%s)", errno, strerror(errno));
  return buf;
}


string localDirectory(void)
{
  string ret = cpConfigFileName;

  string::size_type slash = ret.rfind('/');
  if (slash != string::npos)
    ret.resize(slash); 

  return ret; 
}

