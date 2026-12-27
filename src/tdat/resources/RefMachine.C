///////////////////////////////////////////////////////////////////////////////
// SOURCE FILENAME: RefMachine.C
//
//
// DESIGN:
//    This class is designed to be a holder for all known EMSL
//    machines.  The information maintained can be used to setup
//    and launch calculations.
//
//    The RefMachine class has two purposes: 1. Transiently load the list of
//    known machines from a text file and 2. Allow creation of validated,
//    storable RefMachine objects for calculations.
//
///////////////////////////////////////////////////////////////////////////////

#include <unistd.h>    // access
#include <sys/stat.h>
#include <fstream>
#include <map>
#include <mutex>
#include "util/PosixCompat.H"
#ifndef _WIN32
#include <netdb.h>    // gethostbyname
#endif
#include <string.h>

#include <algorithm>
using std::find;
#include <regex>
#include <climits>
#include <cstdlib>
#include <sstream>

    
#include "util/Ecce.H"
#include "util/CpuCores.H"
#include "util/SFile.H"
#include "util/EcceMap.H"
#include "util/KeyValueReader.H"
#include "util/ErrMsg.H"
#include "util/LineReader.H"
#include "util/StringTokenizer.H"
#include "util/StringConverter.H"

#include "tdat/ConfigFile.H"
#include "tdat/RefMachine.H"
#include "tdat/QueueMgr.H"
#include "tdat/Queue.H"

// A launch step may look a machine up while another thread reads the tables
// again.
static std::recursive_mutex  s_tables;
static vector<string>       *s_refname_list=0;
static vector<string>       *s_fullname_list=0;
static vector<string>       *s_vendor_list=0;
static vector<string>       *s_model_list=0;
static vector<string>       *s_proctype_list=0;
static vector<unsigned int> *s_nodes_list=0;
static vector<unsigned int> *s_proccount_list=0;
static vector<string>       *s_remshells_list=0;
static vector<string>       *s_codes_list=0;
static vector<string>       *s_options_list=0;

// -----------------------
// Public Member Functions
// -----------------------

// ---------- Constructors ------------
    // This is A Reference Data Class - No Public Constructors!

// ---------- Virtual Destructor ------------
///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Destroy a RefMachine Object
//
//  Implementation
//    strings are destroyed by their destructors.
//
///////////////////////////////////////////////////////////////////////////////
RefMachine::~RefMachine(void)
{ }

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//  Clean Up Transient Memory Created by RefMachine::initialize()
//
//  Implementation
//
///////////////////////////////////////////////////////////////////////////////
void RefMachine::finalize(void)
{
  std::lock_guard<std::recursive_mutex> guard(s_tables);
  if (s_refname_list != 0) {
    s_refname_list->clear();
    delete s_refname_list;
  }
  s_refname_list = 0;

  if (s_fullname_list != 0) {
    s_fullname_list->clear();
    delete s_fullname_list;
  }
  s_fullname_list = 0;

  if (s_vendor_list != 0) {
    s_vendor_list->clear();
    delete s_vendor_list;
  }
  s_vendor_list = 0;

  if (s_model_list != 0) {
    s_model_list->clear();
    delete s_model_list;
  }
  s_model_list = 0;

  if (s_proctype_list != 0) {
    s_proctype_list->clear();
    delete s_proctype_list;
  }
  s_proctype_list = 0;

  if (s_nodes_list != 0) {
    s_nodes_list->clear();
    delete s_nodes_list;
  }
  s_nodes_list = 0;

  if (s_proccount_list != 0) {
    s_proccount_list->clear();
    delete s_proccount_list;
  }
  s_proccount_list = 0;

  if (s_remshells_list != 0) {
    s_remshells_list->clear();
    delete s_remshells_list;
  }
  s_remshells_list = 0;

  if (s_codes_list != 0) {
    s_codes_list->clear();
    delete s_codes_list;
  }
  s_codes_list = 0;

  if (s_options_list != 0) {
    s_options_list->clear();
    delete s_options_list;
  }
  s_options_list = 0;
}

// ---------- Operators ----------
///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Identity-based Equality and Inequality
//
///////////////////////////////////////////////////////////////////////////////
bool RefMachine::operator==(const RefMachine& refMachine) const
{ return (this == &refMachine); }
bool RefMachine::operator!=(const RefMachine& refMachine) const
{ return (this != &refMachine); }

// ------------ Modifiers ------------
    // This is A Reference Data Class - No Public Modifiers!

