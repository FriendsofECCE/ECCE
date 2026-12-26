/**
 * @file
 *
 *
 */

//#define JSPERLTIMER
//#define JSDBTIMER
#define DEBUG

#include <memory>
#include <unistd.h>               // getuid()
#include <limits.h>               // MAX_INPUT

#include <iomanip>
  using std::ios;
#include <fstream>
#include <cstring>
  using std::ofstream;


#include "util/ErrMsg.H"
#include "util/Ecce.H"
#include "util/Preferences.H"
#include "util/SFile.H"
#include "util/EcceURL.H"
#include "util/TDateTime.H"
#include "util/TypedFile.H"
#include "util/EcceMap.H"
#include "util/StringTokenizer.H"
#include "util/SDirectory.H"
#include "util/TempStorage.H"

#include "tdat/RefMachine.H"

#include "dsm/IPropCache.H"
#include "dsm/JCode.H"
#include "dsm/CodeFactory.H"
#include "dsm/TaskJob.H"
#include "dsm/MdTask.H"
#include "dsm/ActivityLog.H"
#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"

#include "comm/RCommand.H"
#include "comm/Launch.H"
#include "comm/JobParser.H"

static string packedParser(const string& name);

#ifdef JSPERLTIMER
extern RWTimer perlTimer;
#endif
#ifdef JSDBTIMER
extern RWTimer dbTimer;
#endif



/**
 * Constructor.
 * Create a TaskJob from the given url and a property parsing object.
 */
JobParser::JobParser(const EcceURL& url) 
{
  p_propcache = EDSIFactory::getIPropCache(url);
  p_task = dynamic_cast<TaskJob*>(EDSIFactory::getResource(url));
}



/**
 * Destructor.
 */
JobParser::~JobParser()
{
  delete p_propcache;
}



/**
 * Changes the url associated with this job parsing activity.
 * Useful if the task changed urls for example.
 */
void JobParser::setURL(const EcceURL& url) 
{
  p_propcache->setURL(url);
}



/**
 * The code whose import verifypattern matches the output file at path, or
 * "" with the reason in message.
 */
const char *const JobParser::IMPORT_CANCELLED = "The import was cancelled.";

// (code, the text its outputs have), read from the code registration, which
// belongs to the GUI thread.
typedef vector<std::pair<string, string>> CodePatterns;

static CodePatterns codePatterns()
{
  CodePatterns known;
  for (const string& name : CodeFactory::getImportCodes()) {
    const JCode *jcode = CodeFactory::lookup(name.c_str());
    const string pattern = jcode ? jcode->getParseVerifyPattern() : string();
    if (!pattern.empty()) known.push_back(std::make_pair(name, pattern));
  }
  return known;
}

// Reads the whole file for every code before the right one: any thread.
static string recognise(RCommand& localconn, const CodePatterns& known,
                        const string& path, string& message)
{
  string file = " '";
  for (char c : path) file += (c == '\'') ? string("'\\''") : string(1, c);
  file += "'";

  for (const auto& code : known)
    if (localconn.exec("grep -q \"" + code.second + "\"" + file))
      return code.first;

  // This is left over but harmless hardwired code to try to be helpful.
  if (localconn.exec("grep -q \"Northwest Computational Chemistry Package\"" +
                     file)) {
    message = "Cannot import NWChem log file--"
              "must specify ECCE formatted NWChem output file.";
  } else {
    message = "Unrecognized output file format--cannot import.";
  }
  return "";
}

static bool readHere(const string&, const std::function<bool()>& work, bool& result)
{
  result = work();
  return true;
}


string JobParser::importCode(const string& path, string& message, const ReadFn& read)
{
  struct Found { string code, message; };
  auto found = std::make_shared<Found>();
  auto localconn = std::make_shared<RCommand>("system");
  if (!localconn->isOpen()) {
    message = "Unable to create local command shell for importing.";
    return "";
  }
  const CodePatterns known = codePatterns();
  bool ok = false;
  if (!(read ? read : ReadFn(readHere))(
          "Reading " + path.substr(path.find_last_of('/') + 1) + "...",
          [found, localconn, known, path]() {
            found->code = recognise(*localconn, known, path, found->message);
            return !found->code.empty();
          }, ok)) {
    message = IMPORT_CANCELLED;
    return "";
  }
  if (!ok) message = found->message;
  return ok ? found->code : string();
}


