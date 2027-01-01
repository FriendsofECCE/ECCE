//#define DEBUG
///////////////////////////////////////////////////////////////////////////////
// SOURCE FILENAME: Launch.C
//
//
// DESIGN:
//   This class has an "iterator" style interface for stepping through
//   the validation, setup, and execution commands of the launch process.
//
///////////////////////////////////////////////////////////////////////////////

#include <chrono>
#include <thread>
#include <cctype>
#include <cstring>
#include <set>
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <random>
#include <string>
  using std::string;

#include <iomanip>
  using std::ios;
#include <fstream>
#include <memory>
#include <sstream>
#include <iterator>
#ifdef _WIN32
#include "util/Filesystem.H"
#endif
  using std::ofstream;

#include <iostream>
  using std::cout;
  using std::endl;

#include <stdlib.h>    // getenv
#include <sys/types.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <strings.h>   // strcasecmp

#include "comm/AllocationQuery.H"
#include "comm/DeckCopy.H"
#include "util/ErrMsg.H"
#include "util/Ecce.H"
#include "util/Spawn.H"
#include "util/SFile.H"
#include "util/SDirectory.H"
#include "util/TempStorage.H"
#include "util/EcceRegexp.H"
#include "util/EcceMap.H"
#include "util/TDateTime.H"
#include "util/STLUtil.H"
#include "util/StringConverter.H"
#include "util/ETimer.H"
#include "util/ResourceUtils.H"


#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"
#include "tdat/GUIValues.H"
#include "tdat/RefMachine.H"
#include "tdat/SubmitHeaderCheck.H"
#include "tdat/ExcludeNodes.H"
#include "tdat/GpuLaunchCheck.H"
#include "tdat/RefQueueMgr.H"
#include "tdat/AuthCache.H"
#include "tdat/MachineProfile.H"

#include "dsm/DavCalculation.H"
#include "dsm/VDoc.H"
#include "dsm/MachineConfig.H"
#include "dsm/NWChemMDModel.H"
#include "dsm/ChemistryTask.H"
#include "dsm/TaskJob.H"
#include "dsm/UmbrellaWindows.H"
#include "util/TypedFile.H"
#include "dsm/OrbitalGuess.H"
#include "dsm/GromacsCalc.H"
#include "dsm/GromacsRunSettings.H"
#include "dsm/ICalculation.H"
#include "dsm/InputMark.H"
#include "dsm/Session.H"
#include "dsm/JCode.H"
#include "dsm/CodeFactory.H"
#include "dsm/MdTask.H"
#include "dsm/EDSIFactory.H"
#include "util/ServerList.H"
#include "dsm/ResourceType.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/RunFolderCopy.H"
#include "util/Filesystem.H"


#include "comm/RCommand.H"
#include "comm/Launch.H"
#include "comm/OutputCopyCheck.H"
#include "comm/RemoteSteps.H"
#include "comm/LaunchBatch.H"
#include "util/MiniJson.H"
#include "util/MdAnalysisRun.H"

#define MAXLINE 256

// When instanced, submit scripts get renamed to submitPrefix
// + calcname.  If you change this, also change eccejobstore.C
// cleanup code.
static const string submitPrefix = "submit__";

// Over the login Launch already made: a new one would ask a two-factor site
// for another code.  False means the caller logs in again to copy.
static bool putOnLogin(RCommand* conn, const vector<string>& files,
                       const string& toFile)
{
  if (!conn || !conn->isOpen() || conn->sshBackend() == "") return false;
  string err;
  if (conn->copyOnLogin(true, files, toFile, err)) return true;
  if (getenv("ECCE_RCOM_LOGMODE"))
    cout << "copy over the existing login failed (" << err << ")" << endl;
  return false;
}

static const uint32_t REMOTE_JOB_FRAME_MAX = 2 * 1024 * 1024;

static string jsonQuote(const string& value)
{
  string out = "\"";
  for (size_t i = 0; i < value.size(); ++i) {
    const unsigned char c = (unsigned char)value[i];
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char hex[7];
          snprintf(hex, sizeof hex, "\\u%04x", c);
          out += hex;
        } else out += (char)c;
    }
  }
  out += '"';
  return out;
}

static bool sendRemoteFrame(RCommand* connection, const string& frame)
{
  if (!connection || frame.size() > REMOTE_JOB_FRAME_MAX) return false;
  const uint32_t n = (uint32_t)frame.size();
  string wire(4, '\0');
  wire[0] = (char)(n >> 24);
  wire[1] = (char)(n >> 16);
  wire[2] = (char)(n >> 8);
  wire[3] = (char)n;
  wire += frame;
  const bool sent = connection->streamWriteRaw(wire);
  std::fill(wire.begin(), wire.end(), '\0');
  return sent;
}

static bool readRemoteExact(int fd, char *out, size_t size)
{
  size_t done = 0;
  while (done < size) {
    ssize_t n = read(fd, out + done, size - done);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    done += (size_t)n;
  }
  return true;
}

static bool readRemoteFrame(int fd, string& frame)
{
  unsigned char h[4];
  if (fd < 0 || !readRemoteExact(fd, (char*)h, sizeof h)) return false;
  const uint32_t n = ((uint32_t)h[0] << 24) | ((uint32_t)h[1] << 16) |
                     ((uint32_t)h[2] << 8) | (uint32_t)h[3];
  if (n > REMOTE_JOB_FRAME_MAX) return false;
  frame.resize(n);
  return n == 0 || readRemoteExact(fd, &frame[0], n);
}

static string remoteRequestId()
{
  unsigned char b[16];
  std::random_device random;
  for (size_t i = 0; i < sizeof b; ++i) b[i] = (unsigned char)random();
  b[6] = (b[6] & 0x0f) | 0x40;
  b[8] = (b[8] & 0x3f) | 0x80;
  char id[37];
  snprintf(id, sizeof id,
    "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
    b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7],
    b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
  return id;
}

static bool runRemotePromptDialog(const string& kind, const string& prompt,
                                  bool echo, string& answer)
{
  const string mode = kind == "confirm" ? "confirm" :
                      echo ? "prompt" : "pass";
  const string caption = kind == "authentication" ?
    "Remote SSH authentication" : "Remote job submission";
  // The prompt is the server's text: a list of words, never a command line.
  const int status = RCommand::runDialog("msgdialog", {mode, caption, prompt},
                                         answer);
  if (status < 0) return false;
  const string::size_type eol = answer.find_first_of("\r\n");
  if (eol != string::npos) answer.resize(eol);
  return !answer.empty();
}

static bool answerRemotePrompt(RCommand* connection, const MiniJson& request)
{
  const string kind = request.get("kind").str();
  const string prompt = request.get("prompt").str();
  const bool echo = request.get("echo").type() == MiniJson::Bool &&
                    request.get("echo").boolean();
  const string sequence = request.get("sequence").str();
  if (kind.empty() || sequence.empty()) return false;
  string answer;
  const bool accepted = runRemotePromptDialog(kind, prompt, echo, answer);
  const string frame = "{\"type\":\"answer\",\"sequence\":" + sequence +
    ",\"accepted\":" + string(accepted ? "true" : "false") +
    ",\"answer\":" + jsonQuote(answer) + "}";
  std::fill(answer.begin(), answer.end(), '\0');
  return sendRemoteFrame(connection, frame) && accepted;
}

// eccejobmonitor's polling pause, in seconds, for a job on this computer
// with no queue manager (its default is 10).
static const int LOCAL_MONITOR_PAUSE = 2;

///////////////////////////////////////////////////////////////////////////////
// Class Statics
///////////////////////////////////////////////////////////////////////////////
const LaunchData Launch::p_opData[] = {
  // Remote login first to catch problems there right away
  {  "Verifying remote login...",
     (launchOperation)&Launch::validateRemoteLogin},

  // Before the deck is made: a missing program is then said plainly, ahead of
  // whatever gensub reports about it (#1422).
  {  "Looking for the program on the machine...",
     (launchOperation)&Launch::validateCodeProgram},

  // Local operations
  {  "Validating local directory...",
     (launchOperation)&Launch::validateLocalDir},
  {  "Validating job...",
     (launchOperation)&Launch::validateCalculation},
  {  "Generating job submission script...",
     (launchOperation)&Launch::generateJobSubmissionFile},
  {  "Generating job monitoring configuration files...",
     (launchOperation)&Launch::generateJobMonitoringFiles},

  // Remote operations
  {  "Verifying remote directory...",
     (launchOperation)&Launch::validateRemoteDir},
  {  "Verifying scratch directory...",
     (launchOperation)&Launch::validateScratchDir},
  {  "Verifying remote python or perl...",
     (launchOperation)&Launch::validateRemoteInterpreter},

  // Local=>Remote copy before submit
  {  "Transferring files...",
     (launchOperation)&Launch::moveFiles},
  // Left out by nextOperation() unless the launch script asked for it.
  {  "Checking the input on the machine...",
     (launchOperation)&Launch::checkInputRemotely},

  // Remote submit
  {  "Running submit script...\nStarting eccejobstore...",
     (launchOperation)&Launch::doLaunch}
};

// Issue #94: machines flagged noRemoteAccess -- typically because they
// require two-factor authentication, which ECCE's automated remote-shell
// layer cannot satisfy. Everything that needs to reach the machine is
// dropped; what remains is exactly the work that never needed it, which is
// also the work users lose entirely today when ssh is not an option.
// The user then moves the generated deck across, submits it, and brings
// the output back for import.
const LaunchData Launch::p_opDataLocal[] = {
  {  "Validating local directory...",
     (launchOperation)&Launch::validateLocalDir},
  {  "Validating job...",
     (launchOperation)&Launch::validateCalculation},
  {  "Generating job submission script...",
     (launchOperation)&Launch::generateJobSubmissionFile},
  {  "Generating job monitoring configuration files...",
     (launchOperation)&Launch::generateJobMonitoringFiles}
};

const LaunchData Launch::p_opDataRemoteSubmit[] = {
  {  "Submitting through the data server...",
     (launchOperation)&Launch::remoteSubmit}
};

class CalcInfo {
public:
  string calcURL;
  string machineName;
  string fullMachineName;
  string scriptName;
  string appName;
  string codeName;
  string directory;
  string userName;
  string remoteShell;
  string remoteDir;
  string scratchDir;
  string jobId;
  string importDir;
  string importName;
  bool fullLaunch = false;   // submits, not only stages
  bool reparse;   // parse the stored outputs again; no login, no state change
  bool   frontendFlag;
  bool   checkScratchFlag;
  bool   isMd;
  bool   isGromacs;
  string mdSystemName;
  string mdCalcName;
  int    mdStoreTrj;
  bool   mdWriteTraj;
  bool   mdLeaveTraj;
  bool   mdPull;
  bool   mdBatchOutput;
  bool   mdPMFOutput;
  const  RefQueueManager* mgr;
};

// A GROMACS run made from a ready .tpr has no structure or topology of its
// own: grompp is skipped, so their absence is not an error.
static bool hasGromacsRunTpr(TaskJob *t)
{
  if (t == 0 || t->getApplicationType() != ResourceDescriptor::AT_GROMACS)
    return false;
  vector<EcceURL> urls = t->getDataFiles(JCode::AUXILIARY_INPUT);
  for (size_t i = 0; i < urls.size(); i++)
    if (urls[i].getFilePathTail() == "run.gmxtpr") return true;
  return false;
}

// Names a task's inputs get in the run directory.  A GROMACS task is given
// fixed names because it is handed its topology and coordinates rather than
// producing them, and grompp is told them by name.
static string stagedRestartName(const CalcInfo *c)
{
  return c->isGromacs ? string("conf.gro")
                      : c->mdSystemName + "_" + c->mdCalcName + ".rst";
}

static string stagedTopologyName(const CalcInfo *c)
{
  return c->isGromacs ? string("topol.top") : c->mdSystemName + ".top";
}

// Copies a stored file to the run directory; false when it is not complete
// (a full disk).  GROMACS files go across whole, since the line copy always
// ends the file with a newline.
static bool copyStoredFile(istream *is, ofstream &ofs, bool whole)
{
  const bool ok = DeckCopy::copy(*is, ofs, whole);
  ofs.close();
  return ok && !ofs.fail();
}

//  Binary inputs of a GROMACS task.  The stream form of a stored file stops
//  at the first NUL byte, so these go straight to a file.
static bool isBinaryInput(const string& name)
{
  const size_t dot = name.rfind('.');
  if (dot == string::npos) return false;
  const string ext = name.substr(dot);
  return ext == ".gmxtgz" || ext == ".gmxtpr";
}

static string incompleteCopy(const string& path)
{
  return "The copy of an input file is not complete (is the disk full?): " +
         path;
}

// -----------------------
// Public Member Functions
// -----------------------

// ---------- Constructors ------------
///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Constructor.  Changes made to the SingleJob after this point will
//    NOT be picked up.
//
//  Implementation
//    The RCommand is instanced only when it is first needed.
//    The SingleJob is cached in a local structure because we wanted to
//    eliminate ALL transactions during the launch process.  Transactions
//    during the validation process are ok.
//
///////////////////////////////////////////////////////////////////////////////
std::function<string()> Launch::authPipeData;
std::function<string(const string&)> Launch::authDataForUrl;
std::function<bool(const string&, bool, string&)> Launch::inputPrompt;
bool Launch::serverOwnedMonitoring = false;
string Launch::serverWorkerDirectory;
long Launch::serverWorkerPid = 0;

Launch::Launch(TaskJob* task,
               EcceMap& kvargs,
               const bool& fullLaunchFlag,
               const string& importDir, const string& importName,
               bool reparse)
{
  p_restartProvider = 0;
  p_topologyProvider = 0;
  p_fragmentProvider = 0;
  p_isPrepareTask = false;
  p_isMetadynamicsTask = false;
  p_taskjob = task;
  Session *session = task->getSession();

  // A GROMACS run made from the user's own files sits in a project, not a
  // study: its start structure and topology are the ones attached to it.
  if (session == 0 &&
      task->getContentType() == ResourceDescriptor::CT_MDRUN) {
    p_restartFile = GromacsCalc::startFile(task, JCode::RESTART_OUTPUT, true, "");
    if (!p_restartFile.empty()) p_restartProvider = task;
    p_topologyFile = GromacsCalc::startFile(task, JCode::TOPOLOGY_OUTPUT, true, "");
    if (!p_topologyFile.empty()) p_topologyProvider = task;
  }

  if (session != 0) {
    // Get restart file - May have to search through several tasks
    p_restartProvider = 0;
    TaskJob *searchTask = dynamic_cast<TaskJob*>(EDSIFactory::getResource(task->getURL()));
    bool finishedSearch = false;

    // A GROMACS study has no Prepare task: the user attaches the starting
    // structure and topology to the task itself or to an earlier one, so
    // the task is searched first.
    const bool gromacs =
      (task->getApplicationType() == ResourceDescriptor::AT_GROMACS);
    // (a GROMACS Prepare builds both, so its own earlier outputs are not
    // its inputs)
    const bool gromacsInputs = gromacs &&
      task->getContentType() != ResourceDescriptor::CT_MDPREPARE;
    // A GROMACS Prepare after other tasks of the study must not get their
    // structure and topology: it pairs them with its own mineral.
    const bool gromacsPrepare = gromacs && !gromacsInputs;
    p_restartFile.clear();
    p_topologyFile.clear();
    if (gromacsInputs &&
        !GromacsCalc::startFile(task, JCode::RESTART_OUTPUT, true, "").empty()) {
      p_restartProvider = task;
      finishedSearch = true;
    }
    if (gromacsPrepare) finishedSearch = true;
    while (!finishedSearch && searchTask != 0) {
      p_restartProvider = dynamic_cast<TaskJob*>(searchTask->getInputProvider(session));
      if (p_restartProvider == 0) {
        finishedSearch = true;
        searchTask = 0;
      }
      else {
        vector<EcceURL> restartFiles = p_restartProvider->getDataFiles(JCode::RESTART_OUTPUT);
        if (restartFiles.size() > 0) {
          finishedSearch = true;
          searchTask = 0;
        }
        else {
          searchTask = p_restartProvider;
          p_restartProvider = 0;
        }
      }
    }

    // Get topology file - May have to search through several tasks
    p_topologyProvider = 0;
    searchTask = dynamic_cast<TaskJob*>(EDSIFactory::getResource(task->getURL()));
    finishedSearch = false;
    if (gromacsInputs &&
        !GromacsCalc::startFile(task, JCode::TOPOLOGY_OUTPUT, true, "").empty()) {
      p_topologyProvider = task;
      finishedSearch = true;
    }
    if (gromacsPrepare) finishedSearch = true;
    while (!finishedSearch && searchTask != 0) {
      p_topologyProvider = dynamic_cast<TaskJob*>(searchTask->getInputProvider(session));
      if (p_topologyProvider == 0) {
        finishedSearch = true;
        searchTask = 0;
      }
      else {
        vector<EcceURL> topologyFiles = p_topologyProvider->getDataFiles(JCode::TOPOLOGY_OUTPUT);
        if (topologyFiles.size() > 0) {
          finishedSearch = true;
          searchTask = 0;
        }
        else {
          searchTask = p_topologyProvider;
          p_topologyProvider = 0;
        }
      }
    }

    // An NWChem MD optimisation stores the restart it was given (.rst) beside
    // the one it wrote (.qrs); the next task must start from the latter.
    if (!gromacs && p_restartProvider != 0) {
      MdTask *md = dynamic_cast<MdTask*>(p_restartProvider);
      if (md == 0)
        md = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_restartProvider->getURL()));
      if (md != 0) {
        const string own = md->getRestartName();
        vector<EcceURL> files = p_restartProvider->getDataFiles(JCode::RESTART_OUTPUT);
        for (size_t i = 0; i < files.size(); i++)
          if (files[i].getFilePathTail() == own) p_restartFile.push_back(files[i]);
      }
    }

    if (gromacs) {
      for (int k = 0; k < 2; k++) {
        TaskJob *prov = k == 0 ? p_restartProvider : p_topologyProvider;
        if (prov == 0) continue;
        const JCode::CodeFileType ft =
          k == 0 ? JCode::RESTART_OUTPUT : JCode::TOPOLOGY_OUTPUT;
        MdTask *md = dynamic_cast<MdTask*>(prov);
        if (md == 0)
          md = dynamic_cast<MdTask*>(EDSIFactory::getResource(prov->getURL()));
        string result;
        if (md != 0) result = k == 0 ? md->getRestartName() : md->getTopologyName();
        (k == 0 ? p_restartFile : p_topologyFile) =
          GromacsCalc::startFile(prov, ft, prov == task, result);
      }
    }

    // Get fragment provider - may have to search through several tasks.
    // If this is the first Prepare task, then there will not be a fragment
    // provider (i.e. the originalsource fragment will be used.
    if (task->getContentType() == ResourceDescriptor::CT_MDPREPARE) {
      p_isPrepareTask = true;
      searchTask = dynamic_cast<TaskJob*>(EDSIFactory::getResource(task->getURL()));
      finishedSearch = false;
      while (!finishedSearch && searchTask != 0) {
        p_fragmentProvider = dynamic_cast<TaskJob*>(searchTask->getInputProvider(session));
        if (p_fragmentProvider == 0) {
          finishedSearch = true;
          searchTask = 0;
        }
        else {
          vector<EcceURL> fragmentFiles = p_fragmentProvider->getDataFiles(JCode::FRAGMENT_OUTPUT);
          if (fragmentFiles.size() > 0) {
            finishedSearch = true;
            searchTask = 0;
          }
          else {
            searchTask = p_fragmentProvider;
            p_fragmentProvider = 0;
          }
        }
      }
    }

    // For condensed phase reaction study metadynamics tasks--used to bring
    // back extra output files in order to allow task chaining
    if (task->getApplicationType() == ResourceDescriptor::AT_METADYNAMICS)
      p_isMetadynamicsTask = true;
  }

  // Warn, never block: the user may know the provider's files are current.
  {
    const string waits = waitsFor(task);
    if (!waits.empty())
      p_launchWarning = "The starting structure comes from " + waits +
        ", which is not complete. This task would start from what that task "
        "was given, not from its result.";
  }

  // CREST fails from an unoptimised structure.  A stored structure carries no
  // mark of where it came from, so only a workflow link from an optimisation
  // counts as proof.
  if (!crestFromOptimisation(task)) {
    const string w = "CREST needs an optimised structure; optimise with xTB "
      "first (New step > xTB, Geometry) or CREST may fail.";
    p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
  }

  // The QCG solvation shell docks with `xtb dock`, which aborts in xtb 6.7.1
  // and older (#758).  ECCE does not record the xTB version at registration
  // and a check at launch would need a remote command, so say so, not guess.
  if (task != 0 && task->application() != 0 &&
      strcasecmp(task->application()->getCodeName().c_str(), "CREST") == 0) {
    ICalculation *qcg = dynamic_cast<ICalculation*>(task);
    if (qcg != 0 && qcg->runtype().name() == "Solvation Shell") {
      const string w = "CREST Solvation Shell needs an xTB newer than 6.7.1; "
        "its docking step aborts in 6.7.1 and older. ECCE could not check "
        "the version of the xTB registered on this machine.";
      p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
    }
  }

  p_valid = true;
  p_storeStarted = false;
  p_connection = (RCommand*)0;
  p_controlConnection = (RCommand*)0;
  p_localconn = (RCommand*)0;
  p_remoteSubmit = false;
  p_curOp = 0;
  //  Before the task is read: a step that was never opened gets the settings
  //  its topology asks for, as its editor would give it.
  if (importDir.empty() && !reparse) {
    const GromacsRunSettings::Taken taken = GromacsRunSettings::atLaunch(task);
    p_settingsNote = taken.said;
    if (!taken.problem.empty())
      p_launchWarning = p_launchWarning.empty() ? taken.problem : p_launchWarning + "\n" + taken.problem;
  }
  cacheCalcInfo(importDir, importName, reparse);
  p_cache->fullLaunch = fullLaunchFlag;

  // Copy the options
  p_options =new EcceMap(kvargs);

  // Pick the pipeline. cacheCalcInfo() above has already resolved the
  // machine name, so the flag can be read here rather than threaded through
  // every caller.
  RefMachine* launchMachine = RefMachine::refLookup(p_cache->machineName);
  p_localOnly = (launchMachine != (RefMachine*)0 &&
                 launchMachine->noRemoteAccess());

  if (!p_localOnly && fullLaunchFlag && !serverOwnedMonitoring) {
    p_remoteSubmit = ServerList::remoteSubmitSelected(p_cache->calcURL);
  }

  if (p_localOnly) {
    p_ops = p_opDataLocal;
    p_numOps = sizeof(p_opDataLocal)/sizeof(LaunchData);
    // fullLaunchFlag is meaningless here: there is no submit step to drop.
  } else if (p_remoteSubmit) {
    p_ops = p_opDataRemoteSubmit;
    p_numOps = sizeof(p_opDataRemoteSubmit)/sizeof(LaunchData);
  } else {
    p_ops = p_opData;
    p_numOps = sizeof(p_opData)/sizeof(LaunchData);
    if (!fullLaunchFlag)
      p_numOps--;
  }

}