// ------------ Accessors ------------
///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Simple Accessors that Return Results by Value
//
///////////////////////////////////////////////////////////////////////////////
string RefMachine::refname(void) const
{ return p_refname; }
string RefMachine::fullname(void) const
{ return p_fullname; }
string RefMachine::vendor(void) const
{ return p_vendor; }
string RefMachine::model(void) const
{ return p_model; }
string RefMachine::proctype(void) const
{ return p_proctype; }
unsigned int RefMachine::nodes(void) const
{ return p_nodes; }
unsigned int RefMachine::proccount(void) const
{ return p_proccount; }
string RefMachine::remshellsString(void) const
{ return p_remshells; }
string RefMachine::codesString(void) const
{ return p_codes; }


// True when a Machines file lists `refname` as a machine.
static bool machinesListName(const string& file, const string& refname)
{
  ifstream in(file.c_str());
  string line;
  while (getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    if (line.substr(0, line.find('\t')) == refname) return true;
  }
  return false;
}

// The site CONFIG.<refname>: the file of the layer whose Machines defines the
// machine, never merged with another layer's; for a machine no site layer
// defines, the first site layer that has the file.
static string siteConfigPath(const string& refname)
{
  std::vector<Ecce::SiteLayer> layers = Ecce::siteConfigLayers(refname);
  for (size_t i = 0; i < layers.size(); i++) {
    if (!layers[i].user &&
        machinesListName(layers[i].dir + "Machines", refname))
      return layers[i].dir + "CONFIG." + refname;
  }
  return Ecce::siteConfigFile("CONFIG." + refname, refname);
}

// Modification time and size of every file config() reads for refname, in
// a fixed order; a missing file gives a fixed placeholder.
string RefMachine::fileStamp(const string& path)
{
  struct stat st;
  if (stat(path.c_str(), &st) != 0) return "-|";
#ifdef __linux__
  const long nsec = (long)st.st_mtim.tv_nsec;
#else
  const long nsec = 0;  // MinGW and macOS spell it differently
#endif
  char buf[96];
  snprintf(buf, sizeof buf, "%lld.%ld:%lld|", (long long)st.st_mtime,
           nsec, (long long)st.st_size);
  return buf;
}

static string configStamp(const string& refname)
{
  string stamp;
  std::vector<Ecce::SiteLayer> layers = Ecce::siteConfigLayers(refname);
  for (size_t i = 0; i < layers.size(); i++) {
    const string files[2] = {layers[i].dir + "Machines",
                             layers[i].dir + "CONFIG." + refname};
    for (const string& f : files)
      stamp += f + "=" + RefMachine::fileStamp(f);
  }
  return stamp;
}

string RefMachine::tablesStamp()
{
  string stamp;
  std::vector<Ecce::SiteLayer> layers = Ecce::siteConfigLayers();
  for (size_t i = 0; i < layers.size(); i++) {
    const string f = layers[i].dir + (layers[i].user ? "MyMachines" : "Machines");
    stamp += f + "=" + fileStamp(f);
  }
  return stamp;
}

// Whether every machine file can be read to the end.  parseFile() ends the
// program on a short line, which a file caught half-written would do.
static bool tablesReadable()
{
  bool haveSite = false;
  std::vector<Ecce::SiteLayer> layers = Ecce::siteConfigLayers();
  for (size_t i = 0; i < layers.size(); i++) {
    const string f = layers[i].dir + (layers[i].user ? "MyMachines" : "Machines");
    ifstream file(f.c_str());
    if (!file) continue;
    if (!layers[i].user) haveSite = true;
    LineReader reader(file);
    string line;
    while (reader.getLine(line)) {
      StringTokenizer next(line, "\t");
      for (int field = 0; field < 8; field++)
        if (next.next().empty()) {
          fprintf(stderr, "ecce: %s has an incomplete line; the machines read "
                  "before are kept\n", f.c_str());
          return false;
        }
    }
  }
  return haveSite;
}

map<string,string> RefMachine::config(const string& refname)
{
  map<string,string> merged;
  if (refname.empty())
    return merged;

  // The code bar asks for every code on every machine at each selection;
  // reading and parsing the files each time made ~2000 opens per click
  // (#1237). The cache is kept while none of the files has changed.
  static std::map<string, std::pair<string, map<string,string> > > cache;
  static std::mutex lock;
  std::lock_guard<std::mutex> guard(lock);
  const string stamp = configStamp(refname);
  auto hit = cache.find(refname);
  if (hit != cache.end() && hit->second.first == stamp)
    return hit->second.second;

  string site = siteConfigPath(refname);
  if (!site.empty())
    ConfigFile::mergeFile(site, merged);
  ConfigFile::mergeFile(
      Ecce::siteConfigLayers(refname)[0].dir + "CONFIG." + refname, merged);
  cache[refname] = std::make_pair(stamp, merged);
  return merged;
}

