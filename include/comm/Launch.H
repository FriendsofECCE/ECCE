///////////////////////////////////////////////////////////////////////////////
// HEADER FILENAME: Launch.H
//
//
// CLASS SYNOPSIS:
//   Interface to iteratively perform operations associated with
//   launching a job.
//
// EXPORTED TYPES:
//    Class Launch
//
// LOCAL TYPES:
//
// DESCRIPTION:
//   The Lauch interface allows the client program to instance
//   a Launch and then sequentially perform all the steps necessary
//   to complete the launch.  The iterative approach allows the
//   caller to get status messages after each operation.
//
//   After any step fails, no subsequent operations can be performed.
//
// EXAMPLES:
///////////////////////////////////////////////////////////////////////////////
#ifndef LAUNCH_HH
#define LAUNCH_HH

#include <functional>
#include <map>
#include <string>
  using std::string;
#include <vector>
  using std::vector;

#include "util/EcceURL.H"

class Launch;
class RCommand;
class CalcInfo;
class TaskJob;
class EcceMap;


typedef bool (Launch::*launchOperation)(void);

typedef struct _LaunchData {
  const char *description;
  launchOperation operation;
} LaunchData;


class Launch
{

public:

  // Constructors
        Launch(TaskJob * taskjob,
               EcceMap& kvargs,
               const bool& fullLaunchFlag=true,
               const string& importDir="", const string& importName="",
               bool reparse=false);

  // Virtual Destructor
        virtual ~Launch(void);

  // Modifiers
        bool nextOperation(void);

        // The AuthCache contents handed to eccejobmaster.  AuthCache belongs
        // to one thread; an app that runs steps on another sets this to read
        // it there.  Empty: read it on the calling thread.
        static std::function<string()> authPipeData;
        static std::function<string(const string&)> authDataForUrl;
        // Headless server-side launches route interactive submit questions
        // (for example a site that requires a manually entered scheduler ID)
        // over the attached client control session. The callback must not
        // retain answers after returning.
        static std::function<bool(const string&, bool, string&)> inputPrompt;
        // The remote control process keeps the compute SSH session on the
        // data-server host and forks the monitor there before it replies.
        static bool serverOwnedMonitoring;
        // Persistent per-request directory for configs and monitor bookmark
        // when serverOwnedMonitoring is active; empty uses normal temp space.
        static string serverWorkerDirectory;
        // PID of the detached server-side monitor supervisor (zero if none).
        static long serverWorkerPid;
        // Resume a dead server-owned monitor without submitting again.
        // handled=false means no remote request record exists and the caller
        // may use the established client-side reconnect path.
        static bool resumeRemote(TaskJob* task, string& message,
            const std::function<string(const string&)>& authData,
            bool& handled);

  // Accessors
        string description(void) const;
        string message(void) const;
        string info(void) const;
        // A problem the launch check found that the user decides about
        // (the Launcher asks); "" when there is none.
        string launchWarning(void) const;
        // Name of the input provider an MD study task takes its starting
        // structure from while that provider is not Complete; "" otherwise.
        static string waitsFor(TaskJob *task);
        static bool crestFromOptimisation(TaskJob *task);
        // An xTB Geometry/GeoVib step (what CREST should start from); by
        // default only a completed one.
        static bool isXtbOptimisation(TaskJob *task,
                                      bool mustBeCompleted = true);
        // The extra copy-back wildcard a CP2K deck asks for: *.pdos when it
        // has a &PDOS section (case-insensitive), else "" (#720).
        static string cp2kCopyBackPatterns(const string& deck);
        // What starts eccejobmaster, as a list of words: nohup, the program,
        // then its options.  Each path gets what the local sh used to do to it
        // (RCommand::localTilde); the job id is passed as it is.
        static vector<string> jobMasterWords(const string& pipe, bool import,
                                             const string& dir,
                                             const string& calcURL,
                                             const string& tries,
                                             const string& jobId,
                                             const string& configFile);
        void clearLaunchWarning(void);
        // Answers about the machine that the launches of one batch share;
        // the caller owns them. None: every launch asks for itself.
        void shareHostChecks(std::map<string,string> *checks)
        { p_hostChecks = checks; }
        /** Settings this launch took over from the topology; "" for none. */
        string settingsNote(void) const;

        // Where the generated input deck and submit script were written.
        // Meaningful for a noRemoteAccess launch (issue #94), where that
        // directory is the deliverable: the user takes it from there.
        string stagingDirectory(void) const;
        void removeStaging(void);
        // True when this launch only prepared files locally.
        bool   isLocalOnly(void) const;
        bool done(void) const;
        int       percentDone(void) const;