/**
 * Import a task from an output file.
 */
bool JobParser::importCalculation(const char* parseFile,
                                  const MakeTaskFn& makeTask,
                                  TaskJob*& task,
                                  const string& importName,
                                  string& message,
                                  const ReadFn& readFn)
{
  bool ret = false;
  const ReadFn read = readFn ? readFn : ReadFn(readHere);

  string whereami = RCommand::whereami();
  RefMachine* refMachine = RefMachine::abbrevLookup(whereami);
  // The Windows client registers this computer as "localhost", never under
  // its host name (RunMgmt::registerLocalMachine).
  if (!refMachine)
    refMachine = RefMachine::refLookup("localhost");
  if (!refMachine) {
    message = whereami + " must be a registered compute server to import.";
    return ret;
  }

  // parse file path into directory and name
  string fullFilePath = parseFile;
  int slash = fullFilePath.find_last_of('/');
  string parseFileName = fullFilePath.substr(slash+1,
                                         fullFilePath.length()-slash-1);
  string importDir = fullFilePath.substr(0, slash+1);

  // Determine the code from the output file
  // Everything the reading needs: it may run in another thread, and on
  // alone after a Cancel, so nothing here is this function's.
  struct Reading {
    explicit Reading(const string& d) : sh("system"), dir(d), guard(d) {}
    RCommand sh;
    string dir;
    TempStorage::JobDirGuard guard;
    string code, companion, output, problem;
  };

  // create a /tmp directory for importing to avoid problems with the
  // parseFile directory not being writable and simultaneous imports
  // taking place in the same directory overwriting files like eccejobmonitor
  string folder = importName;
  for (char& c : folder)
    if (!isalnum((unsigned char)c) && !strchr("._-", c)) c = '_';
  SDirectory* dir = TempStorage::getTempJobDirectory(folder.c_str());
  auto r = std::make_shared<Reading>(dir->path());
  if (!r->sh.isOpen()) {
    message = "Unable to create local command shell for importing.";
    return ret;
  }

  const string reading = "Reading " + parseFileName + "...";
  const CodePatterns known = codePatterns();
  bool ok = false;
  if (!read(reading, [r, known, fullFilePath, parseFileName, importDir]() {
        RCommand& localconn = r->sh;
        if (!localconn.cd(r->dir)) {
          r->problem = "Cannot use the folder " + r->dir + " for the import.";
          return false;
        }
        if (!localconn.exec("ln -s " + RCommand::quotePath(fullFilePath) + " " +
                            RCommand::quotePath(parseFileName))) {
          r->problem = "Cannot create symbolic link to " + fullFilePath +
                       " to perform import.";
          return false;
        }

        r->code = recognise(localconn, known, fullFilePath, r->problem);
        if (r->code.empty()) return false;

        string base = parseFileName;
        string::size_type dot = base.rfind('.');
        if (dot != string::npos) base = base.substr(0, dot);
        // NWChem's ecce_print trace (methane.eprint) carries the results but
        // not the progress lines; those are in the stdout beside it, which a
        // live run gives the monitor as its second output.
        if (r->code == "NWChem") {
          for (const char *ext : { ".out", ".nwout", ".log" }) {
            const string cand = base + ext;
            if (cand == parseFileName) continue;
            const string candPath = importDir + cand;
            if (!localconn.exec("grep -q 'Northwest Computational Chemistry "
                                "Package' " + RCommand::quotePath(candPath)))
              continue;
            if (localconn.exec("ln -s " + RCommand::quotePath(candPath) + " " +
                               RCommand::quotePath(cand))) {
              r->companion = cand;
              break;
            }
          }
        }
        // An ECCE-QM output does not echo an inline custom basis; the importer
        // reads it from the input deck beside the output (#1311).
        if (r->code == "ECCE-QM") {
          const string deck = base + ".qmin";
          if (deck != parseFileName)
            (void)localconn.exec("test -f " + RCommand::quotePath(importDir + deck) +
                                 " && ln -s " + RCommand::quotePath(importDir + deck) +
                                 " " + RCommand::quotePath(deck));
        }
        return true;
      }, ok)) {
    message = IMPORT_CANCELLED;
    return ret;
  }
  if (!ok) {
    message = r->problem;
    return ret;
  }

  if (!r->sh.writable(dir->path())) {
    message = "Directory " + dir->path() + " is not writable--cannot import.";
    return ret;
  }

  // Do the import

  const string code = r->code;
  const JCode* jcode = CodeFactory::lookup(code.c_str());

  string parseSetupScript = jcode->getScript("CalcImport");
  string runScript = parseSetupScript;
  string packed = packedParser(parseSetupScript);
  if (!packed.empty())
    parseSetupScript = packed, runScript = RCommand::quotePath(packed);

  string oput;
  if (!r->sh.which(parseSetupScript, oput)) {
    message = "Setup parse script " + parseSetupScript +
              " does not exist or is not executable.";
    return ret;
  }

  string cmd = runScript + " " + parseFileName;
  // xtb's side files sit next to the original output; on Windows the import
  // is a plain copy with no link to resolve, so pass the source directory.
  if (code == "xTB")
    cmd += " " + RCommand::quotePath(importDir);
  if (!read(reading, [r, cmd]() { return r->sh.execout(cmd, r->output); }, ok)) {
    message = IMPORT_CANCELLED;
    return ret;
  }
  oput = r->output;
  if (!ok) {
    message = "Failed to execute setup parse script command \"" + cmd + "\"";
    if (oput != "")
      message += ":" + oput + ".";
    else 
      message += ".";

    return ret;
  } else if (oput != "") {
    message = oput + ".";
  }

  // Only now: nothing below waits, so nothing can end it half-made.
  task = makeTask(importName);
  if (!task) {
    message = "Can't access or write to the specified parent project for the import.";
    return ret;
  }
  task->application(jcode);

  try {
    message = task->import(dir->path(), parseFileName);
  } catch (EcceException& ex) {
    message = ex.what();
    return ret;
  }

  struct Launchdata launchdata;
  launchdata.machine = refMachine->refname();
  launchdata.remoteShell = "";
  launchdata.user = "";
  launchdata.nodes = 0;
  launchdata.totalprocs = 0;
  launchdata.maxmemory = 0;
  launchdata.minscratch = 0;
  task->launchdata(launchdata);

  struct Jobdata jobdata;
  jobdata.jobpath = dir->path();
  jobdata.jobid = "";
  task->jobdata(jobdata);

  EcceMap kvargs;
  kvargs["##parse##"] = parseFileName;
  kvargs["##output##"] = r->companion.empty() ? parseFileName : r->companion;

  delete refMachine;

  Launch *launch = new Launch(task, kvargs, false, importDir, importName);
  if (launch->validateLocalDir() &&
      launch->validateRemoteLogin() &&
      launch->generateJobMonitoringFiles() &&
      launch->moveJobMonitoringFiles() &&
      launch->startJobStore(importDir)) {
    ret = true;
    r->guard.keep();   // eccejobmaster removes it when the parse is done
  } else {
    message = "Unable to import--";
    message += launch->message();
  }

  delete launch;

  return ret;
}