unsigned long RefMachine::memoryPerCoreMB(const map<string,string>& config,
                                          unsigned long queueMemMB,
                                          unsigned long procs, string& from)
{
  // Slurm's unit letters; a bare number is MB.
  static const std::regex perCpu("^[ \\t]*#SBATCH[ \\t]+--mem-per-cpu[= ]([0-9]+)([KkMmGgTt]?)");
  for (const auto& kv : config) {
    std::istringstream lines(kv.second);
    string line;
    while (std::getline(lines, line)) {
      std::smatch m;
      if (!std::regex_search(line, m, perCpu)) continue;
      double mb = atof(m[1].str().c_str());
      const char u = m[2].str().empty() ? 'M' : (char)toupper(m[2].str()[0]);
      if (u == 'K') mb /= 1024; else if (u == 'G') mb *= 1024; else if (u == 'T') mb *= 1024 * 1024;
      from = "the job script header (--mem-per-cpu=" + m[1].str() + m[2].str() + ")";
      return (unsigned long)mb;
    }
  }
  if (queueMemMB > 0 && queueMemMB < (unsigned long)INT_MAX && procs > 0) {
    from = "the queue's memory limit (" + std::to_string(queueMemMB) + " MB for " +
           std::to_string(procs) + (procs == 1 ? " core)" : " cores)");
    return queueMemMB / procs;
  }
  return 0;
}

static bool findConfig(const map<string,string>& cfg, const char* key,
                       string& value)
{
  string lkey;
  StringConverter::toLower(key, lkey);
  map<string,string>::const_iterator it = cfg.find(lkey);
  if (it == cfg.end())
    return false;
  value = it->second;
  return true;
}

string RefMachine::configFile(const string& refname)
{
  string configName = siteConfigPath(refname);
  SFile testfile1(configName.c_str());
  if (configName.empty() || !testfile1.exists()) {
    configName = Ecce::siteConfigLayers(refname)[0].dir + "CONFIG." + refname;

    SFile testfile2(configName.c_str());
    if (!testfile2.exists())
      configName = "";
  }
  return configName;
}

string RefMachine::exePath(const string& code, const string& refname,
                           const string& vendor, const string& model)
{
  string ret = "";
  findConfig(RefMachine::config(refname), code.c_str(), ret);

  if (ret=="" && vendor!="") {
    string tryAgain = vendor;
    if (model != "")
      tryAgain += "." + model;

    // Vendor and model files are named like machines (CONFIG.VENDOR.MODEL),
    // so config() reads them too.
    string tryUpper;
    (void)StringConverter::toUpper(tryAgain, tryUpper);
    findConfig(RefMachine::config(tryUpper), code.c_str(), ret);
  }

  return ret;
}

string RefMachine::shellPath(void) const
{
  return shellPathFor(RefMachine::config(refname()));
}

string RefMachine::shellPathFor(const map<string,string>& config)
{
  string path = "/bin:/usr/sbin:/sbin:/usr/X11R6/bin:/usr/bin/X11";

  string xdir, pdir, qdir;
  if (findConfig(config, "xappsPath", xdir))
    path.insert(0, xdir + ":");

  // Configs name either the directory or the program itself, and a
  // directory can be called python too: add both. The shell skips a PATH
  // entry that is not a directory. perlPath from an old config is still
  // added, as it is only a PATH entry.
  for (const char* key : { "perlPath", "pythonPath" }) {
    if (!findConfig(config, key, pdir)) continue;
    string::size_type slash = pdir.rfind('/');
    if (slash != string::npos && slash > 0 &&
        (pdir.compare(slash + 1, 4, "perl") == 0 ||
         pdir.compare(slash + 1, 6, "python") == 0))
      path.insert(0, pdir.substr(0, slash) + ":");
    path.insert(0, pdir + ":");
  }

  if (findConfig(config, "qmgrPath", qdir))
    path.insert(0, qdir + ":");


  return path;
}

string RefMachine::libPath(void) const
{
  string path = "";

  map<string,string> config = RefMachine::config(refname());

  string libdir;
  if (findConfig(config, "libPath", libdir))
    path = libdir;

  return path;
}

string RefMachine::sourceFile(void) const
{
  string file = "";

  map<string,string> config = RefMachine::config(refname());

  string source;
  if (findConfig(config, "sourceFile", source))
    file = source;

  return file;
}

string RefMachine::shell(void) const
{
  // "bash" by default so that no machine needs csh or tcsh installed.
  // csh/tcsh stays an option ("shell: csh" in the machine's CONFIG file) for
  // an account whose source file is written for it; ECCE only uses this
  // shell to run that file.
  string shell = "bash";

  map<string,string> config = RefMachine::config(refname());

  string tmp;
  if (findConfig(config, "shell", tmp))
    shell = tmp;

  return shell;
}