// ---------- Virtual Destructor ------------
///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Destructor.
//
//  Implementation
//    Close connection if there is an open one.
//
///////////////////////////////////////////////////////////////////////////////
Launch::~Launch(void)
{
  // A launch, import or catch-up that stopped before the job store took
  // over has no further use for its staging folder (#924).
  removeStaging();

  p_options->clear();
  delete p_options;

  if (!p_cache->frontendFlag && !serverOwnedMonitoring) {
    // deleting the remote connection completely hoses job monitoring when it
    // is done as a child process
    if (p_connection != (RCommand*)0)
      delete p_connection;
  }

  if (p_controlConnection != (RCommand*)0) {
    p_controlConnection->stopStream();
    delete p_controlConnection;
  }

  if (p_localconn != (RCommand*)0)
    delete p_localconn;
}

// ------------ Modifiers ------------
///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Executes the next operation.  If there has already been an
//    error, the next operation will not be executed and this method
//    will return False.  Use message() to retrieve the message
//    for the operation that failed.  Also use description() for a
//    description of what the current operation does.
//
//  Implementation
//
///////////////////////////////////////////////////////////////////////////////
//  nstxout-compressed and nstvout of a GROMACS task's .mdp (0 when absent):
//  whether the run writes traj.xtc, and velocities to traj.trr.
static void mdpOutputSteps(TaskJob *task, int& xtc, int& vel)
{
  xtc = vel = 0;
  istream *is = task ? task->getDataFile(JCode::PRIMARY_INPUT) : 0;
  if (!is) return;
  string line;
  while (std::getline(*is, line)) {
    line = line.substr(0, line.find(';'));
    const size_t eq = line.find('=');
    if (eq == string::npos) continue;
    std::istringstream k(line.substr(0, eq)), v(line.substr(eq + 1));
    string key;
    int n = 0;
    k >> key;
    for (char& c : key) if (c == '_') c = '-';
    if (!(v >> n)) continue;
    if (key == "nstxout-compressed" || key == "nstxtcout") xtc = n;
    else if (key == "nstvout") vel = n;
  }
  delete is;
}

//  The results of a job that runs all umbrella windows, by the names the job
//  gives them (wNN_<file>); "" for any other input.
static string windowResults(TaskJob *task)
{
  istream *is = task ? task->getDataFile(JCode::PRIMARY_INPUT) : 0;
  if (!is) return "";
  string line, names;
  while (std::getline(*is, line)) {
    if (line.compare(0, 9, "%section ") == 0) break;
    int n = 0;
    if (sscanf(line.c_str(), "%%window %d ", &n) != 1) continue;
    char w[16];
    snprintf(w, sizeof w, "w%02d_", n);
    for (const char *f : {"topol.tpr", "pullf.xvg", "pullx.xvg", "confout.gro", "md.log"})
      names += (names.empty() ? "" : " ") + string(w) + f;
  }
  delete is;
  return names;
}

bool Launch::nextOperation(void)
{
#if (!defined(INSTALL) && defined(DEBUG))
cout << "operation: " << p_ops[p_curOp].description << endl;
#endif

  if (p_connection!=NULL && !p_connection->isOpen()) {
    p_lastMessage = p_connection->commError();
    p_valid = false;
  }
  else if (p_localconn!=NULL && !p_localconn->isOpen()) {
    p_lastMessage = p_localconn->commError();
    p_valid = false;
  }
  else if (p_valid && p_curOp == 0 && p_taskjob && p_taskjob->application() &&
           !p_taskjob->application()->missingPack().empty()) {
    // Before any login: without the code's pack there is no parse
    // descriptor or job script to stage (#475).
    p_lastMessage = p_taskjob->application()->missingPackMessage();
    p_valid = false;
  }
  else if (p_valid && p_curOp == 0 && p_cache->fullLaunch && p_taskjob &&
           p_cache->machineName != "localhost" &&
           !LaunchBatch::queueWithoutScheduler(
               p_cache->machineName, p_taskjob->launchdata().queue).empty()) {
    // Before any login: started directly, the job would run on a cluster's
    // login node (#1492).
    p_lastMessage = LaunchBatch::queueWithoutScheduler(
        p_cache->machineName, p_taskjob->launchdata().queue);
    p_valid = false;
  }
  else if (p_valid && p_curOp<p_numOps) {
    p_lastMessage = "";
    p_infoMessage = "";
    p_valid = (this->*p_ops[p_curOp].operation)();
    if (p_valid) {
      p_curOp++;
      if (!p_remoteCheck && p_curOp < p_numOps &&
          p_ops[p_curOp].operation == (launchOperation)&Launch::checkInputRemotely)
        p_curOp++;
    }
  }

  // A failure may come from a machine that is no longer as the batch knows it.
  if (!p_valid && p_hostChecks) p_hostChecks->clear();

  return p_valid;
}

// ------------ Accessors ------------
int Launch::percentDone(void) const
{
  return (int)((double)p_curOp/(double)p_numOps * 100);
}

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if all operations have completed and no errors were
//    detected.
//
///////////////////////////////////////////////////////////////////////////////
bool Launch::done(void) const
{ return (p_valid && p_curOp>=p_numOps); }

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//     Returns the description of the current operation.  After all 
//     operations have are "done", the description is an empty string.
//
//  Implementation
//
///////////////////////////////////////////////////////////////////////////////
string Launch::description(void) const
{ 
  string ret;

  if (p_curOp < p_numOps)
    ret = p_ops[p_curOp].description;

  return ret;
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns the error message associated with the last operation executed.
//    If the operation was sucessful, this will be an empty string.
//////////////////////////////////////////////////////////////////////////////
string Launch::message(void) const
{ return p_lastMessage; }

string Launch::info(void) const
{ return p_infoMessage; }

string Launch::waitsFor(TaskJob *task)
{
  if (task == 0 || task->getSession() == 0) return "";
  if (task->getContentType() == ResourceDescriptor::CT_MDPREPARE) return "";
  if (dynamic_cast<MdTask*>(EDSIFactory::getResource(task->getURL())) == 0)
    return "";
  // a structure attached to the task itself does not depend on the provider
  if (task->getApplicationType() == ResourceDescriptor::AT_GROMACS &&
      !GromacsCalc::startFile(task, JCode::RESTART_OUTPUT, true, "").empty())
    return "";
  TaskJob *prov =
    dynamic_cast<TaskJob*>(task->getInputProvider(task->getSession()));
  if (prov == 0 || prov->getState() == ResourceDescriptor::STATE_COMPLETED)
    return "";
  return prov->getName();
}

// True unless task is a CREST calculation with no optimisation feeding it.
bool Launch::crestFromOptimisation(TaskJob *task)
{
  if (task == 0 || task->application() == 0 ||
      strcasecmp(task->application()->getCodeName().c_str(), "CREST") != 0)
    return true;
  Session *wf = task->getSession();
  // Workflow steps link their structure as "geometry" or "geometry.<point>",
  // never under the empty name getInputProvider() looks up by default.
  Resource *prov = 0;
  if (wf)
    for (Session::Link *l : wf->getLinks())
      if (l->target == task && l->linkType == Session::INPUT_PROVIDER &&
          (l->linkName == "geometry" || l->linkName.rfind("geometry.", 0) == 0)) {
        prov = l->source;
        break;
      }
  // An xTB optimisation that has not run yet still counts: its result is
  // what CREST will start from, and an unfinished source is reported apart.
  return isXtbOptimisation(dynamic_cast<TaskJob*>(prov), false);
}

bool Launch::isXtbOptimisation(TaskJob *task, bool mustBeCompleted)
{
  ICalculation *calc = dynamic_cast<ICalculation*>(task);
  if (calc == 0 || task->application() == 0 ||
      strcasecmp(task->application()->getCodeName().c_str(), "xtb") != 0 ||
      (mustBeCompleted &&
       task->getState() != ResourceDescriptor::STATE_COMPLETED))
    return false;
  const string rt = calc->runtype().name();
  return rt == "Geometry" || rt == "GeoVib";
}

string Launch::launchWarning(void) const
{ return p_launchWarning; }

string Launch::settingsNote(void) const
{ return p_settingsNote; }

void Launch::clearLaunchWarning(void)
{ p_launchWarning = ""; }

// ---------- General Methods  ----------

//////////////////////////////////////////////////////////////////////////////
//
//  Description
//    Store Necessary Experiment Information in a Local Structure
//
//  Implementation
//    Rather than continually open and close transactions, we locally
//    store needed calculation information in a local structure and 
//    access the member structure (p_cache) in subroutines that do the real
//    work of validating and launching a remote job.
//
////////////////////////////////////////////////////////////////////////////// 
void Launch::cacheCalcInfo(const string& importDir, const string& importName,
                           bool reparse)
{
  p_cache = new CalcInfo;

  p_cache->calcURL = p_taskjob->getURL().toString();

  Launchdata launchdata = p_taskjob->launchdata();
  Jobdata jobdata = p_taskjob->jobdata();

  //  A re-parse runs the monitor on a copy of the stored outputs on this
  //  computer, as an import does; the calculation's own machine, user and
  //  job id stay as they are.
  if (reparse) {
    RefMachine* here = RefMachine::abbrevLookup(RCommand::whereami());
    if (!here) here = RefMachine::refLookup("localhost");
    if (here) launchdata.machine = here->refname();
    delete here;
    launchdata.user = "";
    launchdata.remoteShell = "";
    jobdata.jobid = "";
    jobdata.jobpath = importDir;
    if (!jobdata.jobpath.empty() && jobdata.jobpath.back() == '/')
      jobdata.jobpath.pop_back();
  }
  p_cache->reparse = reparse;
  p_cache->machineName = launchdata.machine;

  p_cache->scriptName = submitPrefix + p_taskjob->getName();

  // The server-owned request directory holds monitor config and bookmarks
  // across worker restarts. Ordinary client launches keep using temp space.
  if (serverOwnedMonitoring && !serverWorkerDirectory.empty()) {
    p_cache->directory = serverWorkerDirectory;
  } else {
    SDirectory* dir = TempStorage::getTempJobDirectory(
                                  p_taskjob->getURL().getFilePathTail().c_str());
    p_cache->directory = dir->path();
  }

  const JCode* jcode = p_taskjob->application();
  p_cache->appName = jcode->name();
  p_cache->codeName = jcode->getCodeName();
  p_cache->jobId = jobdata.jobid;
  p_cache->userName = launchdata.user;
  p_cache->remoteShell = launchdata.remoteShell;
  p_cache->remoteDir = jobdata.jobpath;

  const QueueManager* queueMgr = 
    QueueManager::lookup(p_cache->machineName);
  string queueMgrName;
  if (queueMgr == (QueueManager*)0)
    queueMgrName = "Shell";
  else
    queueMgrName = queueMgr->queueMgrName();

  p_cache->mgr = RefQueueManager::lookup(queueMgrName.c_str());
  EE_ASSERT(p_cache->mgr != (RefQueueManager*)0, EE_FATAL,
            "No queue manager found for specified machine!");

  // Warn, never block; a re-parse submits nothing.
  if (!reparse) {
    // the stored account is empty unless the machine uses accounts
    const string w = SubmitHeaderCheck::warning(
        RefMachine::config(p_cache->machineName), queueMgrName,
        !launchdata.account.empty());
    if (!w.empty())
      p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
    vector<string> rows;
    const JCode* jcode = CodeFactory::lookup(p_cache->codeName.c_str());
    if (jcode != 0)
      jcode->get_string_list("ProgramRows", rows);
    const string g = GpuLaunchCheck::warning(
        RefMachine::config(p_cache->machineName), p_cache->codeName,
        launchdata.gpus,
        std::find(rows.begin(), rows.end(), "gpuprog") != rows.end());
    if (!g.empty())
      p_launchWarning = p_launchWarning.empty() ? g : p_launchWarning + "\n" + g;
    const string x = ExcludeNodes::warning(
        RefMachine::config(p_cache->machineName), queueMgrName);
    if (!x.empty())
      p_launchWarning = p_launchWarning.empty() ? x : p_launchWarning + "\n" + x;
  }

  p_cache->scratchDir = launchdata.scratchdir;

  p_cache->importDir = importDir;
  p_cache->importName = importName;

  // Set flag for whether a frontend machine is needed, which means
  // to do the single RCommand based job launch and file transfer
  RefMachine* refMachine = RefMachine::refLookup(p_cache->machineName);
  if (refMachine == (RefMachine*)0) {
    // A job's persisted machine name can legitimately no longer match any
    // currently-registered machine (e.g. after a machine rename) --
    // refLookup() returns null by design in that case. Without this
    // guard, this constructor-time null deref pre-empts the graceful
    // "not a registered ECCE machine" handling this class already has
    // further down (see p_lastMessage's use around doLaunch()) -- that
    // code is unreachable for this exact case because this runs first.
    p_valid = false;
    p_lastMessage = p_cache->machineName + " is not a registered ECCE machine";
    return;
  }
  p_cache->frontendFlag = refMachine->singleConnect() ||
                       (refMachine->frontendMachine()!="" &&
                        (refMachine->frontendBypass()=="" ||
                        !RCommand::isSameDomain(refMachine->frontendBypass())));

  p_cache->checkScratchFlag = refMachine->checkScratch();

  // Get system and calc name for md tasks, if MD 
  MdTask *mdTask = 0;

  p_cache->isMd = false;
  p_cache->isGromacs = false;
  p_cache->mdSystemName = "";
  p_cache->mdCalcName = "";
  p_cache->mdStoreTrj = 0;
  p_cache->mdWriteTraj = false;
  p_cache->mdLeaveTraj = false;
  p_cache->mdPull = false;
  p_cache->mdBatchOutput = false;
  p_cache->mdPMFOutput = false;

  try {
    mdTask = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_taskjob->getURL()));

    if (mdTask != 0) {
      p_cache->isMd = true;
      p_cache->isGromacs =
        (mdTask->getApplicationType() == ResourceDescriptor::AT_GROMACS);
      p_cache->mdSystemName = mdTask->getSystemName();
      p_cache->mdCalcName = mdTask->getCalcName();

      if (!p_isPrepareTask) {
        // The logic to populate the model correctly is pretty tricky
        // Panels that are to be referenced must be "pushed" so the model
        // fields are populated.
        vector<NWChemMDModel::GUIPanel> panels;
        panels.push_back(NWChemMDModel::FILES);
        panels.push_back(NWChemMDModel::THERMODYNAMICS);
        panels.push_back(NWChemMDModel::INTERACTION);
        NWChemMDModel taskModel(panels);
        try {
          mdTask->getTaskModel(taskModel);

          FilesModel *fmodel = taskModel.getFilesModel();
          if (fmodel) {
            p_cache->mdStoreTrj = fmodel->getTrajectoryStorage();
            p_cache->mdWriteTraj = fmodel->getWriteTrajectory();
            p_cache->mdBatchOutput = fmodel->getUseBatches() &&
                                     !p_cache->isGromacs;
          }
          InteractionModel *imodel = taskModel.getInteractionModel();
          if (imodel) {
            p_cache->mdLeaveTraj = imodel->getGromacsRun().leaveTraj;
            p_cache->mdPull = imodel->getGromacsRun().pull;
          }
          ThermodynamicsModel *tmodel = taskModel.getThermodynamicsModel();
          if (tmodel) {
            p_cache->mdPMFOutput = tmodel->getUsePmf();
          }
        } catch (...) {
        }
      }
    }
  }
  catch (...) {
  }
}


///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    The local directory holding the generated input deck and submit
//    script.  For a noRemoteAccess launch this is what the user needs
//    (issue #94): ECCE has done everything it can, and the contents of this
//    directory are what they copy to the machine themselves.
//
///////////////////////////////////////////////////////////////////////////////
string Launch::stagingDirectory(void) const
{
  return (p_cache != (CalcInfo*)0) ? p_cache->directory : "";
}


//  A launch that stopped before the job store took over leaves its
//  staging directory behind (eccejobmaster removes it after a job);
//  a noRemoteAccess launch keeps it, it is what the user copies.
void Launch::removeStaging(void)
{
  if (serverOwnedMonitoring || p_storeStarted || p_localOnly ||
      p_cache == (CalcInfo*)0 ||
      p_cache->directory.empty())
    return;
  SDirectory dir(p_cache->directory.c_str());
  if (dir.exists())
    (void)dir.remove();
  p_cache->directory = "";
}


bool Launch::isLocalOnly(void) const
{
  return p_localOnly;
}