bool JobParser::importGromacsTask(TaskJob* task, const string& stageDir,
                                  string& message)
{
  const string parseFileName = "gromacs.gmxlog";
  RefMachine* refMachine = RefMachine::abbrevLookup(RCommand::whereami());
  if (!refMachine)
    refMachine = RefMachine::refLookup("localhost");
  if (!refMachine) {
    message = "No registered compute server to import with.";
    return false;
  }
  MdTask* md = dynamic_cast<MdTask*>(task);
  const JCode* jcode = CodeFactory::lookup("GROMACS");
  if (!md || !jcode) {
    message = "Not a GROMACS MD task.";
    delete refMachine;
    return false;
  }
  task->application(jcode);

  struct Launchdata launchdata;
  launchdata.machine = refMachine->refname();
  launchdata.remoteShell = "";
  launchdata.user = "";
  launchdata.nodes = 0;
  launchdata.totalprocs = 0;
  launchdata.maxmemory = 0;
  launchdata.minscratch = 0;
  task->launchdata(launchdata);
  delete refMachine;

  SDirectory* dir = TempStorage::getTempJobDirectory(
                                task->getURL().getFilePathTail().c_str());
  TempStorage::JobDirGuard dirGuard(dir->path());
  struct Jobdata jobdata;
  jobdata.jobpath = dir->path();
  jobdata.jobid = "";
  task->jobdata(jobdata);

  // The monitor opens the run's files in the job directory, so the staged
  // files are linked into it, as importCalculation does for its one file.
  RCommand localconn("system");
  if (!localconn.isOpen() || !localconn.cd(dir->path())) {
    message = "Unable to create local command shell for importing.";
    return false;
  }
  if (!localconn.exec("for f in " + RCommand::quotePath(stageDir) +
                      "/*; do ln -sf \"$f\" .; done")) {
    message = "Cannot link the staged files into " + dir->path() + ".";
    return false;
  }

  // The names a live launch hands the monitor (WxLauncher::buildArgs)
  EcceMap kvargs;
  kvargs["##parse##"] = parseFileName;
  kvargs["##output##"] = parseFileName;
  kvargs["##output_frag##"] = md->getOutputFragmentName();
  kvargs["##restart##"] = md->getRestartName();
  kvargs["##md_output##"] = md->getMdOutputName();
  kvargs["##topology##"] = md->getTopologyName();

  string dirWithSlash = stageDir;
  if (dirWithSlash.empty() || dirWithSlash[dirWithSlash.size()-1] != '/')
    dirWithSlash += '/';
  Launch launch(task, kvargs, false, dirWithSlash, md->getCalcName());
  bool ok = launch.validateLocalDir() &&
            launch.validateRemoteLogin() &&
            launch.generateJobMonitoringFiles() &&
            launch.moveJobMonitoringFiles() &&
            launch.startJobStore(dirWithSlash);
  if (!ok)
    message = "Unable to import--" + launch.message();
  else
    dirGuard.keep();   // eccejobmaster removes it when the parse is done
  return ok;
}