string RefMachine::frontendMachine(void) const
{
  string machine = "";

  map<string,string> config = RefMachine::config(refname());

  string front;
  if (findConfig(config, "frontendMachine", front))
    machine = front;

  return machine;
}

string RefMachine::frontendBypass(void) const
{
  string bypass = "";

  map<string,string> config = RefMachine::config(refname());

  string front;
  if (findConfig(config, "frontendBypass", front))
    bypass = front;

  return bypass;
}


string RefMachine::allocationCommand(void) const
{
  map<string,string> config = RefMachine::config(refname());

  string cmnd;
  if (findConfig(config, "allocationCommand", cmnd))
    return cmnd;
  return "";
}


bool RefMachine::isSameDomain(void) const
{
  bool sameDomain = false;

  string whereami = "";
  struct utsname _uname;
  if (uname(&_uname) != -1)
    whereami = _uname.nodename;

#ifdef _WIN32
  char fqdn[256];
  DWORD fqdnLen = sizeof(fqdn);
  if (GetComputerNameExA(ComputerNameDnsFullyQualified, fqdn, &fqdnLen)) {
    string mymachine = fqdn;
#else
  struct hostent* host = gethostbyname(whereami.c_str());
  if (host != NULL) {
    string mymachine = host->h_name;
#endif

    char* mymachinestr = strdup((char*)mymachine.c_str());
    char* machinestr = strdup((char*)fullname().c_str());

    // strange little bit of logic to compare the last two dot-separated
    // parts of machine and mymachine
    char* domstr = strrchr(machinestr, '.');
    if (domstr != NULL) {
      domstr--;
      while (domstr!=NULL && *domstr!='.' && domstr!=machinestr)
        domstr--;
      if (domstr != NULL) {
        char* mydomstr = strrchr(mymachinestr, '.');
        if (mydomstr != NULL) {
          mydomstr--;
          while (mydomstr!=NULL && *mydomstr!='.' && mydomstr!=mymachinestr)
            mydomstr--;
          if (mydomstr != NULL)
            sameDomain = strcmp(domstr, mydomstr)==0;
        }
      }
    }

    free(mymachinestr);
    free(machinestr);
  }

  return sameDomain;
}


bool RefMachine::singleConnect(void) const
{
  bool single = false;

  map<string,string> config = RefMachine::config(refname());

  string connect;
  if (findConfig(config, "singleConnect", connect)) {
    if (connect=="true" || connect=="TRUE" || connect=="True" ||
        connect=="yes" || connect=="YES" || connect=="Yes")
      single = true;
    else if (connect=="false" || connect=="FALSE" || connect=="False" ||
        connect=="no" || connect=="NO" || connect=="No")
      single = false;
    else {
      single = !RefMachine::isSameDomain();
    }
  }

  return single;
}


bool RefMachine::checkScratch(void) const
{
  bool check = true;

  map<string,string> config = RefMachine::config(refname());

  string scratch;
  if (findConfig(config, "checkScratch", scratch)) {
    if (scratch=="false" || scratch=="FALSE" || scratch=="False" ||
        scratch=="no" || scratch=="NO" || scratch=="No")
      check = false;
  }

  return check;
}


bool RefMachine::noRemoteAccess(void) const
{
  bool noAccess = false;

  map<string,string> config = RefMachine::config(refname());

  string value;
  if (findConfig(config, "noRemoteAccess", value)) {
    if (value=="true" || value=="TRUE" || value=="True" ||
        value=="yes" || value=="YES" || value=="Yes")
      noAccess = true;
  }

  return noAccess;
}


bool RefMachine::userSubmit(void) const
{
  bool user = false;

  map<string,string> config = RefMachine::config(refname());

  string submit;
  if (findConfig(config, "userSubmit", submit)) {
    if (submit=="true" || submit=="TRUE" || submit=="True" ||
        submit=="yes" || submit=="YES" || submit=="Yes")
      user = true;
  }

  return user;
}

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Accessor for list of queues.
//    Caller is responsible for deleting memory
//    Caller Must Check for Null Return Value.
//  Implementation
//    Request the queue list of names from the QueueManager class based
//    upon the machine name for the RefMachine instance.
//
///////////////////////////////////////////////////////////////////////////////
vector<string*>* RefMachine::queues(void) const
{
  vector<string*>* result = (vector<string*>*)0;
  const QueueManager* queueMgr = QueueManager::lookup(p_refname.c_str());
  if (queueMgr != (const QueueManager*)0) {
    ESQHDict* queues = (ESQHDict*)queueMgr->queues();
    if (queues!=(ESQHDict*)0 && queues->size()>0) {
      result =  new vector<string*>();
      ESQHDictIter iter = queues->begin();
      while (iter != queues->end()) {
        result->push_back(new string((*iter).second->name()));
        iter++;
      }
    }
  }
  return result;
}

string RefMachine::launchOptions(void) const
{
  return p_options;
}

vector<string>* RefMachine::remshells(void) const
{
  vector<string>* result = 
                       new vector<string>();
  string remshells = p_remshells;
  string token;
  StringTokenizer next(remshells);
  while (!(token = next.next(":")).empty()) {
    token = sshFamilyName(token);
    if (find(result->begin(), result->end(), token) == result->end())
      result->push_back(token);
  }

  return result;
}

// sshpass and ssh/ftp were separate choices once; every machine is reached
// with plain ssh now, and a machine saved with either reads back as ssh.
string RefMachine::sshFamilyName(const string& shell)
{
  return (shell == "sshpass" || shell == "ssh/ftp") ? string("ssh") : shell;
}

vector<string>* RefMachine::codes(void) const
{
  vector<string>* result = new vector<string>();
  string codes = p_codes;
  string token;
  StringTokenizer next(codes, ":");
  while (!(token = next.next()).empty())
    result->push_back(token);

  return result;
}

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Check to See that the Values Are Part of the Known RefMachine.
//
///////////////////////////////////////////////////////////////////////////////
bool RefMachine::hasRemShell(const string& remShell) const
{
  bool result = false;
  vector<string>* remoteShells = remshells();
  if (remoteShells != (vector<string>*)0) {
    vector<string>::iterator it;
    it = find(remoteShells->begin(), remoteShells->end(), remShell);
    if (it != remoteShells->end()) result = true;
  }
  return result;
}

bool RefMachine::hasCode(const string& code) const
{
  bool result = false;
  vector<string>* codies = codes();
  if (codies != (vector<string>*)0) {
    vector<string>::iterator it;
    it = find(codies->begin(), codies->end(), code);
    if (it != codies->end()) result = true;
  }
  return result;
}

// The line of the code's .edml with <BuiltInProgram>, empty without one.
static string builtInElement(const string& code)
{
  static std::mutex guard;
  static std::map<string, string> known;
  std::lock_guard<std::mutex> lock(guard);
  auto it = known.find(code);
  if (it == known.end()) {
    std::ifstream file(Ecce::codeFile(Ecce::CodeCap, code + ".edml"));
    string found;
    for (string line; found.empty() && std::getline(file, line);)
      if (line.find("<BuiltInProgram") != string::npos) found = line;
    it = known.emplace(code, found).first;
  }
  return it->second;
}

// Codes shipped with ECCE itself run on the machine ECCE runs on without any
// registration.  A code says so in its .edml with <BuiltInProgram>; the three
// names are those from before that element, whose installed packs lack it.
bool RefMachine::bundledCode(const string& code, const string& refname)
{
  if (refname != "localhost" || code.empty()) return false;
  if (code == "ECCE-QM" || code == "ECCE-MD" || code == "ECCE-PW") return true;
  return !builtInElement(code).empty();
}

bool RefMachine::ownProgramWhen(const string& code, string& setting, string& program)
{
  const string line = builtInElement(code);
  const string mark = "<BuiltInProgram when=\"";
  const string::size_type at = line.find(mark);
  if (at == string::npos) return false;
  const string::size_type from = at + mark.size(), quote = line.find('"', from);
  const string::size_type close = line.find('>', quote);
  const string::size_type end = line.find('<', from);
  if (quote == string::npos || close == string::npos || end == string::npos ||
      end < close + 1) return false;
  setting = line.substr(from, quote - from);
  program = line.substr(close + 1, end - close - 1);
  return true;
}

string RefMachine::ownProgramCheck(const string& code)
{
  const string line = builtInElement(code);
  const string mark = " check=\"";
  const string::size_type at = line.find(mark);
  if (at == string::npos) return "";
  const string::size_type from = at + mark.size();
  return line.substr(from, line.find('"', from) - from);
}

bool RefMachine::offersCode(const string& code) const
{
  if (bundledCode(code, refname())) return true;
  // The Machines line is a snapshot of the paths when the machine was
  // saved; a code added to CONFIG.<refname> later is just as runnable.
  if (hasCode(code) || !RefMachine::exePath(code, refname()).empty()) return true;
  string setting, program;
  return ownProgramWhen(code, setting, program) &&
         config(refname()).count(program) > 0;
}

bool RefMachine::hasQueue(const string& queue) const
{
  bool result = false;
  vector<string*>* refQueues= queues();
  if (refQueues != (vector<string*>*)0) {
    vector<string*>::iterator it;
    it = find(refQueues->begin(), refQueues->end(), (string*)&queue);
    if (it != refQueues->end()) result = true;
  }
  return result;
}

// --------------------------
// Protected Member Functions
// --------------------------

// ---------- Encapsulated Behavior ----------
///////////////////////////////////////////////////////////////////////////////
//
//  Description
//    Private Default Constructor Used During Loading.
//
///////////////////////////////////////////////////////////////////////////////
RefMachine::RefMachine(void)
{ }

RefMachine::RefMachine(const string& refname)
{
  std::lock_guard<std::recursive_mutex> guard(s_tables);
  enforce_initialization();
  validate_and_assign(refname);
}

RefMachine::RefMachine(const RefMachine& refMachine)
{
  std::lock_guard<std::recursive_mutex> guard(s_tables);
  enforce_initialization();
  validate_and_assign(refMachine.refname());
}

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//    Value-Based Assignment Operator
//
///////////////////////////////////////////////////////////////////////////////
RefMachine& RefMachine::operator=(const RefMachine& refMachine)
{
  refname(refMachine.refname().c_str());
  fullname(refMachine.fullname().c_str());
  vendor(refMachine.vendor().c_str());
  model(refMachine.model().c_str());
  proctype(refMachine.proctype().c_str());
  nodes(refMachine.nodes());
  proccount(refMachine.proccount());
  remshells(refMachine.remshellsString().c_str());
  codes(refMachine.codesString().c_str());

  return (*this);
}

///////////////////////////////////////////////////////////////////////////////
//
//  Description
//    Private Modifiers Used During Loading.
//
///////////////////////////////////////////////////////////////////////////////
void RefMachine::refname(const char* refname)
{ p_refname = refname; }
void RefMachine::fullname(const char* fullname)
{ p_fullname = fullname; }
void RefMachine::vendor(const char* vendor)
{ p_vendor = vendor; }
void RefMachine::model(const char* model)
{ p_model = model; }
void RefMachine::proctype(const char* proctype)
{ p_proctype = proctype; }
void RefMachine::nodes(unsigned int nodes)
{ p_nodes = nodes; }
void RefMachine::proccount(unsigned int value)
{ p_proccount = value; }
void RefMachine::remshells(const char* remshells)
{
  if (strcmp(remshells, "na") != 0)
    p_remshells = remshells;
}
void RefMachine::codes(const char* codes)
{
  if (strcmp(codes, "na") != 0)
    p_codes = codes;
}


// Host names are case-insensitive: macOS's uname gives "Name-MacBook.local"
// while the resolver, and so the registered name, gives "name-macbook.local".
static bool sameHost(const string& a, const string& b)
{
  return a.size() == b.size() && strcasecmp(a.c_str(), b.c_str()) == 0;
}


RefMachine* RefMachine::fullLookup(const string& fullname)
{
  std::lock_guard<std::recursive_mutex> guard(s_tables);
  enforce_initialization();

  int idx;
  for (idx=0; idx<s_fullname_list->size() &&
              !sameHost((*s_fullname_list)[idx], fullname); idx++);

  RefMachine *tempRefMachine = (RefMachine*)0;
  if (idx < s_fullname_list->size()) {
    tempRefMachine = new RefMachine((*s_refname_list)[idx]);
  }

  return tempRefMachine;
}


RefMachine* RefMachine::abbrevLookup(const string& abbrevname)
{
  std::lock_guard<std::recursive_mutex> guard(s_tables);
  enforce_initialization();

  int idx = 0;
  for (; idx<s_fullname_list->size() &&
         !(sameHost((*s_fullname_list)[idx], abbrevname) ||
         ((*s_fullname_list)[idx].length()>abbrevname.length() &&
          sameHost((*s_fullname_list)[idx].substr(0,abbrevname.length()), abbrevname) &&
          (*s_fullname_list)[idx][abbrevname.length()]=='.')); idx++);

  RefMachine *tempRefMachine = (RefMachine*)0;
  if (idx < s_fullname_list->size())
    tempRefMachine = new RefMachine((*s_refname_list)[idx]);

  return tempRefMachine;
}


RefMachine* RefMachine::refLookup(const string& refname)
{
  std::lock_guard<std::recursive_mutex> guard(s_tables);
  enforce_initialization();

  int idx;
  for (idx=0; idx<s_refname_list->size() &&
              (*s_refname_list)[idx]!=refname; idx++);

  RefMachine *tempRefMachine = (RefMachine*)0;
  if (idx < s_refname_list->size()) {
    tempRefMachine = new RefMachine(refname);
  } else {
    for (idx=0; idx<s_fullname_list->size() &&
                (*s_fullname_list)[idx]!=refname; idx++);

    if (idx < s_fullname_list->size()) {
      tempRefMachine = new RefMachine((*s_refname_list)[idx]);
    }
  }

  return tempRefMachine;
}

vector<string>* RefMachine::referenceNames(const machineContextEnum& context)
{
  vector<string> *result;

  std::lock_guard<std::recursive_mutex> guard(s_tables);
  enforce_initialization(context);

  result = new vector<string>();
  *result = *s_refname_list;

  return result;
}

// ------------------------
// Private Member Functions
// ------------------------

void RefMachine::parseFile(ifstream& inFile, bool skipLocalhost)
{
  LineReader reader(inFile);
  string rwline, token;
  bool found;
  int pos;

  while (reader.getLine(rwline)) {
    StringTokenizer next(rwline,"\t");

    // Name
    token = next.next();
    EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
    // localhost is the client, whatever a server publishes (#192)
    if (skipLocalhost && token == "localhost") continue;
    found = false;
    if (s_refname_list != (vector<string>*)0) {
      vector<string>::iterator it;
      it = find(s_refname_list->begin(), s_refname_list->end(), token);
      if (it != s_refname_list->end()) found = true;
    }

    if (!found) {
      s_refname_list->push_back(token);

      // Machine
      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
      s_fullname_list->push_back(token);

      // Platform (vendor, model, processor)
      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
      s_vendor_list->push_back(token);

      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
      s_model_list->push_back(token);

      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
      s_proctype_list->push_back(token);

    //  The field within the Machines (or MyMachines) file is of the form
    //  procs:nodes.  The value of procs per node is calculated as needed
    //  (by seperate program entities) from procs and nodes.

      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
      pos = token.find(":");

        if (pos != string::npos)
        {
            string s1 = token.substr(0, pos);
            string s2 = token.substr(pos + 1);

            s_proccount_list->push_back((unsigned int)atoi(s1.c_str()));
            s_nodes_list->push_back((unsigned int)atoi(s2.c_str()));
        }
        else
        {
            s_proccount_list->push_back((unsigned int)atoi(token.c_str()));
            s_nodes_list->push_back(1);
        }

        // localhost is this computer: its core count is read from the
        // hardware, not from the file (#436).  A server's own localhost row
        // is skipped for clients above, so only this host's count is used.
        if (s_refname_list->back() == "localhost")
            s_proccount_list->back() = CpuCores::logical();


      // Remote Shell Support
      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
      s_remshells_list->push_back(token);

      // Computational Codes Available on Machine
      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_FATAL,rwline);
      s_codes_list->push_back(token);

      // Applicable launch options
      token = next.next();
      EE_RT_ASSERT(!token.empty(),EE_WARNING,rwline);
      s_options_list->push_back(token);
    }
  }

  inFile.close();
}