//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if the remote communication shell is successfully
//    established.
//////////////////////////////////////////////////////////////////////////////
bool Launch::validateRemoteLogin(void)
{
  bool ret = true;

  RefMachine* refMachine = RefMachine::refLookup(p_cache->machineName);
  if (refMachine != (RefMachine*)0) {
    p_cache->fullMachineName = refMachine->fullname();
    string locShell = refMachine->shell();
    string shellPath = refMachine->shellPath();
    string libPath = refMachine->libPath();
    string sourceFile = refMachine->sourceFile();
    string frontendMachine = refMachine->frontendMachine();
    string frontendBypass = refMachine->frontendBypass();

    string password = (*p_options)["##password1##"];

    if (!p_connection)
      p_connection = new RCommand(p_cache->fullMachineName,
                                  p_cache->remoteShell, locShell,
                                  p_cache->userName, password,
                                  frontendMachine, frontendBypass,
                                  shellPath, libPath, sourceFile, 0,
                                  p_cache->frontendFlag);

  } else {
    p_lastMessage = p_cache->machineName;
    p_lastMessage += " is not a registered ECCE machine";
    ret = false;
  }

  if (ret) {
    ret = p_connection->isOpen();
    if (!ret)
      p_lastMessage = p_connection->commError();
#ifdef _WIN32
    // Without fork() or socketpair() the job store's monitor runs only
    // through eccesshmaster: say so now, before anything is submitted.
    else if (p_connection->sshBackend() == "libssh" &&
             !p_connection->sharedLogin()) {
      ret = false;
      p_lastMessage = "On Windows the job monitor needs ECCE's shared login "
        "(eccesshmaster), and it could not be started: " +
        (p_connection->sharedLoginError() != "" ?
         p_connection->sharedLoginError() :
         string("it is turned off (ECCE_SSH_MASTER=off)"));
    }
#endif
    else
      // The status area shows how the connection was made, so a
      // transport problem can be told apart without reading a trace.
    {
      string how = p_connection->sshBackend();
      if (how == "") how = "local";
      if (p_connection->frontEndMode() != "")
        how += ", front end " + p_connection->frontEndMode();
      p_infoMessage = "Connected (" + how + ")";
    }
  }

  return ret;
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if the local directory exists and is a directory.
//////////////////////////////////////////////////////////////////////////////
bool Launch::validateLocalDir(void)
{
  p_localconn = new RCommand("system");

  bool ret = p_localconn->isOpen();
  if (!ret)
    p_lastMessage = p_localconn->commError();
  else {
    ret = p_localconn->directory(p_cache->directory);
    if (!ret)
      p_lastMessage = "Local calculation directory " +
                      p_cache->directory + " does not exist.";
    else {
      ret = p_localconn->writable(p_cache->directory);
      if (!ret)
        p_lastMessage = "Local calculation directory " +
                        p_cache->directory + " is not writable.";
    }
  }

  return ret;
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Validates SingleJob.
//    This is the last line of defense before actually trying to execute
//    a job.  So far, the only thing that can go wrong is if the input
//    file doesn't actually exist.
//////////////////////////////////////////////////////////////////////////////
static string guessRunName(const string& code, const string& input,
                           const string& name)
{
  // OLDENS uses the input job's basename, while the stored input needs its
  // own MIME type to stay distinct from the calculation's density output.
  if (code == "MOPAC" && name == "guess.denin") {
    const size_t dot = input.find_last_of('.');
    return input.substr(0, dot) + ".den";
  }
  return name;
}


bool Launch::validateCalculation(void)
{
  bool ret = false;

  if (p_taskjob) {
    if ( (( p_cache->mdSystemName.empty() &&  p_cache->mdCalcName.empty()) &&
         (!p_cache->isMd) ) || 
         ((!p_cache->mdSystemName.empty() && !p_cache->mdCalcName.empty()) &&
         ( p_cache->isMd)) ) {
      string tmpInput = (*p_options)["##input##"];
      EE_RT_ASSERT(!tmpInput.empty(), EE_FATAL, "No Input File Name!");
      string inputFileName = tmpInput;

      istream* is = p_taskjob->getDataFile(JCode::PRIMARY_INPUT);
      if (is) {
        string inputFilePath = p_cache->directory + "/" +inputFileName;
        ofstream ofs(inputFilePath.c_str());

        if (ofs) {
          ret = copyStoredFile(is, ofs, false);
          if (!ret)
            p_lastMessage = incompleteCopy(inputFilePath);

          delete is;
          is = 0;

          // process any auxiliary basis set files (Amica)
          vector<EcceURL> basvec = auxInputUrls();
          const vector<string> guesses = p_taskjob->orbitalGuessFiles();
          for (int ib=0; ret && ib<basvec.size(); ib++) {
            //  Binary, and the stream form of a stored file stops at the
            //  first NUL byte, so this one goes straight to a file.
            if (std::find(guesses.begin(), guesses.end(),
                          basvec[ib].getFilePathTail()) != guesses.end()) {
              inputFilePath = p_cache->directory + "/" +
                              guessRunName(p_cache->codeName, inputFileName,
                                           basvec[ib].getFilePathTail());
              SFile guessDest(inputFilePath);
              if (p_taskjob->getAnyFile(basvec[ib], &guessDest) == 0) {
                ret = false;
                p_lastMessage = "The orbital guess file could not be "
                                "copied from the data server";
                break;
              }
              continue;
            }
            if (isBinaryInput(basvec[ib].getFilePathTail())) {
              inputFilePath = p_cache->directory + "/" + basvec[ib].getFilePathTail();
              SFile dest(inputFilePath);
              if (p_taskjob->getAnyFile(basvec[ib], &dest) == 0) {
                ret = false;
                p_lastMessage = incompleteCopy(inputFilePath);
                break;
              }
              continue;
            }
            is = p_taskjob->getAnyFile(basvec[ib]);
            if (is) {
              inputFilePath = p_cache->directory + "/" + basvec[ib].getFilePathTail();
              ofs.open(inputFilePath.c_str(), ios::out | ios::binary);
              if (ofs) {
                if (!copyStoredFile(is, ofs, p_cache->isGromacs)) {
                  ret = false;
                  p_lastMessage = incompleteCopy(inputFilePath);
                }
              } else {
                ret = false;
                p_lastMessage =
                      "Basis set input file could not be written to local disk";
                delete is;
                is = 0;
                break;
              }
              delete is;
              is = 0;
            } else {
              ret = false;
              p_lastMessage = "Basis set input file missing from calculation";
            }
          } /* for */

          //  Restart file
          if (p_cache->isMd && p_restartProvider!=0) {
            vector<EcceURL> restartFiles = p_restartProvider->getDataFiles(
                                                         JCode::RESTART_OUTPUT);
            if (restartFiles.size() > 0) {
              is = !p_restartFile.empty()
                ? p_restartProvider->getAnyFile(p_restartFile[0])
                : p_restartProvider->getDataFile(JCode::RESTART_OUTPUT);
              if (is) {
                inputFilePath = p_cache->directory + "/" +
                                stagedRestartName(p_cache);
                ofs.open(inputFilePath.c_str(), ios::out | ios::binary);
                if (ofs) {
                  if (!copyStoredFile(is, ofs, p_cache->isGromacs)) {
                    ret = false;
                    p_lastMessage = incompleteCopy(inputFilePath);
                  }
                }
                delete is;
                is = 0;
              }
            }
          } else if (p_cache->isMd && !p_isPrepareTask && !hasGromacsRunTpr(p_taskjob)) {
            p_lastMessage = p_cache->isGromacs ?
              "No starting structure (.gro) is attached to this task or an "
              "earlier one in the study. Attach one on the Inputs tab of the "
              "task editor." :
              "Unable to find restart file from previous MD Study task";
            return false;
          }

          // Topology file
          if (p_cache->isMd && p_topologyProvider!=0) {
            vector<EcceURL> topologyFiles = p_topologyProvider->getDataFiles(
                                                      JCode::TOPOLOGY_OUTPUT);
            if (topologyFiles.size() > 0) {
              is = !p_topologyFile.empty()
                ? p_topologyProvider->getAnyFile(p_topologyFile[0])
                : p_topologyProvider->getDataFile(JCode::TOPOLOGY_OUTPUT);
              if (is) {
                inputFilePath = p_cache->directory + "/" +
                                stagedTopologyName(p_cache);
                ofs.open(inputFilePath.c_str(), ios::out | ios::binary);
                if (ofs) {
                  if (!copyStoredFile(is, ofs, p_cache->isGromacs)) {
                    ret = false;
                    p_lastMessage = incompleteCopy(inputFilePath);
                  }
                }
                delete is;
                is = 0;
              }
            }
          } else if (p_cache->isMd && !p_isPrepareTask && !hasGromacsRunTpr(p_taskjob)) {
            p_lastMessage = p_cache->isGromacs ?
              "No topology (.top) is attached to this task or an earlier "
              "one in the study. Attach one on the Inputs tab of the task "
              "editor." :
              "Unable to find topology file from previous MD Study task";
            return false;
          }

          if (p_isPrepareTask) {
            // Fragment Provider
            if (p_fragmentProvider != 0)  {
              vector<EcceURL> topologyFiles = p_fragmentProvider->getDataFiles(JCode::FRAGMENT_OUTPUT);
              if (topologyFiles.size() > 0) {
                is = p_fragmentProvider->getDataFile(JCode::FRAGMENT_OUTPUT);
              }
            }
            // Original Fragment
            else {
              MdTask *mdTask = 0;
              mdTask = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_taskjob->getURL()));
              if (mdTask != 0) {
                is = mdTask->getInputFragmentAsFile();
                mdTask = 0;
              }
            }
            // Save fragment
            if (is) {
              inputFilePath = p_cache->directory + "/" + p_cache->mdSystemName + ".pdb";
              ofs.open(inputFilePath.c_str(), ios::out | ios::binary);
              if (ofs) {
                if (!copyStoredFile(is, ofs, false)) {
                  ret = false;
                  p_lastMessage = incompleteCopy(inputFilePath);
                }
              } else {
                ret = false;
                p_lastMessage = "Unable to write chemical system pdb file for MD Prepare task";
              }
              delete is;
              is = 0;
            } else if (!(p_cache->isGromacs && hasGromacsSourcePdb())) {
              // A GROMACS Prepare may start from an attached .gmxpdb instead
              ret = false;
              // A GROMACS Prepare's structure comes from its Source, which
              // is rarely the Builder.
              p_lastMessage = p_cache->isGromacs ?
                "This Prepare task has no structure yet. Source Mineral: "
                "press Build topology, then Save. Source Protein: choose a "
                "PDB file (Structure: PDB file...), or build the structure "
                "in the Builder and Save." :
                "This Prepare task has no structure. Open it in the "
                "Builder (Builder... button), build or load the structure, "
                "and Save.";
            }
          }
        } 
        else {
          p_lastMessage = "Input file could not be written to local disk";
          delete is;
          is = 0;
        }

      } else
        p_lastMessage = "Input file missing from calculation";
    } else 
      p_lastMessage = "Could not determine MD System and Calc names";
  } else
    p_lastMessage = "Not a valid calculation";

  return ret;
}