/**
 * Get the command line args that will be passed to each parse script.
 * The arguments are assumed to be the same for all script invocations
 * for a given calculation so they are retrieved once and stored.
 */
void JobParser::cacheParseArgs(const string& tmpDir)
{

   // Each TaskJob class is responsible for specifying parse script args
   p_parseArgs = p_task->getParseScriptArgs();

   p_parseIn = "parseIn";
   p_parseOut = "parseOut";
   p_absoluteParseIn = tmpDir + "/" + p_parseIn;
   p_absoluteParseOut = tmpDir + "/" + p_parseOut;
}



// A code pack's parse scripts (#475) are in no folder on the shell's PATH:
// the full path when the layered lookup finds one, else "". Compared with the
// built-in folder, not ecceHome(): the packs that come with ECCE, and
// /opt/ecce/packs of an /opt/ecce install, lie below ecceHome() too.
static string packedParser(const string& name)
{
  string path = Ecce::codeFile(Ecce::CodeParsers, name);
  return path == Ecce::codePartDirs(Ecce::CodeParsers).back() + "/" + name ? "" : path;
}


static string scriptKey(const string& propKey)
{
  string key = propKey.substr(0, propKey.find(']'));
  for (size_t i = 0; i < key.length(); i++) key[i] = tolower(key[i]);
  return key;
}


bool JobParser::takesBatch(const string& codeName, const string& propKey)
{
  const JCode* jcode = CodeFactory::lookup(codeName.c_str());
  return jcode && jcode->parseBatch(scriptKey(propKey));
}


void JobParser::replaceSteps(const string& codeName, const string& propKey,
                             bool fromFile)
{
  const JCode* jcode = CodeFactory::lookup(codeName.c_str());
  if (!p_propcache || !jcode || !jcode->parseReplace(scriptKey(propKey)))
    return;
  if (!fromFile) {
    ifstream block(p_absoluteParseIn.c_str());
    string word, file, offset;
    block >> word >> file >> offset;
    if (word != "#ECCE-FOLLOW" || offset != "0") return;
  }
  // "TRAJLIVE][GEOMTRACE][LATTICEVEC"
  vector<string> names;
  for (size_t at = 0; at != string::npos; ) {
    const size_t end = propKey.find("][", at);
    names.push_back(propKey.substr(at, end == string::npos ? end : end - at));
    at = end == string::npos ? end : end + 2;
  }
  p_propcache->replaceSteps(names);
}