///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//  Creates a Single Transient Instance of the RefMachine Class
//  May produce errors and returns status
//
//  Implementation
//  The reference machine data is loaded from a text file.  It is not
//  harmful to initalize more than once.
//
///////////////////////////////////////////////////////////////////////////////
bool RefMachine::initialize(const machineContextEnum& context)
{
  bool ret = false;

  if (s_refname_list != (vector<string>*)0) {
    s_refname_list->clear(); delete s_refname_list;
    s_fullname_list->clear(); delete s_fullname_list;
    s_vendor_list->clear(); delete s_vendor_list;
    s_model_list->clear(); delete s_model_list;
    s_proctype_list->clear(); delete s_proctype_list;
    s_nodes_list->clear(); delete s_nodes_list;
    s_proccount_list->clear(); delete s_proccount_list;
    s_remshells_list->clear(); delete s_remshells_list;
    s_codes_list->clear(); delete s_codes_list;
    s_options_list->clear(); delete s_options_list;
  }

  s_refname_list = new vector<string>();
  s_fullname_list = new vector<string>();
  s_vendor_list = new vector<string>();
  s_model_list = new vector<string>();
  s_proctype_list = new vector<string>();
  s_nodes_list = new vector<unsigned int>();
  s_proccount_list =new vector<unsigned int>();
  s_remshells_list = new vector<string>();
  s_codes_list = new vector<string>();
  s_options_list = new vector<string>();

  // Highest layer first, so the first entry with a name wins and a machine
  // comes whole from one layer.
  bool haveSite = false;
  std::vector<Ecce::SiteLayer> layers = Ecce::siteConfigLayers();
  for (size_t i = 0; i < layers.size(); i++) {
    const Ecce::SiteLayer& layer = layers[i];
    if (layer.user ? context == RefMachine::siteMachines
                   : context == RefMachine::userMachines)
      continue;
    ifstream file((layer.dir + (layer.user ? "MyMachines" : "Machines")).c_str());
    if (!file) continue;
    ret = true;
    if (!layer.user) haveSite = true;
    parseFile(file, layer.fromServer);
  }
  if (context != RefMachine::userMachines) {
    EE_RT_ASSERT(haveSite, EE_FATAL, "Unable to load Machine information");
  }

  return ret;
}