// Removes the files of a directory (quoted for sh) that match a glob; not
// folders and not dot files.  Fails, with the name, when one is still there.
// find goes first, as very many names are too long for one rm; the loop is what
// decides, and it does the work where find is another program (Windows).
static string removeFilesScript(const string& dir, const string& glob)
{
  return "unset CDPATH; cd -P -- " + dir + " && [ -r . ] || exit 1\n"
         "find . ! -name . -prune -name '" + glob + "' ! -name '.*' ! -type d "
         "-exec rm -f {} + 2>/dev/null\n"
         "for f in ./" + glob + "; do\n"
         "[ -d \"$f\" ] && [ ! -L \"$f\" ] && continue\n"
         "[ -e \"$f\" ] || [ -L \"$f\" ] || continue\n"
         "rm -f \"$f\"\n"
         "[ -e \"$f\" ] || [ -L \"$f\" ] || continue\n"
         "printf '%s\\n' \"$f\"; exit 1\n"
         "done\nexit 0";
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if the remote dir exists or can be created,
//    is writable, and is not in afs.
//////////////////////////////////////////////////////////////////////////////
bool Launch::validateRemoteDir(void)
{
  bool ret = checkRemoteDir(p_cache->remoteDir, true) &&
             checkDiskSpace(p_cache->remoteDir);

  if (ret) {
    string parseFileName = (*p_options)["##parse##"];
    string outputFileName = (*p_options)["##output##"];
    EE_RT_ASSERT(!parseFileName.empty() && !outputFileName.empty(),
                 EE_FATAL, "No Parse/Output File Names!");
    string propertyFileName = (*p_options)["##property##"];
    string auxiliaryFileName = (*p_options)["##auxiliary##"];

    substituteRealFileName(parseFileName);
    substituteRealFileName(outputFileName);
    substituteRealFileName(propertyFileName);
    substituteRealFileName(auxiliaryFileName);

    // Questions first.  Only a folder without output of an earlier run is
    // cleared in the same session (over ssh each one costs a round trip,
    // #1504); else that output is kept first, which can fail on a full disk,
    // and until then nothing of that run may go.
    const string dir = p_cache->remoteDir + "/";
    const string where = " in " + p_cache->remoteDir + " on " +
                         p_cache->machineName;
    RemoteSteps look;
    string outputs = "[ ! -e " + RCommand::quotePath(dir + outputFileName) + " ]";
    const int hasOutput = look.add("test -e " +
                                   RCommand::quotePath(dir + outputFileName));
    int hasParse = -1, hasFirst = -1;
    string wildfile;
    if (parseFileName!="" && outputFileName!=parseFileName) {
      const string parse = RCommand::quotePath(dir + parseFileName);
      hasParse = look.add("test -e " + parse);
      outputs += " && [ ! -e " + parse + " ]";
      // special logic to remove batch sequenced parse files
      // otherwise the job monitoring will think the job is already
      // running when really the parse files are from a previous run
      string first = dir + parseFileName;
      const size_t pos = first.find_last_of('.');
      if (pos != string::npos) {
        wildfile = first;
        wildfile.insert(pos, "*");
        first.insert(pos, "001");
        hasFirst = look.add("test -e " + RCommand::quotePath(first));
        outputs += " && [ ! -e " + RCommand::quotePath(first) + " ]";
      }
    }
    const int nothingKept = look.add(outputs, true);

    int status = -1;
    vector<int> results;
    auto clear = [&](RemoteSteps& steps) {
      // The job monitor stops at once when it finds this file from an older run.
      const string old = RCommand::quotePath(dir + ".ecce.status");
      status = steps.add("rm -f " + old + "\n[ ! -e " + old +
                         " ] && [ ! -L " + old + " ]", true);
      // Results of the earlier run: left there, they would be read as this one's.
      for (const string& name : {propertyFileName, auxiliaryFileName})
        if (name != "") {
          const string f = RCommand::quotePath(dir + name);
          results.push_back(steps.add("rm -f " + f + "\n[ ! -e " + f +
                                      " ] && [ ! -L " + f + " ]"));
        }
      results.push_back(steps.add(
          removeFilesScript(RCommand::quotePath(p_cache->remoteDir), "*.desc")));
      // Emptied here, the job store writes the new job's id into it.  A folder
      // of an older ECCE has none, and none is made up for it later.
      (void)steps.add(": > " + RCommand::quotePath(dir + ".ecce.job"));
      // What is there now, so that it is not taken for output of this job.
      (void)steps.add(OutputCopyCheck::listEarlierScript(
          RCommand::quotePath(p_cache->remoteDir)));
    };
    auto notCleared = [&]() {
      p_lastMessage = "The files of an earlier run" + where +
                      " could not be cleared: " + p_connection->commError();
      return false;
    };
    clear(look);
    if (!p_connection->execSteps(look, 120)) return notCleared();

    RemoteSteps later;
    RemoteSteps* done = &look;
    if (!look.ok(nothingKept)) {
      // Appending can take long, so each file has a session and a time limit of
      // its own.  The original goes only once it is safe in the .old file.
      if (look.ok(hasOutput) &&
          !keepOldFile(RCommand::quotePath(dir + outputFileName),
                       dir + outputFileName))
        return false;
      if (look.ok(hasParse)) {
        if (!keepOldFile(RCommand::quotePath(dir + parseFileName),
                         dir + parseFileName))
          return false;
      } else if (look.ok(hasFirst) &&
                 !keepOldFile(RCommand::quoteGlob(wildfile), dir + parseFileName))
        return false;
      results.clear();
      clear(later);
      if (!p_connection->execSteps(later, 120)) return notCleared();
      done = &later;
    }
    if (!done->ok(status)) {
      p_lastMessage = "The old .ecce.status file" + where +
                      " could not be removed; the job would be taken as "
                      "ended. " + done->text(status);
      return false;
    }
    for (const int step : results)
      if (!done->ok(step)) {
        p_lastMessage = "Result files of an earlier run" + where +
                        " could not be removed; they would be taken as "
                        "results of this one. " + done->text(step);
        return false;
      }
  }

  return ret;
}

// Appends the files (quoted for sh) to file.old and removes them.
bool Launch::keepOldFile(const string& files, const string& file)
{
  const string old = RCommand::quotePath(file + ".old");
  RemoteSteps steps;
  const int kept = steps.add("cat " + files + " >> " + old +
                             " && rm -f " + files);
  const bool answered = p_connection->execSteps(steps, 300);
  if (answered && steps.ok(kept)) return true;
  p_lastMessage = "The output of an earlier run, " + file + " on " +
      p_cache->machineName + ", could not be added to " + file + ".old: " +
      (answered ? steps.text(kept) : p_connection->commError());
  return false;
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if the scratch dir exists or can be created,
//    is writable, and is not in afs.
//////////////////////////////////////////////////////////////////////////////
bool Launch::validateScratchDir(void)
{
  bool ret = true;
  // On some machines (chinook, mitcluster) we don't want to validate the
  // scratch directory because it's not writable on the login nodes so the
  // check would always fail
  if (p_cache->scratchDir!="" && p_cache->checkScratchFlag) {
    ret = p_cache->scratchDir==p_cache->remoteDir ||
          checkRemoteDir(p_cache->scratchDir, false);
  }
  return ret;
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    First, check if the directory already exists.  If it does we
//    need to make sure it's writable.  If it doesn't, we have to
//    do a recursive mkdir.
//////////////////////////////////////////////////////////////////////////////
bool Launch::checkRemoteDir(const string& remoteDir, const bool& rerunCheck)
{
  bool ret = remoteDir[0]=='/' || remoteDir[0]=='~';
#ifdef _WIN32
  // A local run directory is a drive path, "C:/..." or "C:\...".
  // Create it here: the "mkdir -p" below has no shell to run in.
  if (remoteDir.size() > 2 && isalpha((unsigned char)remoteDir[0]) &&
      remoteDir[1]==':' && (remoteDir[2]=='/' || remoteDir[2]=='\\')) {
    ret = true;
    std::error_code ec;
    ecce::fs::create_directories(remoteDir, ec);
  }
#endif

  // First see if it already exists
  if (ret) {
    const string dir = RCommand::quotePath(remoteDir);
    const bool rerun = rerunCheck && p_taskjob->getRerun();
    RemoteSteps steps;
    const int made = steps.add("[ -d " + dir + " ] || mkdir -p " + dir, true);
    int cleared = -1;
    if (rerun) {
      // if a reset for rerun operation was done delete all the existing
      // run directory files and clear the rerun flag.  validateRemoteDir
      // removes the status file on its own.
      cleared = steps.add(removeFilesScript(dir, "*"));
    }
    const int writable = steps.add("test -w " + dir);
    ret = p_connection->execSteps(steps, rerun ? 120 : 30);
    if (!ret)
      p_lastMessage = p_connection->commError();
    else {
      if (steps.ok(cleared)) p_taskjob->setRerun(false);
      const string what = "The remote directory " + remoteDir + " on " +
                          p_cache->machineName;
      ret = steps.ok(writable);
      if (!steps.ok(made))
        p_lastMessage = what + " cannot be created (no write permission?)";
      else if (!ret)
        p_lastMessage = what + " is not writable.";
      else if (rerun && !steps.ok(cleared)) {
        ret = false;
        p_lastMessage = "The files of the earlier run in " + remoteDir +
                        " on " + p_cache->machineName + " could not be "
                        "removed; the job would mix them with its own. " +
                        steps.text(cleared);
      }
    }
  } else {
    p_lastMessage = "The remote directory " + remoteDir + 
                    " on " + p_cache->machineName +
                    " must begin with / or ~ (absolute path).";
  }

  return ret;
}

// A question about the machine as this login sees it, not about the job.  The
// jobs of a batch share the answer `keep`, as long as the login, what it sets
// up and the machine's registration are the same; any other is asked again.
bool Launch::hostAnswer(const string& script, const string& keep,
                        string& answer)
{
  string key;
  RefMachine* m = RefMachine::refLookup(p_cache->machineName);
  const string scope = p_hostChecks != 0 && m != 0 ? p_connection->loginScope()
                                                   : string();
  if (!scope.empty()) {
    for (const string& f : {p_cache->machineName, p_cache->userName,
             p_cache->remoteShell, string(m->fullname()), string(m->shell()),
             string(m->shellPath()), string(m->libPath()),
             string(m->sourceFile()), string(m->frontendMachine()),
             scope, script})
      key += std::to_string(f.size()) + ":" + f;
    const std::map<string,string>::const_iterator it = p_hostChecks->find(key);
    if (it != p_hostChecks->end()) { answer = it->second; return true; }
  }
  RemoteSteps steps;
  const int asked = steps.add(script);
  answer = "";
  if (!p_connection->execSteps(steps, 30) || !steps.ok(asked)) return false;
  answer = steps.text(asked);
  if (!key.empty() && answer == keep) (*p_hostChecks)[key] = answer;
  return true;
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if there is enough disk space to at least start the job
//////////////////////////////////////////////////////////////////////////////
bool Launch::checkDiskSpace(const string& dir)
{
  bool ret = true;

  string found;
  if (hostAnswer("for f in /usr/sbin /etc /bin; do\n"
                 "[ -x $f/mkfile ] && { echo yes; exit 0; }\ndone\necho no",
                 "no", found) && found == "yes") {

    string testFile = dir + "/test_mkfile";
    string cmd = "mkfile 2m " + RCommand::quotePath(testFile);
    string err = "The remote directory " + dir +
                    " on " + p_cache->machineName +
                    " does not have enough available disk space.";

    ret = p_connection->exec(cmd, err);
    if (!ret) {
      p_lastMessage = p_connection->commError();
      if (p_lastMessage.find("The remote directory ") != 0) {
        p_lastMessage = "";
        ret = true;
      }
    }

    cmd = "rm -f " + RCommand::quotePath(testFile);
    (void)p_connection->exec(cmd);
  }

  return ret;
}


///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if the remote command executes successfully.
//
///////////////////////////////////////////////////////////////////////////////
bool Launch::checkRemoteCmd(const string& command,
                                 const string& msg)
{
  bool ret = p_connection->exec(command, msg);
#if (!defined(INSTALL) && defined(DEBUG))
  cout << "cmd " << command << endl;
#endif
  if (!ret)
    p_lastMessage = p_connection->commError();

  return ret;
}

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if the local command succeeds.
//
///////////////////////////////////////////////////////////////////////////////
bool Launch::checkLocalCmd(const string& command,
                                const string& msg)
{
  bool ret = p_localconn->exec(command, msg);
#if (!defined(INSTALL) && defined(DEBUG))
  cout << "cmd " << command << endl;
#endif
  if (!ret)
    p_lastMessage = p_localconn->commError();

  return ret;
}

vector<string> Launch::jobMasterWords(const string& pipe, bool import,
                                      const string& dir, const string& calcURL,
                                      const string& tries, const string& jobId,
                                      const string& configFile)
{
  // These went through RCommand::quotePath into a sh line, which expanded a
  // leading ~ locally, for -remoteDir as for -importDir.  The job id went in
  // unquoted, so sh expanded everything in it; it now goes as it is.
  vector<string> w = {"nohup", Spawn::tool("eccejobmaster"),
                      "-pipe", RCommand::localTilde(pipe),
                      import ? "-importDir" : "-remoteDir",
                      RCommand::localTilde(dir),
                      "-calcURL", RCommand::localTilde(calcURL),
                      "-restartTries", tries};
  if (jobId != "") {
    w.push_back("-jobId");
    w.push_back(jobId);
  }
  w.push_back("-configFile");
  w.push_back(RCommand::localTilde(configFile));
  return w;
}

// CP2K writes one .pdos per kind and &LDOS list, but only when the deck has
// a &PDOS section; ask for the wildcard only then, so an ordinary run's
// copy-back does not fetch (and log) a pattern that can never match.  The
// section name is case-insensitive and must start a line: a "!" comment or a
// keyword that merely contains the name does not count (#720).
string Launch::cp2kCopyBackPatterns(const string& deck)
{
  size_t start = 0;
  while (start < deck.size()) {
    size_t nl = deck.find('\n', start);
    string line = deck.substr(start, nl == string::npos ? string::npos
                                                       : nl - start);
    string s = STLUtil::trim(line);
    if (!s.empty() && s[0] != '!') {
      string first = STLUtil::lower(s);
      first = first.substr(0, first.find_first_of(" \t"));
      if (first == "&pdos")
        return "*.pdos";
    }
    if (nl == string::npos)
      break;
    start = nl + 1;
  }
  return "";
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Returns true if python3 (3.6 or newer) or perl is found on the remote
//    server; the job monitor and the job script's helpers run on one of them
//    (python3 preferred; JobStore's initMon chooses).
//
//////////////////////////////////////////////////////////////////////////////
bool Launch::validateRemoteInterpreter(void)
{
  string answer;
  if (hostAnswer(
      "python3 -c 'import sys; sys.exit(0 if sys.version_info >= (3, 6) else 1)'"
      " >/dev/null 2>&1 && echo yes", "yes", answer))
    return true;
  return (checkRemoteCmd("perl -e 'exit 0'",
      "Neither python3 (version 3.6 or newer) nor perl was found on the "
      "remote machine; ECCE's job monitor needs one of them."));
}


//  The code's own check of its input (<RemoteCheck>), on the machine and in
//  the environment of the job.  What it finds is the user's decision, like
//  the launch script's own check; a check that cannot run there (no program
//  on a login node, too slow) never holds the launch up.
bool Launch::enterRunDir(void)
{
  if (!p_inRunDir) p_inRunDir = p_connection->cd(p_cache->remoteDir);
  return p_inRunDir;
}

bool Launch::checkInputRemotely(void)
{
  int limit = 30;
  if (getenv("ECCE_REMOTE_CHECK_TIMEOUT") != NULL)
    limit = (int)strtol(getenv("ECCE_REMOTE_CHECK_TIMEOUT"), (char**)NULL, 10);
  if (limit < 1) limit = 30;

  std::ostringstream cmd;
  cmd << "sh ./ecce-check.sh " << limit;
  string output;
  //  The script ends itself at the limit; the margin is for a slow answer.
  bool ran = enterRunDir() &&
             p_connection->execout(cmd.str(), output, "", limit + 15);
  output.erase(std::remove(output.begin(), output.end(), '\r'), output.end());

  int status = 125;
  const string begin = "ECCE-CHECK-BEGIN\n", ready = "ECCE-CHECK-READY\n",
               finish = "ECCE-CHECK-END ";
  const size_t from = output.find(begin), to = output.rfind(finish);
  ran = ran && from != string::npos && to != string::npos && to > from;
  if (ran) {
    status = atoi(output.c_str() + to + finish.size());
    output = output.substr(from + begin.size(), to - from - begin.size());
    //  Without it the machine's environment lines ended the script.
    const size_t start = output.find(ready);
    ran = start != string::npos;
    if (ran) output.erase(0, start + ready.size());
  }

  const string where = p_cache->codeName + " input was not checked on " +
                       p_cache->machineName + " before the submission: ";
  if (status == 124) {
    std::ostringstream why;
    why << where << "the check took more than " << limit << " s.";
    p_infoMessage = why.str();
    return true;
  }
  if (!ran || (status >= 125 && status <= 127)) {
    p_infoMessage = where + "the check could not be run there.";
    return true;
  }

  const string reader = p_taskjob->application()->remoteCheckReader();
  if (!reader.empty()) {
    const string file = p_cache->directory + "/ecce-check.txt";
    ofstream os(file.c_str(), ios::out | ios::trunc | ios::binary);
    os << status << "\n" << output;
    os.close();
    changeWD(p_cache->directory);
    string said;
    const bool read = p_localconn->execout(RCommand::quotePath(
        Ecce::codeFile(Ecce::CodeParsers, reader)) + " -r ecce-check.txt", said);
    (void)std::remove(file.c_str());
    said.erase(std::remove(said.begin(), said.end(), '\r'), said.end());
    const string marker = "ECCE-LAUNCH-WARNING\n";
    const size_t mark = said.find(marker);
    if (read && mark == string::npos) {
      p_infoMessage = said.substr(0, said.find_last_not_of("\n ") + 1);
      return true;
    }
    //  A reader that failed must not hide what the check itself reported.
    if (read) output = said.substr(mark + marker.size());
    else if (status == 0) return true;
  }
  else if (status == 0) {
    p_infoMessage = output.substr(0, output.find_last_not_of("\n ") + 1);
    return true;
  }
  if (output.find_first_not_of("\n ") == string::npos)
    output = "The check of the input on " + p_cache->machineName + " failed.";
  p_launchWarning = p_launchWarning.empty() ? output : p_launchWarning + "\n" + output;
  return true;
}


//  Whether this job runs the program that comes with ECCE.
static bool usesOwnProgram(TaskJob *job, const string& code)
{
  //  True as well for a code that has no other program.
  string setting, program;
  if (!RefMachine::ownProgramWhen(code, setting, program)) return true;
  ICalculation *calc = dynamic_cast<ICalculation*>(job);
  if (calc == 0) return false;
  std::unique_ptr<GUIValues> details(calc->guiparams());
  const string::size_type eq = setting.find('=');
  GUIValue *value = details ? details->get(setting.substr(0, eq)) : 0;
  return value != 0 && eq != string::npos &&
      value->getValueAsString() == setting.substr(eq + 1);
}

//  What ECCE's own program for this code says this computer lacks for the
//  job, such as a model file; "" when nothing, or when it has no such check.
static string ownProgramWarning(TaskJob *job, const string& code)
{
  string setting, program;
  const string option = RefMachine::ownProgramCheck(code);
  ICalculation *calc = dynamic_cast<ICalculation*>(job);
  if (option.empty() || calc == 0 ||
      !RefMachine::ownProgramWhen(code, setting, program)) return "";
  string path = string(Ecce::ecceHome()) + "/bin/" + program;
#ifdef _WIN32
  path += ".exe";
#endif
  if (!SFile(path).exists()) return "";
  std::unique_ptr<std::istream> deck(calc->getDataFile(JCode::PRIMARY_INPUT));
  std::unique_ptr<SFile> copy(deck ? TempStorage::getTempFile("ECCEcheck") : 0);
  if (!copy) return "";
  {
    ofstream os(copy->path().c_str(), ios::out | ios::trunc | ios::binary);
    os << deck->rdbuf();
  }
  RCommand local;
  string said;
  //  False for exit status 1, which is how the program reports something.
  const bool fine = local.execout(RCommand::quotePath(path) + " " + option + " " +
                                  RCommand::quotePath(copy->path()), said);
  copy->remove();
  if (fine) return "";
  said.erase(std::remove(said.begin(), said.end(), '\r'), said.end());
  return said.substr(0, said.find_last_not_of("\n ") + 1);
}

//  A job submitted to a machine where the code is not installed is accepted
//  by the queue and fails there, with nothing said before the submit (#1422).
//  The program registered for this machine is therefore looked for on it.
//  Warn, never block: a site may provide the program another way (an ECCE_*
//  override in the machine's environment), and the user decides.
bool Launch::validateCodeProgram(void)
{
  if (p_cache == 0 || p_cache->reparse)
    return true;
  const string code = p_cache->codeName;
  const string machine = p_cache->machineName;
  if (code.empty() || machine.empty())
    return true;
  //  ECCE's own program travels with ECCE.
  const bool own = usesOwnProgram(p_taskjob, code);
  if (own && RefMachine::bundledCode(code, machine)) {
    const string w = ownProgramWarning(p_taskjob, code);
    if (!w.empty())
      p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
    return true;
  }

  //  A module puts the program on the machine only when the job script loads
  //  it, so there is nothing to look for now.
  string lcode;
  (void)StringConverter::toLower(code, lcode);
  const map<string,string> cfg = RefMachine::config(machine);
  if (cfg.find(lcode + "modules") != cfg.end())
    return true;

  RefMachine *rm = RefMachine::refLookup(machine);
  string path = rm == 0 ? string() :
      RefMachine::exePath(code, machine, rm->vendor(), rm->model());
  string where = "Tools > Register Machines, Codes tab.";
  string setting, program;
  if (own && RefMachine::ownProgramWhen(code, setting, program)) {
    //  Elsewhere it is looked for where gensub's job script does.
    const auto given = cfg.find(program);
    path = given != cfg.end() ? given->second
                              : string(Ecce::ecceHome()) + "/bin/" + program;
    where = "the line \"" + program + ": PATH\" of CONFIG." + machine + ".";
  }

  if (path.empty()) {
    //  The machine entry lists the code but names no program for it.
    const string w = code + " has no program registered for " + machine +
        ". The job will fail there unless the machine's own setup provides "
        "the program. Set its path in " + where;
    p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
    return true;
  }

  //  A .gbw-like guess file can depend on the program's major version.
  if (p_taskjob != 0 && p_taskjob->hasOrbitalGuess()) {
    const string v = OrbitalGuess::versionWarning(p_taskjob, path);
    if (!v.empty())
      p_launchWarning = p_launchWarning.empty() ? v : p_launchWarning + "\n" + v;
  }

  const string notChecked = "Could not look for " + code + " on " + machine + ".";
  if (p_connection == (RCommand*)0 || !p_connection->isOpen()) {
    p_infoMessage = notChecked;
    return true;
  }

  //  A Windows path (C:\G16W\g16.exe) is not a path to the sh that runs the
  //  job script; gensub translates it there, so it is left alone here.
  if (path.find('\\') != string::npos ||
      (path.size() > 1 && path[1] == ':'))
    return true;

  //  A path with no directory is a program name the machine's PATH resolves;
  //  the file is never run, only looked for, so a program of the same name
  //  elsewhere is not started.
  const string quoted = RCommand::quotePath(path);
  const string cmd =
      "p=" + quoted + "; "
      "case \"$p\" in */*) [ -x \"$p\" ] && echo ECCE-PROG-OK || "
      "echo ECCE-PROG-MISSING ;; "
      "*) command -v \"$p\" >/dev/null 2>&1 && echo ECCE-PROG-OK || "
      "echo ECCE-PROG-MISSING ;; esac";

  string output;
  if (!hostAnswer(cmd, "ECCE-PROG-OK", output)) {
    p_infoMessage = notChecked;
    return true;
  }
  if (output != "ECCE-PROG-MISSING") {
    if (output != "ECCE-PROG-OK") p_infoMessage = notChecked;
    return true;
  }

  const string w = code + " was not found at " + path + " on " + machine +
      ". The job will fail there unless the machine's own setup provides the "
      "program. Check the path in " + where;
  p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
  return true;
}

///////////////////////////////////////////////////////////////////////////////
//
// Description
//    Change the local working directory.
//    If the directory is illegal an error message is issued and
//    no changes are made.
//
///////////////////////////////////////////////////////////////////////////////
void Launch::changeWD(const string& workingDir)
{
  if (!p_localconn->cd(workingDir))
    ErrMsg().message("EE_FILE_ACCESS",EE_FATAL,WHERE,workingDir.c_str());
}

///////////////////////////////////////////////////////////////////////////////
// man
//
// Description
//    Create an eccejobstore.conf configuration file.
//    This routine will overwrite previous configurations.
//
// Implementation
//    Using the experiment information we set all parameters relevant to
//    an electronic structure calculation.
//    We also specify that eccejobstore should parse all properties
//    for the specified type of run.
//
///////////////////////////////////////////////////////////////////////////////
bool Launch::generateJobMonitoringFiles(void)
{
  bool ret = true;

  // eccejobstore.conf
  string configName = p_cache->directory;
  configName += "/eccejobstore.conf";

  ofstream storeConfigFile(configName.c_str(), ios::out | ios::binary);

  // used below
  const JCode* jcode = p_taskjob->application();

#if (!defined(INSTALL) && defined(DEBUG))
  cout << "launch: writing Config File \"eccejobstore.conf\"" << endl;
#endif
  if (!storeConfigFile)
    ErrMsg().message("EE_FILE_ACCESS", EE_FATAL, WHERE, "eccejobstore.conf");
  else {

    // construct date object with current date/time
    TDateTime date;
    storeConfigFile << "# eccejobstore configuration file, created "
                    << date.toString(TDateTime::AmericanLocale,
				     TDateTime::HMS24)
		    << endl << endl;
    storeConfigFile << "host: " << p_cache->machineName << endl;
    storeConfigFile << "calcURL: " << p_cache->calcURL << endl;
    storeConfigFile << "codeName: " << p_cache->appName << endl;
    storeConfigFile << "remoteDir: " << p_cache->remoteDir << endl;
    storeConfigFile << "remoteShell: " << p_cache->remoteShell << endl;
    storeConfigFile << "userName: " << p_cache->userName << endl;
    storeConfigFile << "importDir: " << p_cache->importDir << endl;
    if (p_cache->reparse)
      storeConfigFile << "reparse: yes" << endl;
    if (p_cache->mdStoreTrj == 1)
      storeConfigFile << "mdStoreTrj: archive" << endl;
    else if (p_cache->mdStoreTrj==2 && Ecce::ecceStoreTrajectories())
      storeConfigFile << "mdStoreTrj: server" << endl;
    else
      storeConfigFile << "mdStoreTrj: none" << endl;
    storeConfigFile << "rxnMetadynamicsTask: " <<
                       (p_isMetadynamicsTask? "yes": "no") << endl;

    // The deck's CP2K output sections are known here, where the deck is,
    // and carried to eccejobstore in the config it reads.  Gate on the code
    // name, not on deck text: only CP2K has these sections, so another
    // code's deck that mentions &PDOS keeps an unchanged copy-back (#720).
    if (strcasecmp(jcode->name().c_str(), "cp2k") == 0) {
      string input = p_inputFile.empty() ? (*p_options)["##input##"] : p_inputFile;
      ifstream deckFile((p_cache->directory + "/" + input).c_str());
      if (deckFile) {
        string deck, line;
        while (getline(deckFile, line))
          deck += line + "\n";
        string extra = cp2kCopyBackPatterns(deck);
        if (!extra.empty())
          storeConfigFile << "cp2kGetPatterns: " << extra << endl;
      }
    }

    storeConfigFile.close();
  }

  // eccejobmonitor.conf
  configName = p_cache->directory;
  configName += "/eccejobmonitor.conf";

  ofstream monitorConfigFile(configName.c_str(), ios::out | ios::binary);

#if (!defined(INSTALL) && defined(DEBUG))
  cout << "launch: writing Config File \"eccejobmonitor.conf\"" << endl;
#endif
  if (!monitorConfigFile)
    ErrMsg().message("EE_FILE_ACCESS", EE_FATAL, WHERE, "eccejobmonitor.conf");
  else {
    monitorConfigFile << "host " << p_cache->machineName << endl;

    if (p_cache->isMd) {
      monitorConfigFile << "systemName " << p_cache->mdSystemName << endl;
      monitorConfigFile << "calcName " << p_cache->mdCalcName << endl;
    } else {
      if (p_cache->importName != "") {
        // for an import the correct name is passed in to us
        monitorConfigFile << "calcName " << p_cache->importName << endl;
      } else {
        // for a live calculation, extract the name from the input file.
        // This only works for an NWChem calculation that has a start/restart
        // directive, but that may be the only time we have output files
        // based on the calculation name.  Fallback to stripping the ECCE
        // calculation name of any trailing dashes/numbers if all else fails.
        string calcName = "";
        string inputFilePath = p_cache->directory + "/" +
                               (*p_options)["##input##"];

        RCommand localconn("system");
        if (localconn.isOpen()) {
          string cmd = "grep -i \"^start \" ";
          cmd.append(RCommand::quotePath(inputFilePath));
          string oput;
          if (localconn.execout(cmd, oput)) {
            // Strip up to second token
            oput = oput.substr(oput.find_first_not_of(" \t",6));
            // Strip trailing whitespace and newlines
            oput = oput.substr(0, oput.find_last_not_of(" \t\n\r")+1 );
            if (oput != "")
              calcName = oput;
          } else {
            cmd = "grep -i \"^restart \" ";
            cmd.append(RCommand::quotePath(inputFilePath));
            if (localconn.execout(cmd, oput)) {
              // Strip up to second token
              oput = oput.substr(oput.find_first_not_of(" \t",8));
              // Strip trailing whitespace and newlines
              oput = oput.substr(0, oput.find_last_not_of(" \t\n\r")+1 );
              if (oput != "")
                calcName = oput;
            }
          }
        }

        if (calcName == "") {
          // need to strip off the unique extensions to the name added by ECCE
          // to get the proper "base" calculation name
          calcName = p_taskjob->getName();
          // assumes that the user does not use dashes in the name or else this
          // will not behave as desired
          string::size_type pos;
          if ((pos = calcName.find_first_of('-')) != string::npos) {
            calcName = calcName.substr(0, pos);
          }
        }

        monitorConfigFile << "calcName " << calcName << endl;
      }
    }

    monitorConfigFile << "ecceVersion " << Ecce::ecceVersion() << endl;

    if (p_cache->importDir != "") {
      monitorConfigFile << "monitoringMode post" << endl;
      monitorConfigFile << "importDir " << p_cache->importDir << endl;
      //  A File= entry may read the code's standard output by the name a run
      //  gives it; the monitor reads the imported output instead.
      const JCode* code = p_taskjob->application();
      string names;
      if (code != 0)
        for (const TypedFile& f : code->getCodeFiles(JCode::PRIMARY_OUTPUT))
          if (!f.name().empty()) names += " " + f.name();
      if (!names.empty())
        monitorConfigFile << "standardOutputNames" << names << endl;
    } else
      monitorConfigFile << "monitoringMode live" << endl;

    char* value;

    monitorConfigFile << "jobQ " << p_cache->mgr->name() << endl;

    //  The monitor reads the script for the scheduler's stderr file name.
    if (p_cache->mgr->name() != "Shell")
      monitorConfigFile << "submitScript " << p_cache->scriptName << endl;

    //  A local job with no scheduler is checked with ps and stat, so a short
    //  pause costs nothing and states arrive sooner.  Elsewhere every check
    //  is a scheduler query (squeue, qstat, ...) or runs on a shared login
    //  node, and the monitor's own 10 s stays.
    RefMachine* monMachine = RefMachine::refLookup(p_cache->machineName);
    if (monMachine != (RefMachine*)0 &&
        strcasecmp(p_cache->mgr->name().c_str(), "Shell") == 0 &&
        !RCommand::isRemote(monMachine->fullname(), p_cache->remoteShell,
                            p_cache->userName)) {
      static const char* const localPauses[] = {
        "timePauseFileExist", "timePauseJobExist", "timePauseReadLine",
        "timePauseReadLinePartial" };
      for (const char* p : localPauses)
        monitorConfigFile << p << " " << LOCAL_MONITOR_PAUSE << endl;
    }

    monitorConfigFile << "commType stdio" << endl;

    string parseFileName = (*p_options)["##parse##"];
    string outputFileName = (*p_options)["##output##"];
    EE_RT_ASSERT(!parseFileName.empty() && !outputFileName.empty(),
                 EE_FATAL, "No Parse/Output File Names!");

    substituteRealFileName(parseFileName);
    substituteRealFileName(outputFileName);

    monitorConfigFile << "jobOutputFile " << parseFileName << endl;
    monitorConfigFile << "jobOutputFile2 " << outputFileName << endl;

    string fragmentFileName = (*p_options)["##output_frag##"];
    substituteRealFileName(fragmentFileName);
    if (!fragmentFileName.empty()) {
      monitorConfigFile << "jobOutputFile3 " << fragmentFileName << endl;
    }
    string restartFileName = (*p_options)["##restart##"];
    substituteRealFileName(restartFileName);
    if (!restartFileName.empty()) {
      monitorConfigFile << "jobOutputFile4 " << restartFileName << endl;
    }
    string topologyFileName = (*p_options)["##topology##"];
    substituteRealFileName(topologyFileName);
    if (!topologyFileName.empty()) {
      monitorConfigFile << "jobOutputFile5 " << topologyFileName << endl;
    }
    string mdOutputFileName = (*p_options)["##md_output##"];
    substituteRealFileName(mdOutputFileName);
    if (!mdOutputFileName.empty()) {
      monitorConfigFile << "jobOutputFile6 " << mdOutputFileName << endl;
    }

    //  A code that keeps its auxiliary output (ORCA's .gbw) has the
    //  monitor send it with the run's other files at the end.
    //  One filesToTransfer line in all: the monitor keeps the last.
    string transfer;
    {
      string retain;
      const JCode* jc = p_taskjob->application();
      string aux = (*p_options)["##auxiliary##"];
      substituteRealFileName(aux);
      string only;
      if (jc != 0 && jc->get_string("RetainOutputFile", only) && !only.empty())
        transfer = only;
      else if (jc != 0 && !aux.empty() &&
          jc->get_string("RetainAuxiliaryOutput", retain) && retain == "yes")
        transfer = aux;
    }

    //  GROMACS mdrun leaves its binary results in the run directory; the
    //  monitor fetches them unless the task asked to leave them there.  The
    //  trajectory exists only when the task writes one.
    //  ecce_pp.top is the topology grompp resolved: what mdanalysis and
    //  ecce-gmxanalysis read on the client.  The .mdp decides as well as the
    //  model, since a task's .mdp may be the user's own (Inputs tab).
    //  Other codes name the one trajectory the same panels read (#1484).
    const JCode* mdCode = p_taskjob->application();
    MdAnalysisRun::Offer offer;
    const bool offered = mdCode != 0 && MdAnalysisRun::offer(mdCode->name(), offer);
    if (offered || (p_cache->isGromacs && !p_isPrepareTask)) {
      string gmx;
      const string windows = offered ? string() : windowResults(p_taskjob);
      if (offered) gmx = offer.trajectory;
      else if (!windows.empty()) gmx = windows;   // the trajectories stay there
      else if (!p_cache->mdLeaveTraj) {
        int xtc = 0, vel = 0;
        mdpOutputSteps(p_taskjob, xtc, vel);
        gmx = "ener.edr topol.tpr ecce_pp.top";
        if (p_cache->mdWriteTraj || xtc > 0) gmx = "traj.xtc " + gmx;
        if (vel > 0) gmx += " traj.trr";
        //  The umbrella-sampling step reads these from <calc>/Outputs.
        if (p_cache->mdPull) gmx += " pullx.xvg pullf.xvg";
      }
      if (!gmx.empty()) {
        transfer += (transfer.empty() ? "" : " ") + gmx;

        //  How large a single fetched file may be before the monitor leaves
        //  it on the machine (in MB); ECCE_GROMACS_FETCH_LIMIT overrides it.
        //  Only these trajectory files are capped: an orbital guess
        //  (.chk/.gbw/.movecs) must come back however large it is.
        long fetchLimit = 500;
        if ((value = getenv("ECCE_GROMACS_FETCH_LIMIT")) != NULL) {
          char* end = 0;
          long parsed = strtol(value, &end, 10);
          if (parsed > 0 && end != value && *end == '\0')
            fetchLimit = parsed;
        }
        monitorConfigFile << "fileSizeLimit " << fetchLimit << endl;
        if (offered)
          monitorConfigFile << "sizeLimitedFiles " << offer.trajectory << endl;
      }
    }
    if (!transfer.empty())
      monitorConfigFile << "filesToTransfer " << transfer << endl;

    monitorConfigFile << "parseTypes ALL" << endl;

    monitorConfigFile << "mdTask " <<
                         (p_cache->isMd? "yes": "no") << endl;
    monitorConfigFile << "mdPrepareTask " <<
                         (p_isPrepareTask? "yes": "no") << endl;
    monitorConfigFile << "mdBatchOutput " <<
                         (p_cache->mdBatchOutput? "yes": "no") << endl;
    monitorConfigFile << "mdPMFOutput " <<
                         (p_cache->mdPMFOutput? "yes": "no") << endl;

    string logModeJobMonitor = "rmifok";
    if ((value = getenv("ECCE_JOB_LOGMODE")) != NULL) {
      // parse value
      string modes = value;
      int it;
      if ((it = modes.find_first_of(',')) != string::npos) {
        logModeJobMonitor = modes.substr(it + 1, modes.length() - it - 1);
        if (logModeJobMonitor == "false")
          logModeJobMonitor = "no";
        else if (logModeJobMonitor == "true")
          logModeJobMonitor = "yes";

        // verify value
        if (!((logModeJobMonitor == "no") ||
              (logModeJobMonitor == "rmifok") ||
              (logModeJobMonitor == "yes")))
          // silently reset to default
          logModeJobMonitor = "rmifok";
      }
    }
    monitorConfigFile << "logMode " << logModeJobMonitor << endl;

    monitorConfigFile << "parseDescriptorFile "
                      << jcode->parseDescriptor() << endl;

    monitorConfigFile.close();
  }

  // .desc file
  // Staged from wherever the code's parser files are: a pack's, if installed.
  string sourceDescName = Ecce::codeFile(Ecce::CodeParsers, jcode->parseDescriptor());

  string targetDescName = p_cache->directory;
  targetDescName += "/" + jcode->parseDescriptor();

  ret = generateDescriptorFile(sourceDescName, targetDescName);

  return ret;
}

bool Launch::generateDescriptorFile(const string& source, const string& target)
{
  bool ret = false;

  char* discardScripts = getenv("ECCE_JOB_PARSE_IGNORE");

  if (discardScripts == NULL) {
    string cmd = "cp -f " + RCommand::quotePath(source) + " " + RCommand::quotePath(target);
    ret = p_localconn->exec(cmd);
    if (!ret)
      p_lastMessage = "Unable to copy parse descriptor file to staging area";
  } else {

    ifstream sourceDescFile(source.c_str());

    if (sourceDescFile) {
      ofstream targetDescFile(target.c_str(), ios::out | ios::binary);

      if (targetDescFile) {
        string line, lineup;
        string blockText;
        bool blockFlag = false;
        bool discardFlag = false;

        while (std::getline(sourceDescFile, line)) {
          const char* buf = line.c_str();
          // make an upper case copy for comparisons
          lineup = line;
          for (char& c : lineup)
            c = toupper(static_cast<unsigned char>(c));
          const char* bufup = lineup.c_str();

          if (!blockFlag && strstr(bufup,"[")!=NULL &&
                            strstr(bufup,"[END]")==NULL) {
            blockFlag = true;
            blockText = buf;
            blockText += "\n";
          } else if (blockFlag) {
            blockText += buf;
            blockText += "\n";

            if (strstr(bufup, "[END]") != NULL) {
              if (!discardFlag)
                targetDescFile << "\n" << blockText;

              blockFlag = false;
              discardFlag = false;
            } else if (strstr(bufup, "SCRIPT") != NULL) {
              const char* script = strchr(buf, '=');
              if (script != NULL) {
                script++;
                while (*script==' ' || *script=='\t')
                  script++;
              }

              if (script!=NULL && *script!='\0')
                discardFlag = strstr(discardScripts, script) != NULL;
            }
          }
        }

        targetDescFile.close();

      } else {
        ret = false;
        p_lastMessage = "Unable to open staged parse descriptor file";
      }

      sourceDescFile.close();

      ret = true;
    } else {
      ret = false;
      p_lastMessage = "Unable to open existing parse descriptor file";
    }
  }

  return ret;
}


///////////////////////////////////////////////////////////////////////////
// The task's auxiliary input files.  For a GROMACS task these are the
// include files (.itp, .ndx) its topology refers to; they are attached once,
// to any task of the study, and every later task needs them too, so the
// earlier tasks are searched as well and the nearest file of a name wins.
///////////////////////////////////////////////////////////////////////////
static bool isGromacsSourcePdb(const EcceURL& url)
{
  const string t = url.getFilePathTail();
  // .gmxmin: a MINFF Prepare's mineral; .gmxtgz: the start structures of one
  // windows job.  Likewise for that task only.
  return t.size() > 7 && (t.compare(t.size() - 7, 7, ".gmxpdb") == 0 ||
                          t.compare(t.size() - 7, 7, ".gmxtgz") == 0 ||
                          t.compare(t.size() - 7, 7, ".gmxmin") == 0);
}


bool Launch::hasGromacsSourcePdb() const
{
  vector<EcceURL> urls = p_taskjob->getDataFiles(JCode::AUXILIARY_INPUT);
  for (size_t i = 0; i < urls.size(); i++) {
    if (isGromacsSourcePdb(urls[i])) return true;
  }
  return false;
}


vector<EcceURL> Launch::auxInputUrls() const
{
  vector<EcceURL> urls = p_taskjob->getDataFiles(JCode::AUXILIARY_INPUT);

  if (p_taskjob->getApplicationType() == ResourceDescriptor::AT_GROMACS) {
    Session *session = p_taskjob->getSession();
    TaskJob *t = p_taskjob;
    while (session != 0 && t != 0) {
      t = dynamic_cast<TaskJob*>(t->getInputProvider(session));
      if (t == 0) break;
      vector<EcceURL> more = t->getDataFiles(JCode::AUXILIARY_INPUT);
      for (size_t i = 0; i < more.size(); i++) {
        // a Prepare's source PDB is for that Prepare only
        if (isGromacsSourcePdb(more[i])) continue;
        bool have = false;
        for (size_t j = 0; j < urls.size(); j++) {
          if (urls[j].getFilePathTail() == more[i].getFilePathTail())
            have = true;
        }
        if (!have) urls.push_back(more[i]);
      }
    }
  }
  return urls;
}


void Launch::substituteRealFileName(string& fileName)
{
  int pos;

  // For MD jobs, the SystemName can be used to parameterize file names
  if ((pos = fileName.find("##SystemName##")) != string::npos) {
    fileName.replace(pos, 14, p_cache->mdSystemName);
  }
  if ((pos = fileName.find("##CalcName##")) != string::npos) {
    fileName.replace(pos, 12, p_cache->mdCalcName);
  }
}


//  The account on the script's own directives is the one the job is charged
//  to; the launcher's field can be empty while the machine's CONFIG or queue
//  default supplies it.  Shared by the GUI launch and ecce-launch.  Only a
//  found account is stored, and no allocation query is made here.
void Launch::recordSubmitAccount(void)
{
  ifstream in((p_cache->directory + "/" + p_cache->scriptName).c_str());
  if (!in) return;
  string script((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const string account = SubmitHeaderCheck::submitAccount(script);
  if (account.empty()) return;
  Launchdata l = p_taskjob->launchdata();
  if (l.account == account) return;
  l.account = account;
  p_taskjob->launchdata(l);
}

bool Launch::generateJobSubmissionFile(void)
{
  bool ret = Launch::postProcessInput();
  if (ret) ret = Launch::instanceScript(*p_options);
  if (ret && !p_cache->reparse) recordSubmitAccount();

  return ret;
}


//////////////////////////////////////////////////////////////////////////////
//
//  Description
//    Transfer experiment setup files to remote machine.
//
////////////////////////////////////////////////////////////////////////////// 
bool Launch::moveFiles(void)
{
#if (!defined(INSTALL) && defined(DEBUG))
  cout << "Launch::moveFiles" << endl;
#endif

  bool ret;
  int restartIdx = 0;
  string restartFileName;
  int topologyIdx = 0;
  string topologyFileName;
  int pdbIdx = 0;
  string pdbFileName;
  string tmpInput = (*p_options)["##input##"];
  EE_RT_ASSERT(!tmpInput.empty(), EE_FATAL, "No Input File Name!");

  // Get system and calc name for md tasks, if MD 
  if ( (( p_cache->mdSystemName.empty() &&  p_cache->mdCalcName.empty()) &&
       (!p_cache->isMd) ) || 
       ((!p_cache->mdSystemName.empty() && !p_cache->mdCalcName.empty()) &&
       ( p_cache->isMd)) ) {

    // allocate array for all files to move
    vector<string> prvec = p_taskjob->getDataFileNames(JCode::PRIMARY_INPUT);
    vector<string> auxvec;
    {
      vector<EcceURL> auxurls = auxInputUrls();
      for (size_t a = 0; a < auxurls.size(); a++)
        auxvec.push_back(guessRunName(p_cache->codeName, tmpInput,
                                     auxurls[a].getFilePathTail()));
      // The index file gromacs.launchpp wrote from the task's groups is in
      // the local directory, not on the data server.
      if (p_cache->isGromacs) {
        ifstream groups((p_cache->directory + "/ecce_groups.ndx").c_str());
        if (groups.good()) auxvec.push_back("ecce_groups.ndx");
      }
      if (p_remoteCheck) {
        auxvec.push_back("ecce-check.sh");
        // What the launch script wrote for the check to work on.
        ifstream extra((p_cache->directory + "/ecce-check.in").c_str());
        if (extra.good()) auxvec.push_back("ecce-check.in");
      }
    }
    vector<string> invec;
    if (prvec.size() > 0) {
      invec.push_back(prvec[0]);
    }
    for (int i=0; i < auxvec.size(); i++) {
      invec.push_back(auxvec[i]);
    }

    int auxCount = invec.size();
    int incount = invec.size();

    // NWDirDyVTST/POLYRATE file30 File
    string fu30FilePath = "";
    Session *session = p_taskjob->getSession();
    // Condensed phase reaction metadynamics task chaining files
    vector<string> metaFiles;
    if (session != 0) {
      // Get the DirdyVTST task
      DavCalculation *calc =
        dynamic_cast<DavCalculation*>(p_taskjob->getInputProvider(session));
      if (calc != 0) {
        vector<string> fu30vec=calc->getDataFileNames(JCode::AUXILIARY_OUTPUT);
        if (fu30vec.size() > 0) {

          istream* is = calc->getDataFile(JCode::AUXILIARY_OUTPUT);
          if (is) {
            // string fu30File = fu30vec[0];
            // fu30FilePath = p_cache->directory + "/" + fu30File;
            // rename the file while making a local copy
            fu30FilePath = p_cache->directory + "/poly.fu30";
            ofstream ofs(fu30FilePath.c_str());

            if (ofs) {
              const bool whole = copyStoredFile(is, ofs, false);
              delete is;
              if (!whole) {
                p_lastMessage = incompleteCopy(fu30FilePath);
                return false;
              }
              incount++;
            } else
              fu30FilePath = "";
          }
        } else if (p_isMetadynamicsTask) {
          vector<string> allFiles = calc->getAllFileNames();
          string metaFileName, metaFilePath;
          SFile *local;
          for (int it=0; it<allFiles.size(); it++) {
            metaFileName = allFiles[it];
            metaFilePath = "";
            // files where the base name uses the task name need to be renamed
            // for the chained calculation to restart correctly
            if (STLUtil::endsWith(metaFileName, ".db")) {
              metaFilePath = p_cache->directory + "/" + p_taskjob->getName() +
                             ".db";
            } else if (STLUtil::endsWith(metaFileName, ".movecs")) {
              metaFilePath = p_cache->directory + "/" + p_taskjob->getName() +
                             ".movecs";
            } else if (STLUtil::endsWith(metaFileName, ".vmovecs")) {
              metaFilePath = p_cache->directory + "/" + p_taskjob->getName() +
                             ".vmovecs";
            } else if (STLUtil::endsWith(metaFileName, ".vpp") ||
                       STLUtil::endsWith(metaFileName, ".psp") ||
                       metaFileName=="meta.dat" ) {
              metaFilePath = p_cache->directory + "/" + metaFileName;
            }

            if (metaFilePath != "") {
              local = new SFile(metaFilePath);
              if (!local->exists()) {
                local = calc->getAnyFile(metaFileName, local);
                incount++;
                metaFiles.push_back(metaFilePath);
              }
              delete local;
            }
          } /* for */
        }
      }
    }

    // Restart File
    if (p_cache->isMd && p_restartProvider!=0) {
      vector<string> restartFile = p_restartProvider->getDataFileNames(
                                                      JCode::RESTART_OUTPUT);
      if (restartFile.size() > 0) { 
        //restartFileName = restartFile[0];
        restartFileName = stagedRestartName(p_cache);
        incount++;
        restartIdx = incount - 1;
      }
    } else if (p_cache->isMd && !p_isPrepareTask && !hasGromacsRunTpr(p_taskjob)) {
      p_lastMessage = p_cache->isGromacs ?
        "No starting structure (.gro) is attached to this task or an "
        "earlier one in the study." :
        "Unable to find restart file from previous MD Study task";
      return false;
    }

    // Topology File
    if (p_cache->isMd && p_topologyProvider!=0) {
      vector<string> topologyFile = p_topologyProvider->getDataFileNames(
                                                        JCode::TOPOLOGY_OUTPUT);
      if (topologyFile.size() > 0) { 
        //topologyFileName = topologyFile[0];
        topologyFileName = stagedTopologyName(p_cache);
        incount++;
        topologyIdx = incount -1;
      }
    } else if (p_cache->isMd && !p_isPrepareTask && !hasGromacsRunTpr(p_taskjob)) {
      p_lastMessage = p_cache->isGromacs ?
        "No topology (.top) is attached to this task or an earlier one in "
        "the study." :
        "Unable to find topology file from previous MD Study task";
      return false;
    }

    // PDB File
    // (a GROMACS Prepare that starts from an attached .gmxpdb writes none)
    if (p_cache->isMd && p_isPrepareTask) {
      pdbFileName = p_cache->mdSystemName + ".pdb";
      if (!p_cache->isGromacs ||
          ifstream((p_cache->directory + "/" + pdbFileName).c_str()).good()) {
        incount++;
        pdbIdx = incount -1;
      }
    }

    char** fromFiles = (char**)malloc((incount+7) * sizeof(char*));
    fromFiles[incount+5] = NULL;
    fromFiles[incount+6] = NULL;

    // primary input file
    string inputFileName = tmpInput;
    string inputFilePath = p_cache->directory + "/" + inputFileName;
    int inc = 0;
    fromFiles[inc++] = (char*)inputFilePath.c_str();

    if (fu30FilePath != "") {
      fromFiles[inc++] = (char*)fu30FilePath.c_str();
    }

    // Condensed phase reaction metadynamics task chaining files
    int in;
    for (in=0; in<metaFiles.size(); in++)
      fromFiles[inc++] = (char*)metaFiles[in].c_str();

    // auxiliary basis set files (Amica)
    // first file in vector is the primary input file -- skip that
    vector<string> bases;
    string basis;
    for (in=1; in<auxCount; in++) {
      basis = p_cache->directory;
      basis += "/" + invec[in];
      bases.push_back(basis);
    }
    for (in=0; in<bases.size(); in++)
      fromFiles[inc++] = (char*)bases[in].c_str();

    // Restart, Topology, and PDB Files - if any
    string restartFilePath = p_cache->directory + "/" + restartFileName;
    if (restartIdx > 0) {
      fromFiles[restartIdx] = (char*)restartFilePath.c_str();
    }

    string topologyFilePath = p_cache->directory + "/" + topologyFileName;
    if (topologyIdx > 0) {
      fromFiles[topologyIdx] = (char*)topologyFilePath.c_str();
    }

    string pdbFilePath = p_cache->directory + "/" + pdbFileName;
    if (pdbIdx > 0) {
      fromFiles[pdbIdx] = (char*)pdbFilePath.c_str();
    }

    string submit = p_cache->directory + "/";
    submit += p_cache->scriptName;
    fromFiles[incount] = (char*)submit.c_str();

    string config = p_cache->directory + "/eccejobmonitor.conf";
    fromFiles[incount+1] = (char*)config.c_str();

    const JCode* jcode = p_taskjob->application();
    string desc = p_cache->directory;
    desc += "/" + jcode->parseDescriptor();
    fromFiles[incount+2] = (char*)desc.c_str();

    string monitor = Ecce::ecceHome();
    monitor += "/scripts/eccejobmonitor";
    fromFiles[incount+3] = (char*)monitor.c_str();

    // The Perl twin goes too: a compute host without python3 3.6 runs it
    // (JobStore's initMon chooses).
    string monitorPl = monitor + ".pl";
    fromFiles[incount+4] = (char*)monitorPl.c_str();

    // The finished umbrella windows this calculation holds: the job need not
    // compute them again.  Sent without any too, over the list of a run before.
    string windowsHeld = p_cache->directory + "/ecce-windows.have";
    if (!windowResults(p_taskjob).empty()) {
      ofstream have(windowsHeld.c_str(), ios::out | ios::trunc | ios::binary);
      have << "# finished windows that ECCE holds: number and input\n";
      for (const string& line : UmbrellaWindows::held(p_taskjob))
        have << line << "\n";
      have.close();
      fromFiles[incount+5] = (char*)windowsHeld.c_str();
    }

    string password = (*p_options)["##password1##"];
    string toFile = p_cache->remoteDir;

    string errMessage = "";
    if (p_cache->remoteShell.find("shellcp")==string::npos &&
        !p_cache->frontendFlag) {
      vector<string> fs;
      for (int n = 0; fromFiles[n] != NULL; n++) fs.push_back(fromFiles[n]);
      ret = putOnLogin(p_connection, fs, toFile) ||
            RCommand::put(errMessage, p_cache->fullMachineName,
                          p_cache->remoteShell, p_cache->userName,
                          password, (const char**)fromFiles, toFile);
    } else {
      ret = p_connection->shellput((const char**)fromFiles, toFile);
    }

    if (ret) {
      // make files writable so they can be copied over
#if (!defined(INSTALL) && defined(DEBUG))
      cout << "launch: Executing cd " << p_cache->remoteDir << endl;
#endif
      ret = enterRunDir();
      if (!ret) {
        p_lastMessage = "Unable to 'cd' to run directory";
#if (!defined(INSTALL) && defined(DEBUG))
        cout << "launch: Aborting After \"cd\" Attempt!" << endl;
#endif
      } else {
        (void)p_connection->exec(
              "chmod u+w eccejobmonitor eccejobmonitor.pl eccejobmonitor.conf *.desc submit__*");
        writeRunFolderCopy();
      } 
    } else {
      if (!p_cache->frontendFlag) 
        p_lastMessage = errMessage.c_str();
      else
        p_lastMessage = p_connection->commError();
    }

    free(fromFiles);
  }
  else {
    ret = false;
    p_lastMessage = "Could not determine MD System and Calc names";
  }

  return ret;
}


// The run folder becomes a marked copy of the calculation (#1083) so any
// ECCE browsing the host can open it.  Only over a remote login: a local
// run folder can lie inside the calculation itself.  A failure only warns.
void Launch::writeRunFolderCopy(void)
{
  if (p_cache->remoteShell.find("shellcp") != string::npos ||
      p_cache->frontendFlag || !RunFolderCopy::applies(p_cache->calcURL))
    return;
  vector<string> keep;
  keep.push_back("Parameters");
  keep.push_back("Inputs");
  string err;
  const string root = RunFolderCopy::stage(p_cache->calcURL,
      p_cache->directory + "/.ecce-runcopy", keep, RCommand::whereami(),
      ResourceUtils::stateToString(ResourceDescriptor::STATE_SUBMITTED), err);
  bool ok = !root.empty();
  const string password = (*p_options)["##password1##"];
  vector<RunFolderCopy::Batch> bs;
  if (ok) bs = RunFolderCopy::batches(root);
  for (size_t i = 0; ok && i < bs.size(); i++) {
    if (bs[i].files.empty() && bs[i].dir.empty()) continue;
    const string to = p_cache->remoteDir +
                      (bs[i].dir.empty() ? string("") : "/" + bs[i].dir);
    if (!bs[i].dir.empty())   // the connection is in the run folder
      (void)p_connection->exec("mkdir -p " + RCommand::quotePath(bs[i].dir));
    if (bs[i].files.empty()) continue;
    ok = putOnLogin(p_connection, bs[i].files, to) ||
         RCommand::put(err, p_cache->fullMachineName, p_cache->remoteShell,
                       p_cache->userName, password, bs[i].files, to);
  }
  std::error_code ec;
  ecce::fs::remove_all(p_cache->directory + "/.ecce-runcopy", ec);
  if (!ok) {
    if (!p_launchWarning.empty()) p_launchWarning += "\n\n";
    p_launchWarning += "The run folder on " + p_cache->machineName +
                       " was not made a copy of the calculation: " + err;
  }
}


bool Launch::runFolderHolds(const vector<string>& names, bool active, bool& none)
{
  none = false;
  const string where = p_cache->remoteDir + " on " + p_cache->machineName;
  if (!p_connection->directory(p_cache->remoteDir)) {
    p_lastMessage = "The run folder " + where + " is not there or cannot be "
                    "read. The results stored in ECCE were kept.";
    return false;
  }
  // The job store wrote the id there.
  const string mark = RCommand::quotePath(p_cache->remoteDir + "/.ecce.job");
  if (!p_cache->jobId.empty() &&
      !p_connection->exec("grep -qxF -e " +
                          RCommand::quotePath(p_cache->jobId) + " " + mark)) {
    if (p_connection->exec("test -s " + mark)) {
      p_lastMessage = "The run folder " + where + " now holds the files of "
                      "another job than " + p_cache->jobId +
                      ". The results stored in ECCE were kept.";
      return false;
    }
    p_launchWarning = "The run folder has no note of the job it was used for "
                      "last, so ECCE can't tell whether its files are this "
                      "job's";
  }
  for (size_t i = 0; i < names.size(); i++) {
    const string path = p_cache->remoteDir + "/" + names[i];
    if (p_connection->exec(names[i].find('?') == string::npos
                               ? "test -s " + RCommand::quotePath(path)
                               : "\\ls -d -- " + RCommand::quoteGlob(path)))
      return true;
  }
  if (names.empty()) return true;
  none = true;
  if (active) return true;
  p_lastMessage = "The run folder " + where + " no longer has " + names[0] +
                  ". The results stored in ECCE were kept.";
  return false;
}


//////////////////////////////////////////////////////////////////////////////
//
//  Description
//    Transfer job monitoring setup files to remote machine.
//
////////////////////////////////////////////////////////////////////////////// 
bool Launch::moveJobMonitoringFiles(void)
{
#if (!defined(INSTALL) && defined(DEBUG))
  cout << "Launch::moveJobMonitoringFiles" << endl;
#endif

  bool ret = p_connection->directory(p_cache->remoteDir);
  if (!ret)
    p_lastMessage = "The remote directory " + p_cache->remoteDir +
                    " on " + p_cache->machineName + " does not exist.  "
                    "Cannot start job monitoring.";
  else {
    string cmd = "rm -f " + RCommand::quotePath(p_cache->remoteDir) + "/*.desc";
    (void)p_connection->exec(cmd);

    string config = p_cache->directory + "/eccejobmonitor.conf";
    const JCode* jcode = p_taskjob->application();
    string desc = p_cache->directory;
    desc += "/" + jcode->parseDescriptor();

    string monitor = Ecce::ecceHome();
    monitor += "/scripts/eccejobmonitor";

    string password = (*p_options)["##password1##"];

    string errMessage = "";
    if (p_cache->remoteShell.find("shellcp")==string::npos &&
        !p_cache->frontendFlag) {
      vector<string> fs;
      fs.push_back(config);
      fs.push_back(desc);
      fs.push_back(monitor);
      const string monitorPl = monitor + ".pl";
      fs.push_back(monitorPl);
      ret = putOnLogin(p_connection, fs, p_cache->remoteDir) ||
            RCommand::put(errMessage, p_cache->fullMachineName,
                          p_cache->remoteShell, p_cache->userName,
                          password, 5, (char*)config.c_str(),
                          (char*)desc.c_str(), (char*)monitor.c_str(),
                          (char*)monitorPl.c_str(),
                          (char*)p_cache->remoteDir.c_str());
    } else {
      const string monitorPl = monitor + ".pl";
      const char *fromFiles[5];
      fromFiles[0] = (char*)config.c_str();
      fromFiles[1] = (char*)desc.c_str();
      fromFiles[2] = (char*)monitor.c_str();
      fromFiles[3] = (char*)monitorPl.c_str();
      fromFiles[4] = NULL;
      ret = p_connection->shellput(fromFiles, p_cache->remoteDir);
    }

    if (ret) {
      // make files writable so they can be copied over
#if (!defined(INSTALL) && defined(DEBUG))
      cout << "launch: Executing cd " << p_cache->remoteDir << endl;
#endif
      ret = enterRunDir();
      if (!ret) {
        p_lastMessage = "Unable to 'cd' to run directory";
#if (!defined(INSTALL) && defined(DEBUG))
        cout << "launch: Aborting After \"cd\" Attempt!" << endl;
#endif
      } else {
        (void)p_connection->exec(
                    "chmod u+w eccejobmonitor eccejobmonitor.pl eccejobmonitor.conf *.desc");
      }
    } else
      p_lastMessage = errMessage;
  }

  return ret;
}


//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    The main routine for launching a remote calculation.
//    This cannot be called from within a transaction.
//
////////////////////////////////////////////////////////////////////////////// 
bool Launch::doLaunch(void)
{
  bool ret = true;

  // First move to the run directory because that is where we want
  // to submit from.
#if (!defined(INSTALL) && defined(DEBUG))
  cout << "launch: Executing cd " << p_cache->remoteDir << endl;
#endif
  ret = enterRunDir();
  if (!ret) {
     p_lastMessage = "Unable to 'cd' to run directory";
#if (!defined(INSTALL) && defined(DEBUG))
     cout << "launch: Aborting After \"cd\" Attempt!" << endl;
#endif
  } else {
    {
      const string script = RCommand::quotePath(p_cache->scriptName);
      ret = p_connection->exec("[ -x " + script + " ] || chmod u+x " + script);
      if (!ret) {
        p_lastMessage = "Unable to 'chmod u+x' " + p_cache->scriptName;
#if (!defined(INSTALL) && defined(DEBUG))
        cout << "launch: Aborting After \"chmod u+x\" Attempt!" << endl;
#endif
      }
    }

    if (ret) {
      // Warning:  the return status from the submission command that
      // follows only indicates that it was possible to run the command.
      // It does not indicate whether the job was successfully submitted.
      // It is also the responsibility of the developer to insure that
      // any command that is executed to invoke the job submission does
      // set the $status variable appropriately.

      // Check if this machine requires users to submit the job
      RefMachine* refMachine = RefMachine::refLookup(p_cache->machineName);
      if (refMachine != (RefMachine*)0 && refMachine->userSubmit()) {
        // Prompt the user for the job id
        //  Resolved against $ECCE_HOME/bin: the apps no longer run with
        //  their working directory set to bin, so the bare "./msgdialog"
        //  this used to be found nothing and the prompt never appeared
        //  (#134).
        const char* title = "Enter Job ID";
        const char* text = "After submitting the job, enter the job ID that was returned:";
        string jobOut;
        string jobId;

        ret = false;
        bool promptAnswered = false;
        if (inputPrompt) {
          // A remote worker has no desktop msgdialog. Keep the prompt on the
          // authenticated control session until the ID is durable below.
          promptAnswered = inputPrompt(text, true, jobId);
        } else if (RCommand::runDialog("msgdialog", {"prompt", title, text},
                                       jobOut) >= 0) {
          jobId = jobOut.substr(0, jobOut.find('\n'));
          promptAnswered = true;
        }
        if (promptAnswered && !jobId.empty() && jobId[jobId.size()-1] == '\r')
          jobId.erase(jobId.size()-1);
        // handle job id dialog cancel button
        if (promptAnswered && !jobId.empty()) {
          // update Jobdata structure with the id given by the user
          p_cache->jobId = jobId;

          p_infoMessage = "Job id is " + p_cache->jobId;

          Jobdata jobdata = p_taskjob->jobdata();
          jobdata.jobid = p_cache->jobId;
          p_taskjob->jobdata(jobdata);

          ret = true;
        }
        if (!ret) {
          p_lastMessage = "Job id must be entered.";
        }
      } else {
        ret = launchNormal();
      }

      if (ret)
        ret = startJobStore("");
    }
  }

  return ret;
}

bool Launch::remoteSubmit(void)
{
  EcceURL dataServer(p_cache->calcURL);
  p_controlConnection = new RCommand(dataServer.getHost(), "ssh", "bash",
      "", "", "", "", "", "", "", 0, false);
  if (!p_controlConnection->isOpen()) {
    p_lastMessage = "Unable to open the data-server SSH control session: " +
                    p_controlConnection->commError();
    return false;
  }
  if (!p_controlConnection->startStream("/usr/bin/eccejobcontrol", true)) {
    p_lastMessage = p_controlConnection->commError();
    return false;
  }

  string frame, parseError;
  if (!readRemoteFrame(p_controlConnection->streamFd(), frame)) {
    p_lastMessage = "The data-server control command did not start";
    return false;
  }
  MiniJson hello;
  if (!MiniJson::parse(frame, hello, parseError) ||
      hello.get("type").str() != "hello" ||
      (hello.get("version").str() != "1" &&
       hello.get("version").str() != "2")) {
    p_lastMessage = "The data server does not support remote job submission";
    return false;
  }

  const bool sendMachineProfile = hello.get("version").str() == "2";
  string machineProfile;
  if (sendMachineProfile) {
    MachineProfile profile;
    string error;
    if (!profile.capture(p_cache->machineName, error)) {
      p_lastMessage = error.empty() ?
        "Unable to capture the selected machine profile" : error;
      return false;
    }
    machineProfile = profile.encode();
    if (machineProfile.empty() ||
        machineProfile.size() > REMOTE_JOB_FRAME_MAX) {
      p_lastMessage = "The selected machine profile is too large to send";
      return false;
    }
  }

  const string requestId = remoteRequestId();
  const string request = string("{\"version\":") +
    (sendMachineProfile ? "2" : "1") + ",\"request_id\":" +
    jsonQuote(requestId) + ",\"calculation_url\":" +
    jsonQuote(p_cache->calcURL) +
    (sendMachineProfile ? ",\"machine_profile\":true}" : "}");
  if (!sendRemoteFrame(p_controlConnection, request) ||
      (sendMachineProfile &&
       !sendRemoteFrame(p_controlConnection, machineProfile))) {
    p_lastMessage = "Unable to send the remote launch request";
    return false;
  }

  string credentials;
  if (authDataForUrl) credentials = authDataForUrl(p_cache->calcURL);
  else credentials = AuthCache::getCache().pipeDataFor(
                           vector<string>(1, p_cache->calcURL));
  if (credentials.empty() || credentials.size() > REMOTE_JOB_FRAME_MAX ||
      !sendRemoteFrame(p_controlConnection, credentials)) {
    std::fill(credentials.begin(), credentials.end(), '\0');
    p_lastMessage = "Unable to hand off the data-server credentials";
    return false;
  }
  std::fill(credentials.begin(), credentials.end(), '\0');

  while (readRemoteFrame(p_controlConnection->streamFd(), frame)) {
    MiniJson message;
    if (!MiniJson::parse(frame, message, parseError) ||
        message.type() != MiniJson::Object) {
      p_lastMessage = "The data server returned an invalid control frame";
      return false;
    }
    const string type = message.get("type").str();
    if (type == "progress") {
      p_infoMessage = message.get("text").str();
    } else if (type == "prompt") {
      if (!answerRemotePrompt(p_controlConnection, message)) {
        p_lastMessage = "Remote submission stopped before authentication or "
                        "confirmation was completed";
        return false;
      }
    } else if (type == "result") {
      const string state = message.get("state").str();
      const string detail = message.get("detail").str();
      if (state != "scheduler-id-recorded") {
        p_lastMessage = detail.empty() ?
          "The data server could not confirm a scheduler job ID" : detail;
        return false;
      }
      Jobdata jobdata = p_taskjob->jobdata();
      jobdata.jobid = detail;
      p_taskjob->jobdata(jobdata);
      if (message.get("state_code").type() == MiniJson::Number)
        p_taskjob->setState((ResourceDescriptor::RUNSTATE)
          atoi(message.get("state_code").str().c_str()));
      p_infoMessage = "Job id is " + detail +
                      "; the data-server worker is monitoring it";
      const string warning = message.get("warning").str();
      if (!warning.empty()) {
        p_infoMessage = "Job id is " + detail +
                        "; monitoring needs attention: " + warning;
      }
      p_controlConnection->stopStream();
      return true;
    } else {
      p_lastMessage = "The data server returned an unknown control event";
      return false;
    }
  }
  const string ended = "The data-server control session ended before it "
                       "confirmed the scheduler job ID";
  string recovery;
  bool handled = false;
  if (resumeRemote(p_taskjob, recovery, authDataForUrl, handled)) {
    p_lastMessage.clear();
    p_infoMessage = recovery.empty() ?
      "Job submission was accepted; monitoring resumed" : recovery;
    return true;
  }
  p_lastMessage = ended;
  if (handled && !recovery.empty()) p_lastMessage += ". " + recovery;
  return false;
}

bool Launch::resumeRemote(TaskJob* task, string& message,
    const std::function<string(const string&)>& authData, bool& handled)
{
  handled = false;
  if (!task) {
    message = "No calculation is available to reconnect";
    return false;
  }
  const string calcUrl = task->getURL().toString();
  EcceURL dataServer(calcUrl);
  RCommand connection(dataServer.getHost(), "ssh", "bash",
      "", "", "", "", "", "", "", 0, false);
  if (!connection.isOpen()) {
    message = "Unable to open the data-server SSH control session: " +
              connection.commError();
    handled = true;
    return false;
  }
  if (!connection.startStream("/usr/bin/eccejobcontrol", true)) {
    message = connection.commError();
    handled = true;
    return false;
  }

  string frame, parseError;
  if (!readRemoteFrame(connection.streamFd(), frame)) {
    message = "The data-server control command did not start";
    handled = true;
    return false;
  }
  MiniJson hello;
  if (!MiniJson::parse(frame, hello, parseError) ||
      hello.get("type").str() != "hello" ||
      (hello.get("version").str() != "1" &&
       hello.get("version").str() != "2")) {
    message = "The data server does not support remote job recovery";
    handled = true;
    return false;
  }

  const string requestId = remoteRequestId();
  const string request = "{\"version\":1,\"request_id\":" +
    jsonQuote(requestId) + ",\"calculation_url\":" + jsonQuote(calcUrl) +
    ",\"action\":\"resume\"}";
  if (!sendRemoteFrame(&connection, request)) {
    message = "Unable to send the remote monitor recovery request";
    handled = true;
    return false;
  }
  string credentials = authData ? authData(calcUrl) :
    AuthCache::getCache().pipeDataFor(vector<string>(1, calcUrl));
  if (credentials.empty() || credentials.size() > REMOTE_JOB_FRAME_MAX ||
      !sendRemoteFrame(&connection, credentials)) {
    std::fill(credentials.begin(), credentials.end(), '\0');
    message = "Unable to hand off the data-server credentials";
    handled = true;
    return false;
  }
  std::fill(credentials.begin(), credentials.end(), '\0');

  while (readRemoteFrame(connection.streamFd(), frame)) {
    MiniJson response;
    if (!MiniJson::parse(frame, response, parseError) ||
        response.type() != MiniJson::Object) {
      message = "The data server returned an invalid control frame";
      handled = true;
      return false;
    }
    const string type = response.get("type").str();
    if (type == "progress") {
      continue;
    } else if (type == "prompt") {
      if (!answerRemotePrompt(&connection, response)) {
        message = "Remote monitor recovery stopped before authentication "
                  "was completed";
        handled = true;
        return false;
      }
    } else if (type == "result") {
      const string state = response.get("state").str();
      const string detail = response.get("detail").str();
      if (state == "not-found") {
        handled = false;
        return false;
      }
      handled = true;
      if (state != "scheduler-id-recorded") {
        message = detail.empty() ?
          "The data server could not resume the job monitor" : detail;
        return false;
      }
      Jobdata job = task->jobdata();
      job.jobid = detail;
      task->jobdata(job);
      if (response.get("state_code").type() == MiniJson::Number)
        task->setState((ResourceDescriptor::RUNSTATE)
          atoi(response.get("state_code").str().c_str()));
      message = "Monitoring reconnected to job " + detail +
                " on the data server";
      const string warning = response.get("warning").str();
      if (!warning.empty()) message += "; monitoring needs attention: " + warning;
      connection.stopStream();
      return true;
    } else {
      message = "The data server returned an unknown control event";
      handled = true;
      return false;
    }
  }
  message = "The data-server control session ended before it confirmed "
            "monitor recovery";
  handled = true;
  return false;
}

// Written by the submit's own session just before the submit: the jobs of this
// name that the queue had already.
static const string queuedBefore = ".ecce.queued";

// Lists the jobs of this calculation's name as "number directory"; empty when
// the queue system can't be asked by name.
string Launch::queueByNameCommand(void) const
{
  string command = p_cache->mgr->queryJobNameCommand();
  const string tag = "##name##";
  const string q = RCommand::quotePath(submitPrefix + p_taskjob->getName());
  for (string::size_type pos = command.find(tag); pos != string::npos;
       pos = command.find(tag, pos + q.size()))
    command.replace(pos, tag.size(), q);
  return command;
}

// What the run directory and the queue say about a job, asked in one session.
// `command` is queueByNameCommand(); empty: the run directory only.  `word`
// marks the list this submit made of the jobs that were there before it.
Launch::QueueLook Launch::lookForJob(const string& command, const string& word)
{
  QueueLook look;
  // The queue lists the full path; the run directory may be given as ~/... or
  // lead through a link.  The shell there knows what it is called.
  const string dirTag = "ECCE-DIR ", ranTag = "ECCE-RAN ";
  const string begin = "ECCE-QUEUE", end = "ECCE-QUEUE-END ";
  string script = "echo \"" + dirTag + "$(pwd)\"\necho \"" + dirTag + "$(pwd -P)\"\n";
  const string before = "ECCE-BEFORE", name = submitPrefix + p_taskjob->getName();
  const string nameTag = "ECCE-NAME ";
  if (!command.empty()) {
    script += "echo " + before + "\ncat " + queuedBefore + " 2>/dev/null\n";
    script += "echo " + begin + "\n" + command + "\necho \"" + end + "$?\"\n";
    // A site's or a user's own line can name the job otherwise.
    script += "grep -E '^#[A-Z]+[[:space:]]+(.*[[:space:]])?(-J|--job-name)' " +
              RCommand::quotePath(p_cache->scriptName) + " 2>/dev/null | grep -vF -e " +
              RCommand::quotePath(name) + " | sed 's/^/" + nameTag + "/'\n";
  }
  // Files of an earlier run were cleared before the submit.  After the queue,
  // so that a job that ends in between is seen by one of the two.
  string files[] = {".ecce.status", (*p_options)["##output##"], (*p_options)["##parse##"]};
  for (string& f : files) {
    substituteRealFileName(f);
    if (f.empty()) continue;
    const string q = RCommand::quotePath(f);
    script += "[ ! -e " + q + " ] || echo " + ranTag + q + "\n";
  }
  script += "echo ECCE-DONE";

  string output;
  const bool answered = p_connection->execout(script, output, "", 30);
  auto bare = [](string d) {
    while (d.size() > 1 && d[d.size()-1] == '/') d.resize(d.size()-1);
    return d;
  };
  set<string> dirs;
  dirs.insert(bare(p_cache->remoteDir));

  // The form of the job numbers is the queue system's own; the rest keeps a
  // word of a message out where that form is "anything".
  EcceRegexp form(p_cache->mgr->jobIdParseExpression());
  const bool anyForm = p_cache->mgr->jobIdParseExpression().empty();
  auto isId = [&](const string& id) {
    int at = 0, length = 0;
    return isdigit((unsigned char)id[0]) &&
           id.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz"
                                "ABCDEFGHIJKLMNOPQRSTUVWXYZ._[]") == string::npos &&
           (anyForm || form.match(id, at, length) == id);
  };

  // An array job is listed as 12_[1-9] first and as 12_1 later.
  auto number = [](const string& id) { return id.substr(0, id.find_first_not_of("0123456789")); };
  set<string> had;
  // The calculation's number is that of its last run until a submit answers.
  if (!number(p_cache->jobId).empty()) had.insert(number(p_cache->jobId));
  bool inBefore = false, mine = false, named = false;
  bool inQueue = false, ended = false, done = false;
  string::size_type start = 0;
  while (start < output.size()) {
    string::size_type stop = output.find_first_of("\r\n", start);
    if (stop == string::npos) stop = output.size();
    string line = output.substr(start, stop - start);
    start = stop + 1;
    if (line == begin) {
      inBefore = false;
      inQueue = true;
    } else if (line == before) inBefore = true;
    else if (inBefore) {
      if (!word.empty() && line == word) mine = look.askedBefore = true;
      if (!mine) continue;   // the list of another submit
      if (line.compare(0, end.size(), end) == 0)
        // One queue system answers with an error when it has no such job; an
        // answer that knows the name is an answer all the same.
        look.knowsBefore = line == end + "0" || named;
      else {
        named = named || line.find(name) != string::npos;
        STLUtil::stripLeadingAndTrailingWhiteSpace(line);
        if (!number(line).empty()) had.insert(number(line));
      }
    } else if (line.compare(0, end.size(), end) == 0) {
      inQueue = false;
      ended = line == end + "0";
    } else if (inQueue) {
      STLUtil::stripLeadingAndTrailingWhiteSpace(line);
      if (line.empty()) continue;
      const string::size_type sp = line.find_first_of(" \t");
      const string id = line.substr(0, sp);
      string where = sp == string::npos ? "" : line.substr(sp);
      STLUtil::stripLeadingAndTrailingWhiteSpace(where);
      const bool known = had.count(number(id));
      if (!(known || isId(id)) || where.empty() || where[0] != '/') {
        if (look.unread.empty()) look.unread = line.substr(0, 200);
      } else if (!dirs.count(bare(where))) {
        // Another calculation's, or this one's under another view of the path.
        if (look.elsewhere.empty() || !known)
          look.elsewhere = "job " + id + " of this name is in the queue, but for " + where;
      } else if (known) look.older = id;
      else look.ids.push_back(id);
    } else if (line.compare(0, nameTag.size(), nameTag) == 0)
      look.otherName = line.substr(nameTag.size(), 200);
    else if (line.compare(0, dirTag.size(), dirTag) == 0)
      dirs.insert(bare(line.substr(dirTag.size())));
    else if (line.compare(0, ranTag.size(), ranTag) == 0) {
      if (look.ran.empty()) look.ran = line.substr(ranTag.size());
    } else if (line == "ECCE-DONE") done = true;
  }
  look.complete = answered && ended && done;
  return look;
}

// A submit that gave no answer may still have queued the job.  Look for it
// by name (job names are not unique, so the run directory must match too).
// True when exactly one job was found and its id is stored.  That it is not
// there is believed only of two complete answers some seconds apart: a queue
// can take a moment to list a new job.  Any job of that name that is not surely
// the new one leaves it unclear.
bool Launch::findQueuedJob(const string& word)
{
  const string name = submitPrefix + p_taskjob->getName();
  const string command = queueByNameCommand();
  const bool canAsk = !command.empty();

  string seen = canAsk ? "" : p_cache->mgr->name() + " can't be asked for a job by its name";
  string ran;
  int empty = 0;
  for (int n = 0; n < (canAsk ? 2 : 1); n++) {
    if (n) std::this_thread::sleep_for(std::chrono::seconds(5));
    const QueueLook look = lookForJob(command, word);
    if (look.complete && look.ids.size() == 1 && look.unread.empty() &&
        look.knowsBefore) {
      p_lastMessage.clear();
      p_infoMessage = "job id " + look.ids[0] +
                      " found in the queue after the submit gave no answer";
      Jobdata jobdata = p_taskjob->jobdata();
      jobdata.jobid = look.ids[0];
      p_taskjob->jobdata(jobdata);
      p_cache->jobId = look.ids[0];
      return true;
    }
    if (!look.ran.empty()) ran = look.ran;
    if (!canAsk) break;
    if (!look.complete) seen = "the queue gave no complete answer";
    else if (!look.unread.empty()) seen = "the queue's answer is not clear: " + look.unread;
    else if (look.ids.size() == 1)
      seen = "job " + look.ids[0] + " is in the queue for " + p_cache->remoteDir +
             ", but it may be there from an earlier submit";
    else if (!look.ids.empty())
      seen = std::to_string(look.ids.size()) + " jobs of this name are in the queue "
             "for " + p_cache->remoteDir + ", " + look.ids[0] + " and " + look.ids[1] +
             (look.ids.size() > 2 ? " among them" : "");
    else if (!look.older.empty())
      seen = "job " + look.older + " is in the queue for " + p_cache->remoteDir +
             ", but it was there before this submit";
    else if (!look.elsewhere.empty()) seen = look.elsewhere;
    else if (!look.otherName.empty())
      seen = "the submit script gives the job another name: " + look.otherName;
    else if (look.askedBefore && !look.knowsBefore)
      // Cut off while it still asked the queue, the submit can yet follow.
      seen = "the queue had not answered yet when the submit was due";
    else ++empty;
  }
  if (empty == 2 && ran.empty()) {
    p_lastMessage += "\nECCE asked the queue twice: the job is not in it, and "
                     "the run directory has no output from it.";
    return false;
  }
  if (!ran.empty())
    seen = "the job has started, as " + ran + " is in the run directory";
  markUncertain("check the queue (job name " + name + "); " + seen);
  return false;
}

// Launching again could run the job twice, so the next launch warns.
void Launch::markUncertain(const string& where)
{
  const string msg = "submitted? " + where;
  p_lastMessage += (p_lastMessage.empty() ? "" : "\n") + msg;
  try { p_taskjob->addProp(VDoc::getEcceNamespace() + ":submituncertain", msg); }
  catch (...) {}
}

bool Launch::launchNormal(void)
{
  bool uncertain = false;
  // This substitutes in the name of the submit script (currently hardwired
  // to submit) plus the nice level into the submission command
  string command = p_cache->mgr->submitCommand();
  instanceCommand(command, *p_options);

  // Figure out where the nice command lives for this platform
  if (command.substr(0,5) == "nice ") {
    if (p_connection->executable("/bin/nice"))
      command.insert(0, "/bin/");
    else if (p_connection->executable("/usr/bin/nice"))
      command.insert(0, "/usr/bin/");
  }

#if (!defined(INSTALL) && defined(DEBUG))
    cout << "launch: Executing Command: " << command << endl;
#endif

  // A submit command that cannot reach its scheduler (sbatch retrying an
  // unreachable controller) is silent; stop it after this many seconds
  // without output.  ECCE_SUBMIT_TIMEOUT overrides it.
  int timeOut = 120;
  if (getenv("ECCE_SUBMIT_TIMEOUT") != NULL) 
    timeOut = (int)strtol(getenv("ECCE_SUBMIT_TIMEOUT"), (char**)NULL, 10);

  string output;

  bool ret;
  bool bgFlag = false, lost = false;
  string word;
  if (command[command.length()-1] != '&') {
    // In the submit's own session, so it costs no other one.
    const string ask = queueByNameCommand();
    if (!ask.empty()) {
      word = RemoteSteps::randomWord();
      // A queue that hangs must not use up the submit's time.
      command = "{ rm -f " + queuedBefore + "; { echo " + word +
                "\nif command -v timeout >/dev/null 2>&1; then timeout 10 sh -c " +
                RCommand::quotePath(ask) + "; else " + ask +
                "\nfi 2>&1\necho \"ECCE-QUEUE-END $?\"; } > " + queuedBefore +
                "; } 2>/dev/null </dev/null\n" + command;
    }
    ret = p_connection->execOnce(command, output, timeOut, lost);
  } else {
    command.resize(command.length()-1);
    ret = p_connection->execbg(command, output, "", &lost);
    bgFlag = true;
  }

#if (!defined(INSTALL) && defined(DEBUG))
    cout << "launch: Executed " << command << endl;
    cout << "        Submit timeout: " << timeOut << " seconds" << endl;
#endif

  if (!ret && !bgFlag && p_connection->timedOut()) {
    uncertain = true;
    p_lastMessage = "The queue (" + p_cache->mgr->name() + ") did not answer within " +
                    std::to_string(timeOut) + " s, so ECCE stopped the submit command. "
                    "Check that the queue is running, then launch again.";
    STLUtil::stripLeadingAndTrailingWhiteSpace(output);
    p_lastMessage += output != "" ? "\nLast output: " + output : "\nThere was no output.";
  } else if (!ret) {
    p_lastMessage = p_connection->commError();
    if (lost) {
      uncertain = true;
      p_lastMessage += "\nECCE can't tell whether the job was submitted.";
      if (bgFlag) {
        const string ran = lookForJob("").ran;
        markUncertain("look for a running job in " + p_cache->remoteDir + " on " +
                      p_cache->machineName + (ran.empty() ? "" :
                      "; the job has started, as " + ran + " is there"));
      }
    }
    if (output != "") {
      p_lastMessage += "\nJob submission output: ";
      p_lastMessage += output;
      const string hint = ExcludeNodes::refusal(
          RefMachine::config(p_cache->machineName), p_cache->mgr->name(), output);
      if (!hint.empty())
        p_lastMessage += "\n" + hint;
    }
  } else if (bgFlag) {
    // shell job id parsing hardwired to allow for variability in output
    string id = output;
    string::size_type pos = id.find(']');
    if (pos != string::npos)
      id = id.substr(pos+1, id.length()-1);

    pos = id.find_first_of("\r\n");
    if (pos != string::npos)
      id = id.substr(0, pos);

    STLUtil::stripLeadingAndTrailingWhiteSpace(id);

    if (id == "")  {
      ret = false;
      uncertain = true;
      p_lastMessage = "Unable to parse job id.  Cannot monitor job.";
    } else {
      p_infoMessage = "Job id is " + id;

      Jobdata jobdata = p_taskjob->jobdata();
      jobdata.jobid = id;
      p_taskjob->jobdata(jobdata);

      p_cache->jobId = id;
    }
  } else {
    // queue management system job id parsing
    string parseout = output;
    // Strip trailing characters '\n' and '\r'
    parseout = parseout.substr(0, parseout.find_last_not_of('\n')+1 );
    parseout = parseout.substr(0, parseout.find_last_not_of('\r')+1 );

    // Extract and save job/process id
    string expression = p_cache->mgr->jobIdParseExpression();
    string leading = p_cache->mgr->jobIdParseLeadingText();
    string trailing = p_cache->mgr->jobIdParseTrailingText();

    string fullExp = leading + expression + trailing;

    // MAKE REG EXP CLASS
    EcceRegexp re(fullExp);
    int length, foundIdx;
    string id = re.match(parseout, foundIdx, length);
 
    // Some queues' form is "anything"; a job number has a digit all the same.
    if (id.find_first_of("0123456789") == string::npos)  {
      ret = false;
      uncertain = true;
      p_lastMessage = "Unable to parse job id.  Cannot monitor job.";
    } else {
      // strip leading and trailing text if applicable
      // the nice thing here is that we know that the leading and trailing
      // text matched or the regular expression match would have failed
      if (leading != "")
        id.replace(0, leading.length(), "");
      if (trailing != "")
        id.resize(id.length()-trailing.length());

      // strip leading whitespace
      STLUtil::stripLeadingWhiteSpace(id);

      // finally, strip from the first whitespace character to the end
      if (id.find_first_of(" \t") != string::npos)
        id.replace(id.find_first_of(" \t"), string::npos, "");
    
      p_infoMessage = "Job id is " + id;

      Jobdata jobdata = p_taskjob->jobdata();
      jobdata.jobid = id;
      p_taskjob->jobdata(jobdata);

      p_cache->jobId = id;
    }
  }

  if (uncertain && !bgFlag) ret = findQueuedJob(word);

  return ret;
}

//////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Start eccejobstore on local machine after submit.
//
////////////////////////////////////////////////////////////////////////////// 
void Launch::prepareJobStore(void)
{
  // make files writable so they can be copied over if the job is killed
  // this is called whenever job monitoring is being done (full job
  // launch, reconnect, etc.) so this is the common location for this code
  // rather then in doLaunch.
  (void)p_connection->exec(
              "chmod u+w eccejobmonitor eccejobmonitor.pl eccejobmonitor.conf *.desc submit__*");
  p_storePrepared = true;
}

bool Launch::startJobStore(const string& importDir)
{
  bool ret = true;
  p_storeStarted = true;
  if (!p_storePrepared) prepareJobStore();

  // A single login (single-connection or front-end machine) is shared with
  // a fresh eccejobmaster through ECCE's OpenSSH control master or, on the
  // built-in client, through eccesshmaster.  Only when neither is up is it
  // handed on by fork() (not on Windows, where validateRemoteLogin refused
  // it); the forked child opens its own broker connection
  // (MqttLink::reclaimAfterFork).
  const bool shared = p_connection && p_connection->sharedLogin();
  const bool useInheritedConnection = p_cache->frontendFlag && !shared &&
      (!p_connection || p_connection->sshBackend() != "openssh");

  if (useInheritedConnection || serverOwnedMonitoring) {
    extern void jobstore_main(RCommand* remoteconn, const string& jobId,
                const string& configFileName, const bool& restartFlag);
    extern void jobstore_supervisor(RCommand* initialConnection,
                const string& jobId, const string& configFileName,
                const string& logFileName, int startupFd,
                bool restartFirst);

    pid_t pid;
    int workerReady[2] = {-1, -1};
    if (serverOwnedMonitoring && pipe(workerReady) != 0) {
      p_lastMessage = "Unable to create the remote monitor startup channel";
      return false;
    }
    string configFileName =  p_cache->directory + "/eccejobstore.conf";

    switch (pid = fork()) {
      case -1:
        if (workerReady[0] >= 0) close(workerReady[0]);
        if (workerReady[1] >= 0) close(workerReady[1]);
        p_lastMessage =
          "Unable to fork main launch process for job monitoring";
        return false;

      case 0:
        if (serverOwnedMonitoring) {
          const string workerLog = p_cache->directory + "/eccejobmaster.log";
#ifndef _WIN32
          close(workerReady[0]);
          // Detach from sshd's session/process group as well as its stdio.
          // Otherwise closing the control channel can send this worker a
          // hangup even though its file descriptors no longer reference SSH.
          bool detached = setsid() >= 0;
          // The worker must not keep the SSH control channel open after the
          // parent confirms the scheduler ID. Its prompts are only valid
          // during submission; later reauthentication requires a new client
          // control request rather than a stale stream.
          int nullFd = open("/dev/null", O_RDONLY);
          int logFd = open(workerLog.c_str(), O_WRONLY | O_CREAT | O_APPEND,
                           0600);
          detached = detached && nullFd >= 0 && logFd >= 0;
          if (detached && dup2(nullFd, STDIN_FILENO) < 0) detached = false;
          if (logFd >= 0) {
            if (dup2(logFd, STDOUT_FILENO) < 0 ||
                dup2(logFd, STDERR_FILENO) < 0) detached = false;
            if (logFd > STDERR_FILENO) close(logFd);
          }
          if (nullFd >= 0) close(nullFd);
          const char ready = detached ? 'R' : 'E';
          (void)write(workerReady[1], &ready, 1);
          close(workerReady[1]);
          if (!detached) _exit(1);
#endif
          jobstore_supervisor(p_connection, p_cache->jobId, configFileName,
                              workerLog, -1, false);
        } else {
          jobstore_main(p_connection, p_cache->jobId, configFileName, false);
        }
        // jobstore_main exits; the supervisor returns only after monitoring
        // reaches a terminal state or its restart budget is exhausted.
        _exit(0);

      default:
        if (serverOwnedMonitoring) {
          close(workerReady[1]);
          char ready = 0;
          ssize_t count;
          do { count = read(workerReady[0], &ready, 1); }
          while (count < 0 && errno == EINTR);
          close(workerReady[0]);
          if (count != 1 || ready != 'R') {
            p_lastMessage = "Unable to detach the remote job monitor";
            return false;
          }
        }
        // don't wait on child because it is going to be monitoring the
        // job and that normally completes after the parent launcher is closed
        ret = true;
        if (serverOwnedMonitoring) {
          serverWorkerPid = (long)pid;
          updateState();
        }
    }
  } else {
    // The job store uses the master's login and never logs in itself; when
    // the master is gone it says so, and Reconnect logs in again.
    const string envPrefix = shared ? "ECCE_SSH_MASTER_REQUIRE=" +
      RCommand::quotePath(p_connection->sharedLoginEndpoint()) + " " : "";
    // nohup added to fix to sh/bash shell issue with exitting ECCE
    string clientCmd = "nohup " + Ecce::ecceBinCommand("eccejobmaster") + " ";

    string pipeName = AuthCache::pipeName();
    clientCmd += "-pipe " + RCommand::quotePath(pipeName) + " ";

    if (importDir != "")
      clientCmd += "-importDir ";
    else
      clientCmd += "-remoteDir ";
    clientCmd += RCommand::quotePath(p_cache->remoteDir);

    clientCmd += " -calcURL ";
    clientCmd += RCommand::quotePath(p_cache->calcURL);

    clientCmd += " -restartTries ";

    // No restarts if it is a prepare task because it is usually local and
    // we want only one debug popup to be generated by the MDPrepare application
    string tries = "0";
    MdTask *mdTask = 0;
    mdTask = dynamic_cast<MdTask*>(EDSIFactory::getResource(p_taskjob->getURL()));
    if (mdTask != 0) {
      ResourceType *rtype = mdTask->getDescriptor();
      if (rtype != (ResourceType*)0) {
        string ctype = rtype->getContentType();
        if (ResourceUtils::stringToContentType(ctype) ==
            ResourceDescriptor::CT_MDPREPARE)
          tries = "1";
      }
      mdTask = 0;
    } 

    // "0" means the default number of restarts and "1" means just run jobstore
    // once 
    clientCmd += tries;

    if (p_cache->jobId != "") {
      clientCmd += " -jobId ";
      clientCmd += RCommand::quotePath(p_cache->jobId);
    }

    clientCmd += " -configFile ";
    clientCmd += RCommand::quotePath(p_cache->directory + "/eccejobstore.conf");
    // Explicit redirect avoids nohup's own default behavior of writing
    // a stray nohup.out into Gateway's own working directory (confirmed
    // live: this is exactly what was creating /home/andy/nohup.out) --
    // same reasoning as the RCommand::execbg() fix for the compute-job
    // side of this same nohup pattern.
    //
    // It used to go to /dev/null, which also threw away the only evidence
    // there is when this step fails. eccejobmaster is started detached and
    // nothing waits on it, so if it dies -- missing script, bad config,
    // failed parse -- the launch or import reports success, no window ever
    // opens, and there is nothing anywhere to look at. Log into the job
    // directory instead, beside eccejobstore.conf and the .desc files this
    // same directory already holds.
    //  ABSOLUTE PATH into the job directory, not a bare filename.
    //
    //  system() inherits this process's cwd, which is whatever directory
    //  the user happened to be in: the gateway does launch its children
    //  with `cd $ECCE_HOME/bin && ./<app>` (WxJMSMessageDispatch.C), but
    //  nothing guarantees an app reaches this code that way, which is
    //  why eccejobmaster is now named by full path above (#134).  A bare
    //  "> eccejobmaster.log" would land in that unknown directory -- and
    //  in $ECCE_HOME/bin, which is ROOT-OWNED in a packaged install, it
    //  cannot be created at all, the shell exits non-zero, and the
    //  launch is reported as "Unable to start eccejobmaster" -- for
    //  every code.
    //
    //  I introduced exactly that regression earlier today while fixing
    //  the opposite problem (this used to be "> /dev/null 2>&1", which
    //  threw away the only diagnostic there is when eccejobmaster
    //  fails). /dev/null is writable from anywhere, which is what hid
    //  the cwd assumption. The job directory is known writable -- the
    //  config file named on this same command line was just written
    //  into it.
    clientCmd += " > " + RCommand::quotePath(p_cache->directory + "/eccejobmaster.log") + " 2>&1 &";

    // eccejobmaster gives the credential handoff 10 s from its start, and a
    // store without credentials cannot read the calculation.  So the state
    // writes (several data server requests) and the credentials (the GUI
    // fetches them on its main thread) come before it is started, not
    // between its start and the handoff.
    // Credentials first: should fetching them fail, nothing says "submitted".
    string credentials = authPipeData ? authPipeData()
                                      : AuthCache::getCache().pipeData();
    const ResourceDescriptor::RUNSTATE stateBefore = p_taskjob->getState();
    updateState();


#if (!defined(INSTALL) && defined(DEBUG))
    cout << "Start eccejobmaster with system(" << clientCmd << ")" << endl;
#endif

#ifdef _WIN32
    // system() would run this through cmd.exe, which has neither nohup nor a
    // trailing &; hand it to the local sh as a detached command instead.
    // The program path is for sh: forward slashes.
    int status = 0;
    {
      string cmd = clientCmd.substr(strlen("nohup "));
      cmd = cmd.substr(0, cmd.size() - 2);               // the trailing " &"
      // Only in the program's own (double-quoted) path: the arguments are
      // sh-quoted, and an escaped quote in them holds a backslash.
      size_t progEnd = cmd[0] == '"' ? cmd.find('"', 1) : cmd.find(' ');
      if (progEnd == string::npos) progEnd = cmd.size();
      for (size_t i = 0; i < progEnd; i++)
        if (cmd[i] == '\\') cmd[i] = '/';
      cmd = RCommand::withEnv(envPrefix, cmd);
      string out;
      if (!p_localconn || !p_localconn->execbg(cmd, out, ""))
        status = 1;
    }
#else
    // The same words as a list, so a folder, an address or a job id reaches
    // eccejobmaster as it is.  Spawn::start gives what "nohup ... &" from sh
    // did: no wait, standard input /dev/null, out of reach of Ctrl-C.
    const vector<string> jm = jobMasterWords(pipeName, importDir != "",
        p_cache->remoteDir, p_cache->calcURL, tries, p_cache->jobId,
        p_cache->directory + "/eccejobstore.conf");
    Spawn::Options jmo;
    jmo.outputFile =
        RCommand::localTilde(p_cache->directory + "/eccejobmaster.log");
    jmo.err = Spawn::WITH_OUTPUT;
    if (shared)
      jmo.env.push_back(std::make_pair(string("ECCE_SSH_MASTER_REQUIRE"),
          RCommand::localTilde(p_connection->sharedLoginEndpoint())));
    int status = Spawn::start(jm, jmo) ? 0 : 1;
#endif
    if (status<<8 != 0) {
      ret = false;
      p_lastMessage = "Unable to start eccejobmaster with: " + clientCmd;
      // Nothing will move a "submitted" calculation on: put back its state.
      if (stateBefore >= ResourceDescriptor::STATE_CREATED &&
          stateBefore <= ResourceDescriptor::STATE_READY &&
          p_taskjob->getState() == ResourceDescriptor::STATE_SUBMITTED)
        p_taskjob->setState(stateBefore);
    }

    // Write the current authentication cache to a pipe for eccejobmaster
    if (ret) AuthCache::pipeOutData(pipeName, credentials);
    if (!credentials.empty())
      memset(&credentials[0], 0, credentials.size());
  }

  return ret;
}

///////////////////////////////////////////////////////////////////////////////
// Description
//   Update the job state to submitted.
///////////////////////////////////////////////////////////////////////////////
void Launch::updateState(void)
{
  // Check state before setting to submitted, calc may have
  // already failed, or completed.
  ResourceDescriptor::RUNSTATE currentState = p_taskjob->getState();

  // Also switch "created" calcs because that's what they are for imports
  // Lisong 07/24/06: Not sure if setState sending notification will
  // cause problem or not.
  if (currentState <= ResourceDescriptor::STATE_READY) {
    p_taskjob->killRequested(false);
    p_taskjob->killReason("");
    // The Progress box of a queued job says since when (#606).
    p_taskjob->addProp(VDoc::getEcceNamespace() + ":submitdate",
                       std::to_string((long long)time(0)));
    p_taskjob->setState(ResourceDescriptor::STATE_SUBMITTED);
  }

    // special STTR reaction rate study logic to reset the state of all
    // follow-on tasks to force input file regeneration because it's likely
    // the chemical system has changed (GEOMTRACE property)
    Resource* parent =EDSIFactory::getResource(p_taskjob->getURL().getParent());
    if (parent->getApplicationType() == ResourceDescriptor::AT_REACTION_STUDY) {
      p_taskjob->resetReactionTasks();
    }

}


// ------------------------
// Private Member Functions
// ------------------------

// A code whose input makes the structure itself (a melt of beads, #1202) has
// its preprocessor write it to this file.  The calculation then holds what is
// run, so the Viewer can show it and the trajectory fits it.
void Launch::adoptMadeStructure(const string& path)
{
  ifstream is(path.c_str());
  if (!is) return;
  Fragment made;
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_taskjob);
  string why;
  if (!task)
    why = "This kind of calculation holds no structure.";
  else if (!made.restoreMVM(is, 1.0, false))
    why = "ECCE cannot read the file.";
  else {
    std::unique_ptr<Fragment> old(task->fragment());
    if (old) {
      made.name(old->name());
      made.charge(old->charge());
    }
    // Storing a structure resets the state to "created".
    const ResourceDescriptor::RUNSTATE state = p_taskjob->getState();
    if (!task->fragment(&made)) {
      why = task->messages();
      if (why.empty()) why = "The calculation's folder did not accept it.";
    }
    if (p_taskjob->getState() != state) p_taskjob->setState(state);
  }
  if (!why.empty()) {
    const string w = "The structure of the whole box, which this input makes, "
                     "could not be stored with the calculation.\nFile: " +
                     path + "\nReason: " + why +
                     "\nThe job itself is not affected, but the Viewer shows "
                     "the structure you drew and not the one that is run.";
    p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
  }
}


/////////////////////////////////////////////////////////////////////////////
// Description
//   Some options that can be set in the interface need to be added
//   after the input file is generated.  These have to do with the computing
//   environment more than the chemistry (which is handled in the normal
//   input file generation).  This method, calls the relevent post-processing
//   script to get the job done.  The script takes a command line argument
//   that is a file containing parameters such as the input file name,
//   number of processors and nodes, run directory, machine name, etc.
//
/////////////////////////////////////////////////////////////////////////////
bool Launch::postProcessInput(void)
{
  bool ret = true;

  // generate the file of parameters for the post-processing script
  string paramf = p_cache->directory + "/postParams";
  ofstream os(paramf.c_str(), (ios::out | ios::trunc | ios::binary));

  if (os) {
    p_inputFile = (*p_options)["##input##"];

    os << "inputFile: " << p_inputFile << endl;

    // Number of processors
    string procs = (*p_options)["##numProcs##"];
    if (procs.empty())  procs = "1";
    os << "numProcs: " << procs << endl;

    // Number of nodes
    procs = (*p_options)["##numNodes##"];
    if (procs.empty())  procs = "1";
    os << "numNodes: " << procs << endl;

    os << "runDir: " << p_cache->remoteDir << endl;

    if (p_cache->scratchDir != "")
      os << "scratchDir: " << p_cache->scratchDir << endl;

    os << "machineName: " << p_cache->fullMachineName << endl;

    // What one core may use, for the code's own check of the memory its
    // input asks for: a warning only, the launch goes on.
    {
      const QueueManager *qm = QueueManager::lookup(p_cache->machineName);
      const string qname = (*p_options)["##queue##"];
      const Queue *q = (qm && !qname.empty()) ? qm->queue(qname) : 0;
      const unsigned long cores = strtoul((*p_options)["##numProcs##"].c_str(), 0, 10);
      string from;
      const unsigned long perCore = RefMachine::memoryPerCoreMB(
          RefMachine::config(p_cache->machineName), q ? q->memLimit() : 0,
          cores ? cores : 1, from);
      if (perCore > 0) {
        os << "memPerCoreMB: " << perCore << endl;
        os << "memLimitFrom: " << from << endl;
        os << "machineRef: " << p_cache->machineName << endl;
      }
    }

    const string pseudoDir = machinePseudoDir();
    if (!pseudoDir.empty())
      os << "pseudoDir: " << pseudoDir << endl;

    // The code's environment and commands on this machine, on one line: a
    // code's launch script can then say when its input needs a program the
    // machine's entry does not name.
    {
      string code = p_cache->codeName;
      std::transform(code.begin(), code.end(), code.begin(), ::tolower);
      const map<string,string> cfg = RefMachine::config(p_cache->machineName);
      string setup;
      for (const char *part : {"environment", "command"}) {
        map<string,string>::const_iterator it = cfg.find(code + part);
        if (it != cfg.end())
          setup += it->second + " ";
      }
      std::replace(setup.begin(), setup.end(), '\n', ' ');
      std::replace(setup.begin(), setup.end(), '\r', ' ');
      os << "codeSetup: " << setup << endl;
    }

    os.close();

    const JCode* jcode = p_taskjob->application();
    // By full path: a code pack's script is in no folder on PATH.
    string cmd = RCommand::quotePath(Ecce::codeFile(Ecce::CodeParsers,
                                                    jcode->launchPPScript()));
    cmd += " -p postParams";

    // cd to the local calculation directory where the input file is
    changeWD(p_cache->directory);

    const string made = p_cache->directory + "/ecce-structure.mvm";
    (void)std::remove(made.c_str());

    const string deck = p_cache->directory + "/" + p_inputFile;
    string before;
    (void)DeckCopy::read(deck, before);  // no deck: the script says so

    string output;
    string err = "Unable to execute launch post-processing command: " + cmd;
    //  The input check of a large system, or on a busy machine, takes longer
    //  than an ordinary command may.
    ret = p_localconn->execout(cmd, output, err, 300);
    if (!ret) {
      p_lastMessage = p_localconn->commError();
      if (output != "") {
        p_lastMessage += "\nPost-processing output: ";
        p_lastMessage += output;
      }
    } else {
       // A launch check that found a problem the job will meet reports it
       // after this marker; it is the user's decision, so it is not a failure.
       // (RCommand returns every newline as CR LF.)
       size_t mark = output.find("ECCE-LAUNCH-WARNING");
       if (mark != string::npos) {
         p_launchWarning = (p_launchWarning.empty() ? "" : p_launchWarning + "\n") +
                           output.substr(mark + 19);
         size_t cr;
         while ((cr = p_launchWarning.find('\r')) != string::npos)
           p_launchWarning.erase(cr, 1);
         p_launchWarning.erase(0, p_launchWarning.find_first_not_of('\n'));
       }
       p_remoteCheck = output.find("ECCE-REMOTE-CHECK") != string::npos &&
                       !p_cache->reparse && !jcode->remoteCheckScript().empty();
       if (!pseudoDir.empty() && !p_cache->reparse)
         checkPseudoFiles(pseudoDir);
       if (!p_cache->reparse) adoptMadeStructure(made);
       // The user's deck is stored again only when the script changed it,
       // and never from a file that is gone, unreadable or empty.
       const DeckCopy::Change change = DeckCopy::compare(before, deck);
       if (change == DeckCopy::LOST) {
          p_lastMessage += "The launch script left no input file. The stored "
                           "input is unchanged.";
          ret = false;
       } else if (change == DeckCopy::CHANGED) {
          // What the launch adds is not the user's edit: a copy of this
          // calculation carries the marks.
          const bool own = InputMark::holds(p_taskjob);
          ifstream ifs(deck.c_str());
          if (p_taskjob->putInputFile(p_inputFile, &ifs)) {
             if (own) InputMark::store(p_taskjob);
          } else {
             p_lastMessage += "Unable to write input file to data server "
                              "after launch time post-processing.";
             ret = false;
          }
       }
    }

    // Be tidy and remove the parameter file
    SFile tmp(paramf);
    tmp.remove();
  } else {
    p_lastMessage = "Unable to create param file for input post-processing "
                    "script.";
    ret = false;
  }

  return ret;
}

// The run machine's own pseudopotential directory for this code
// (<Code>PseudoDir in CONFIG.<machine>, set in Register Machines); empty
// when the machine has none, and then the deck is left as generated.
string Launch::machinePseudoDir(void) const
{
  string key = p_cache->codeName + "PseudoDir";
  std::transform(key.begin(), key.end(), key.begin(), ::tolower);
  map<string,string> cfg = RefMachine::config(p_cache->machineName);
  map<string,string>::const_iterator it = cfg.find(key);
  return it == cfg.end() ? string() : it->second;
}

// The UPF files the deck's ATOMIC_SPECIES card names.
static vector<string> deckPseudoFiles(const string& deck)
{
  vector<string> names;
  ifstream in(deck.c_str());
  string line;
  bool inCard = false;
  while (std::getline(in, line)) {
    std::istringstream words(line);
    vector<string> w((std::istream_iterator<string>(words)),
                     std::istream_iterator<string>());
    if (!inCard) {
      inCard = !w.empty() && strcasecmp(w[0].c_str(), "ATOMIC_SPECIES") == 0;
      continue;
    }
    if (w.size() < 3 || w[0][0] == '&' || w[0][0] == '/')
      break;
    names.push_back(w[2]);
  }
  return names;
}

// Lists the deck's UPF files missing from the run machine's directory.
// It only warns, and it reuses the login Launch already holds, so a machine
// that cannot be reached is reported as not checked, never as a finding.
void Launch::checkPseudoFiles(const string& dir)
{
  vector<string> names = deckPseudoFiles(p_cache->directory + "/" + p_inputFile);
  if (names.empty())
    return;
  const string notChecked = "Could not check the pseudopotential files on " +
                            p_cache->machineName + ".";
  if (p_connection == (RCommand*)0 || !p_connection->isOpen()) {
    p_infoMessage = notChecked;
    return;
  }

  string cmd = "if cd -- " + RCommand::quotePath(dir) +
               " 2>/dev/null; then for f in";
  for (size_t i = 0; i < names.size(); i++)
    cmd += " " + RCommand::quotePath(names[i]);
  cmd += "; do test -f \"$f\" || echo \"ECCE-MISSING $f\"; done; "
         "echo ECCE-CHECKED; else echo ECCE-NODIR; fi";

  string output;
  if (!p_connection->execout(cmd, output, "", 30)) {
    p_infoMessage = notChecked;
    return;
  }

  string missing;
  bool checked = false, nodir = false;
  std::istringstream lines(output);
  string line;
  while (std::getline(lines, line)) {
    line.erase(std::remove(line.begin(), line.end(), '\r'), line.end());
    if (line.compare(0, 13, "ECCE-MISSING ") == 0)
      missing += "  " + line.substr(13) + "\n";
    else if (line == "ECCE-CHECKED")
      checked = true;
    else if (line == "ECCE-NODIR")
      nodir = true;
  }

  string w;
  if (nodir)
    w = "The Quantum ESPRESSO pseudopotential directory " + dir +
        " set for " + p_cache->machineName + " in Register Machines does "
        "not exist there. pw.x will stop when it reads the input.";
  else if (!checked)
    p_infoMessage = notChecked;
  else if (!missing.empty())
    w = "These pseudopotential files named in the input are missing from " +
        dir + " on " + p_cache->machineName + ":\n\n" + missing +
        "\npw.x will stop when it reads them.";
  if (!w.empty())
    p_launchWarning = p_launchWarning.empty() ? w : p_launchWarning + "\n" + w;
}

//////////////////////////////////////////////////////////////////////////
// Description
//   Generate submit script using "gensub".  If there are any errors
//   the are put in the return string.  The dictionary is used so that
//   not all gui attributes have to be stored persistently.
//
// Since ecce paths are so long, now we send all the args in a 
// param file.   This ensures that we won't fail due to shell cmd length
// limitations UNLESS that directory path is so long that we can't even
// specify the param file name with its path.
//////////////////////////////////////////////////////////////////////////
bool Launch::instanceScript(EcceMap& kv)
{
  bool ret = true;
  
  // generate the parameter file
  string paramf = p_cache->directory + "/subParams";
  ofstream os(paramf.c_str(), (ios::out | ios::trunc | ios::binary));
  if (os) {
    string tmpVal;
    os << " -Q " + p_cache->mgr->name() << "\n";
    os << " -H " + p_cache->machineName << "\n";
    os << " -d " + p_cache->fullMachineName << "\n";
    os <<  " -c " + p_cache->codeName << "\n";

    if (kv.count("##queue##") == 1) {
      tmpVal = kv["##queue##"];
    }
    if (!tmpVal.empty()) {
      os << " -q " + tmpVal << "\n";
    }
    if (kv.count("##numProcs##") == 1) {
      os << " -n " + kv["##numProcs##"] << "\n";
    }
    if (kv.count("##numNodes##") == 1) {
      os << " -N " + kv["##numNodes##"] << "\n";
    }
    if (kv.count("##threads##") == 1 && kv["##threads##"] != "1") {
      os << " -K " + kv["##threads##"] << "\n";
    }
    if (kv.count("##runDir##") == 1) {
      os << " -r " + kv["##runDir##"] << "\n";
    }
    if (kv.count("##maxmemory##") == 1) {
      tmpVal = kv["##maxmemory##"];
    } else {
      tmpVal = "";
    }
    if (!tmpVal.empty()) { 
      os << " -m " + tmpVal << "\n";
    }
    if (kv.count("##requestlines##") == 1 && !kv["##requestlines##"].empty()) {
      os << " -R " + kv["##requestlines##"] << "\n";
    }
    if (kv.count("##gpus##") == 1 && !kv["##gpus##"].empty() && kv["##gpus##"] != "0") {
      os << " -G " + kv["##gpus##"] << "\n";
      if (!kv["##gputype##"].empty()) os << " -g " + kv["##gputype##"] << "\n";
      if (!kv["##gpurequest##"].empty()) os << " -U " + kv["##gpurequest##"] << "\n";
    }
    if (kv.count("##minscratch##") == 1) {
      tmpVal = kv["##minscratch##"];
    } else {
      tmpVal = "";
    }
    if (!tmpVal.empty()) { 
      os << " -x " + tmpVal << "\n";
    }
    if (kv.count("##scratch##") == 1) {
      tmpVal = kv["##scratch##"];
    } else {
      tmpVal = "";
    }
    if (!tmpVal.empty()) {
      os << " -s " + tmpVal << "\n";
    }
    if (kv.count("##account_no##") == 1) {
      tmpVal = kv["##account_no##"];
    } else {
      tmpVal = "";
    }
    if (!tmpVal.empty()) {
      os << " -a " + tmpVal << "\n";
    }
    // This is for CPU time - not implemented
    //options += "-t " + "

    if (kv.count("##wall_clock_time##") == 1) {
      tmpVal = kv["##wall_clock_time##"];
    } else {
      tmpVal = "";
    }
    if (tmpVal!="" && tmpVal!="0:0:00") {
      os << " -T " + tmpVal << "\n";
    }
    if (kv.count("##wall_clock_hrmin##") == 1) {
      tmpVal = kv["##wall_clock_hrmin##"];
    } else {
      tmpVal = "";
    }
    if (tmpVal!="" && tmpVal!="0:0") {
      os << " -w " + tmpVal << "\n";
    }

    if (kv.count("##input##") == 1) {
      os << " -i " + kv["##input##"] << "\n";
    }
    if (kv.count("##output##") == 1) {
      os << " -o " + kv["##output##"] << "\n";
    }
    // This is for memory - not yet implemented in gui
    // options += "-m " + "

    os << " -f " + p_cache->directory + "/" + p_cache->scriptName << "\n";

    if (p_remoteCheck)
      os << " -k " + Ecce::codeFile(Ecce::CodeParsers,
                       p_taskjob->application()->remoteCheckScript()) << "\n";

    if (p_cache->isMd) {
      os << " -S " + p_cache->mdSystemName << "\n";
      os << " -C " + p_cache->mdCalcName << "\n";
    }

    os.close();

    // Now run gensub and return the results
    setenv("ECCE_SITECONFIG_DIRS",
           Ecce::siteConfigDirs(p_cache->machineName).c_str(), 1);
    string cmd = "gensub -v ";
    cmd += " -p subParams";
    string output;
    ret = p_localconn->execout(cmd, output);
    #if (!defined(INSTALL) && defined(DEBUG))
      cout << "cmd " << cmd << endl;
    #endif
    if (!ret) {
      p_lastMessage = p_localconn->commError();
      if (output != "") {
        p_lastMessage += "\nSubmit script generation failed: ";
        p_lastMessage += output;
      }
    }

    // Be tidy and remove this file.
    SFile tmp(paramf);
    tmp.remove();
  }
  else {
    p_lastMessage="Unable to create param file for submit script generation.";
    ret = false;
  }

  return ret;
}

void Launch::instanceCommand(string& command,
                             EcceMap& kv)
{
  EcceMap::iterator it;
  static EcceRegexp re(".*");

  int foundIdx, substrLength;

  // Pulled this out of the dictionary - VERY clumsy!
  if (command.find("##script##") != string::npos) {
    re = "##script##";
    re.match(command,foundIdx, substrLength);
    // A calculation name can hold a space or non-ASCII letters (#922).
    string script = p_cache->scriptName;
    if (script.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                 "0123456789_.-+,:=@%") != string::npos)
      script = RCommand::quotePath(script);
    command.replace(foundIdx, substrLength, script);
  }

  if (command.find("##queueMgr##") != string::npos) {
    re = "##queueMgr##";
    re.match(command, foundIdx, substrLength);
    command.replace(foundIdx, substrLength,  p_cache->mgr->name());
  }

  for (it = kv.begin(); it != kv.end(); it++) {

    // if command contains key
    if (command.find((*it).first) != string::npos) {
      re = (*it).first;  // regex = key
      re.match(command, foundIdx, substrLength);

      // replace matching substring with value
      command.replace(foundIdx, substrLength, (*it).second);
    }
  }
}



///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////
//                      Class CalcInfo
///////////////////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////
ostream& operator<<(ostream& os, const CalcInfo& calcInfo)
{
  os << "machineName: " << calcInfo.machineName << endl;
  os << "scriptName: " << calcInfo.scriptName << endl;
  os << "codeName: " << calcInfo.codeName << endl;
  os << "directory: " << calcInfo.directory << endl;
  os << "userName: " << calcInfo.userName << endl;
  os << "remoteDir: " << calcInfo.remoteDir << endl;
  os << "scratchDir: " << calcInfo.scratchDir << endl;
  os << "mgr: " << *(calcInfo.mgr) << endl;
  return os;
}