  // Public Operations (not called by nextOperation but directly)
        bool validateLocalDir(void);
        bool validateRemoteLogin(void);
  // A login opened elsewhere (off the GUI thread) that validateRemoteLogin
  // uses instead of opening its own; Launch owns it from here.
        void adoptConnection(RCommand* connection) { p_connection = connection; }
        bool generateJobMonitoringFiles(void);
        bool moveJobMonitoringFiles(void);
  // Whether the run folder is there and still has one of these files, with
  // data in it (no name asked for: any folder will do); the message says what is
  // gone.  none: it has none of them, which is no fault while the job is active.
        bool runFolderHolds(const std::vector<std::string>& names, bool active,
                            bool& none);
        void writeRunFolderCopy(void);
        bool startJobStore(const string& importDir);
  // startJobStore's remote part, for a caller that runs it off the GUI
  // thread first; startJobStore then does not repeat it.
        void prepareJobStore(void);
        bool doLaunch(void);

private:
  // State
        // The full pipeline: remote login, local preparation, remote
        // checks, transfer, submit.
        static const LaunchData p_opData[];
        // Local preparation only, for machines flagged noRemoteAccess
        // (issue #94). Same operations, in the same order, minus every
        // step that needs to reach the machine.
        static const LaunchData p_opDataLocal[];
        // Client-side delegation to eccejobcontrol on an opted-in data server.
        static const LaunchData p_opDataRemoteSubmit[];
        // Whichever of the two this launch is using.
        const LaunchData       *p_ops;
        TaskJob                *p_taskjob;
        TaskJob                *p_restartProvider;
        TaskJob                *p_topologyProvider;
        // The one stored file a GROMACS task starts from (empty: use the
        // provider's own pick, as the other MD codes do).
        vector<EcceURL>         p_restartFile;
        vector<EcceURL>         p_topologyFile;
        TaskJob                *p_fragmentProvider;
        bool                    p_isPrepareTask;
        bool                    p_isMetadynamicsTask;
        EcceMap                *p_options;
        unsigned long           p_numOps;
        // True when this launch only prepares files locally (issue #94).
        bool                    p_localOnly;
        bool                    p_remoteSubmit;
        unsigned long           p_curOp;
        RCommand               *p_connection;
        RCommand               *p_controlConnection;
        RCommand               *p_localconn;
        bool                    p_valid;
        bool                    p_storeStarted;
        bool                    p_storePrepared = false;
        std::map<string,string> *p_hostChecks = 0;
        bool                    p_inRunDir = false;
        string                  p_lastMessage;
        string                  p_infoMessage;
        string                  p_launchWarning;
        string                  p_settingsNote;
        // The launch script asked for the code's check on the compute machine.
        bool                    p_remoteCheck = false;
        CalcInfo               *p_cache;
        string                  p_inputFile;

  // Encapsulated Behavior
        void cacheCalcInfo(const string& importDir, const string& importName,
                           bool reparse);
        bool postProcessInput(void);
        void adoptMadeStructure(const string& path);
        string machinePseudoDir(void) const;
        void checkPseudoFiles(const string& dir);
        bool instanceScript(EcceMap& kv);
        void instanceCommand(string& command,
                             EcceMap& kv);
        void substituteRealFileName(string& fileName);
        vector<EcceURL> auxInputUrls() const;
        bool hasGromacsSourcePdb() const;

  // The Operations
        bool validateCalculation(void);
        bool validateRemoteInterpreter(void);
        bool checkInputRemotely(void);
        // Warns (never blocks) when the code's registered program is not
        // there on the machine, or none is registered at all (#1422).
        bool validateCodeProgram(void);
        bool generateJobSubmissionFile(void);
        void recordSubmitAccount(void);
        bool validateRemoteDir(void);
        bool validateScratchDir(void);
        bool moveFiles(void);
        bool launchNormal(void);
        struct QueueLook {
          bool complete = false;   // the queue was asked, and answered to the end
          vector<string> ids;      // jobs of that name in the run directory
          string unread;           // a line that is no job, or has no directory
          string elsewhere;        // a job of that name with another directory
          string older;            // a job there from before the submit
          bool askedBefore = false;  // the submit's session got to its list of
          bool knowsBefore = false;  // earlier jobs, and that list is complete
          string otherName;        // the script's line that names the job otherwise
          string ran;              // a file only a job that started leaves
        };
        string queueByNameCommand(void) const;
        QueueLook lookForJob(const string& command, const string& word = "");
        bool findQueuedJob(const string& word);
        void markUncertain(const string& where);
        bool remoteSubmit(void);

        ///////////
        // Operations helper functions
        ///////////
        void changeWD(const string& dir);
        bool checkLocalDir(const string& dir);
        bool checkRemoteDir(const string& dir, const bool& rerunCheck);
        bool checkDiskSpace(const string& dir);
        bool hostAnswer(const string& script, const string& keep,
                        string& answer);
        bool keepOldFile(const string& files, const string& file);
        // The connection stays in the run folder for the rest of the launch.
        bool enterRunDir(void);
        void updateState(void);
        bool checkLocalCmd(const string& command,const string& msg);
        bool checkRemoteCmd(const string& command,const string& msg);
        bool generateDescriptorFile(const string& source, const string& target);

}; // Launch

#endif /* LAUNCH_HH */