///////////////////////////////////////////////////////////////////////////////
//  man
//
//  Description
//  Validates the new machine against the reference data set.  If
//  the name is not valid, EE_INVALID_MACHINE is put on the queue
//  and the state is not changed.
//
///////////////////////////////////////////////////////////////////////////////
bool RefMachine::validate_and_assign(const string& refname)
{
  bool ret = false;

  int idx;
  for (idx=0; idx<s_refname_list->size() &&
              (*s_refname_list)[idx]!=refname;idx++);

  if (idx < s_refname_list->size()) {
    p_refname = refname;
    p_fullname = (*s_fullname_list)[idx];
    p_vendor = (*s_vendor_list)[idx];
    p_model = (*s_model_list)[idx];
    p_proctype = (*s_proctype_list)[idx];
    p_nodes = (*s_nodes_list)[idx];
    p_proccount = (*s_proccount_list)[idx];
    p_remshells = (*s_remshells_list)[idx];
    p_codes = (*s_codes_list)[idx];
    p_options = (*s_options_list)[idx];

    ret = true;
  }
  else {
    ErrMsg().message("EE_UNKNOWN_MACHINE", EE_WARNING, WHERE, refname.c_str());
  }

  return ret;
}


///////////////////////////////////////////////////////////////////////////////
//
//  Description
//    Guarantee the Initialization of Our Transient Static Dictionary
//
///////////////////////////////////////////////////////////////////////////////
void RefMachine::enforce_initialization(const machineContextEnum& context)
{
  //  RELOAD WHEN THE CONTEXT CHANGES, not only the first time.
  //
  //  The tables were loaded once and never again, so whichever caller
  //  asked first decided what the entire process could see. The
  //  Register Machines tool asks for the USER's machines, which loads
  //  MyMachines and nothing else -- and on a fresh install there is
  //  no MyMachines, so the tables came up empty and stayed empty.
  //
  //  Every later lookup then failed against tables that had never
  //  been given the site file, including the "localhost" that
  //  QueueMgr builds a QueueManager for out of siteconfig/Queues:
  //
  //      Assertion (result) failed localhost   (QueueMgr.C:361)
  //
  //  which is issue #149, and is why copying the Queues file into
  //  the user's directory changed nothing: the queues were never the
  //  problem, the machine table was.
  //  Read again too when a file changed on disk: a machine added by hand or
  //  by another program needs no restart (#1492).
  static string loadedStamp;
  const string stamp = tablesStamp();
  if (s_refname_list==(vector<string>*)0 ||
      p_markUpdateFlag ||
      p_loadedContext != context ||
      stamp != loadedStamp) {
    if (s_refname_list == (vector<string>*)0 || p_loadedContext != context ||
        tablesReadable())
      RefMachine::initialize(context);
    loadedStamp = stamp;
    p_loadedContext = context;
    p_markUpdateFlag = false;
  }
}