bool JobParser::storeProperty(RCommand* localconn, const string& codeName,
                              const string& propKey,
                              propertyMapPairToValue& properties,
                              unsigned long callCount, const char* strmBuf,
                              string& log , bool fromFile)
{
  const string realPropKey = scriptKey(propKey);
  bool ret = false;

  const JCode* jcode = CodeFactory::lookup(codeName.c_str());
  string command = jcode->parseScript(realPropKey);
  string packed = command.empty() ? "" : packedParser(command);
  if (!packed.empty()) command = RCommand::quotePath(packed);
  if (command != "") {
    // parseArgs has leading space character
    command += p_parseArgs;
    command += " >" + p_parseOut + " <";
    if (!fromFile) {
      if (strmBuf != NULL) {
        ofstream input(p_absoluteParseIn.c_str(), (ios::out | ios::trunc));
        input << strmBuf;
        input.close();
        if (!input) {
          TDateTime date;
          log += ActivityLog::entry(ActivityLog::ERROR, "Parser", date,
              ("Could not write " + p_absoluteParseIn + ": " + realPropKey +
               " block " + std::to_string(callCount) + " lost").c_str());
          return false;
        }
      }
      command += p_parseIn;
    } else {
      command += strmBuf;
    }

#if (!defined(INSTALL) && defined(DEBUG)) 
    string debugCmd = "cat ";

    if (fromFile)
      debugCmd += strmBuf;
    else
      debugCmd += p_parseIn;

    debugCmd += " >> " + p_parseIn + "Debug";
    (void)localconn->exec(debugCmd);
#endif

#ifdef JSPERLTIMER
perlTimer.start();
#endif

    // the real parsing is done here
    // allow user override of timeout because perl parse scripts can
    // take a long time
    int timeout = 300;
    char *parseto;
    if ((parseto = getenv("ECCE_JOB_PARSE_TIMEOUT")) != NULL) {
      int ipto = atoi(parseto);
      if (ipto != 0)
        timeout = 60*ipto;
    }

    // bump up the timeout because perl parse scripts can take a long time
    if (localconn->exec(command, "", timeout)) {
#ifdef JSPERLTIMER
perlTimer.stop();
#endif
#if (!defined(INSTALL) && defined(DEBUG)) 
      debugCmd = "cat " + p_parseOut + " >> " + p_parseOut + "Debug";
      (void)localconn->exec(debugCmd);
#endif
#ifdef JSDBTIMER
dbTimer.start();
#endif

      ifstream output(p_absoluteParseOut.c_str());
      if (output) {
        ret = true;
        if (p_propcache)  
          p_propcache->put(output, properties, log); 
        output.close();
      } else  {
        // This should never happen unless we run out of disk space or
        // something like that.
        TDateTime date;
        string message = "Unable to open parse output\n";
        message += localconn->commError();
    
        log += ActivityLog::entry(ActivityLog::ERROR, "Parser", date,
                                  message.c_str());
      }
    } else {
      string msg = "Couldn't parse property: ";
      msg += localconn->commError();
      msg += "\nCommand [" + command;
      msg += "] Codename [" + codeName;
      msg += "] PropKey [" + realPropKey;
      msg += "] Block [" + std::to_string(callCount);
      msg += "]";
      TDateTime date;
      log += ActivityLog::entry(ActivityLog::ERROR, "Parser", date,msg.c_str());
    }
  } else {
    string msg = "Couldn't map property parse script: Codename [" + codeName;
    msg += "] PropKey [" + realPropKey;
    msg += "]";
    TDateTime date;
    log += ActivityLog::entry(ActivityLog::ERROR, "Parser", date, msg.c_str());
  }

#ifdef JSDBTIMER
dbTimer.stop();
#endif
  return ret;
}


void JobParser::storePending(propertyMapPairToValue& properties,
                             vector<string>& notStored, string& log)
{
  if (p_propcache)
    p_propcache->storePending(properties, notStored, log);
}