void RefMachine::markUpdateUserPrefs(void)
{
  p_markUpdateFlag = true;
}


// ---------- Friends ----------
ostream& operator<<(ostream& os, const RefMachine& refMachine)
{
  os << "[RefMachine<";
  os << refMachine.refname() << ",";
  os << "," << refMachine.refname();
  os << "," << refMachine.fullname();
  os << "," << refMachine.vendor();
  os << "," << refMachine.model();
  os << "," << refMachine.proctype();
  os << "," << refMachine.nodes();
  os << "," << refMachine.proccount();

  vector<string>* list = refMachine.remshells();
  unsigned int index;
  os << endl << "<";
  for (index = 0; index < list->size(); index++) {
    os << (*list)[index] << ",";
  }
  os << ">";

  const vector<string*>* queuelist = refMachine.queues();
  if (queuelist != 0) {
    os << endl << "<";
    for (index = 0; index < queuelist->size(); index++) {
      os << *(*queuelist)[index] << ",";
    }
    os << ">";
  }

  vector<string>* list2 = refMachine.codes();
  os << endl << "<";
  for (index = 0; index < list2->size(); index++) {
    os << (*list2)[index] << ",";
  }
  os << ">";

  os << ">]" << endl;
  return os;
}

bool RefMachine::p_markUpdateFlag=false;
RefMachine::machineContextEnum
    RefMachine::p_loadedContext = RefMachine::allMachines;
