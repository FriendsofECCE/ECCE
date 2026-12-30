// Driver for tests/launch: create a calculation on the data server, launch
// it through the real Launch class, and report its state and properties.
// It mirrors WxLauncher::saveJob()/buildArgs()/launchCalc() without the GUI.
//
//   launchjob create <parentURL> <name> <resourceType> <deckFile> <deckName>
//                    <machine> <runDir> <user>            prints the calc URL
//                    [queue=Q] [nodes=N] [procs=P] [threads=T] [wall="D H:M"] [mem=MB]
//                    [code=<JCode name>] [xyz=<file>|pdb=<file>] [gui=<SetupParams>]
//                    [theory=<category>:<name>] [runtype=<name>]
//                                 the Calculation Editor's stored theory and run type
//                                 (theory=SE:GFN2-xTB runtype=Geometry); gui= holds the details
//                                 batch settings, as the launcher's queue controls set them;
//                                 code and structure as the Calculation Editor's save stores
//                                 them (the Builder's orbital views need both)
//                                 [annotation=TEXT]: the calculation's Annotation field
//                                 LAUNCHJOB_ACCOUNT in the environment sets the account at launch
//   launchjob gromacsstudy <parentURL> <name>
//                                 a project <name>-project holding a GROMACS MD study <name> with an Optimize, an Equilibrate and a
//                                 Dynamics task chained as the Organizer's New menu chains
//                                 them; prints the study's and the tasks' URLs, one a line
//   launchjob gromacsprepstudy <parentURL> <name> <pdbFile> [ff=F] [water=W] [box=B] [dist=D] [conc=C] [neut=0|1]
//                                 [merge=0|1] [equilibrate] [dynamics] [bare] [unopened] [frag=<pdb>|-]
//                                 a project and a GROMACS MD study with a Prepare task on <pdbFile>
//                                 (stored as its .gmxpdb, the recipe written as the editor
//                                 would) and an Optimize task, plus an Equilibrate with the
//                                 word "equilibrate" and a Dynamics with "dynamics"; "bare" leaves the Prepare without a
//                                 structure or recipe, as New makes it, and "unopened" the steps after it
//                                 without an .mdp; prints the URLs, one a line.
//                                 frag=<pdb> instead of the .gmxpdb stores <pdb> as the Builder's
//                                 save does (MdTask::fragment: the first save is the original
//                                 fragment); frag=- stores the recipe and no structure
//   launchjob gromacsaddprepare <studyURL> <name>
//                                 a bare Prepare appended to the study's chain, as New makes it
//                                 with the last task selected; prints its URL
//   launchjob mdfile <taskURL> <file> [name]
//                                 attach <file> to an MD task's Inputs (as the editor's Inputs page does)
//   launchjob mdmdp <taskURL> [resume]
//                                 write the task's default gromacs.mdp (continuation with "resume") and
//                                 leave it Ready, as the editor's Save does
//   launchjob mdpull <taskURL> <rate> <k>
//                                 the task's model with Na and Cl pulled apart (#762), .mdp rewritten
//   launchjob plan <taskURL>      what Launch Selected makes of the task: "ready" or the reason it is skipped
//   launchjob docksetup <folderURL> <name> <complex.pdb> [setup]
//                                 Docking set-up's Create without the dialog (#1298): the PDB
//                                 split into a receptor and a ligand, both stored as structures
//                                 in the folder, and the Vina calculation made from them.
//                                 Prints the calculation's URL, then "ligand: <atom spec>".
//                                 "setup" also stores Vina's theory and run type, as the
//                                 Calculation Editor's Save does: a deck needs them.
//   launchjob guiget <calcURL> [key ...]
//                                 the calculation's stored settings as key=value lines (all of
//                                 them, in name order, when no key is named; a key it does not
//                                 hold prints key=)
//   launchjob guiset <calcURL> key=value ...
//                                 the same settings written, as the Calculation Editor's Save
//                                 writes them (the Builder's box tool writes the box this way)
//   launchjob apptype <url>       the application and content type of a resource
//   launchjob nwchemmdstudy <parentURL> <name> [frag=<mvm|pdb>] [all]
//                                 the same with an NWChem MD study holding a Prepare and an Optimize task
//   launchjob mdsetup <taskURL> <machine> <runDir> <user> [queue=Q] [nodes=N] [procs=P] [threads=T] [wall="D H:M"] [mem=MB] [annotation=TEXT]
//                                 launch settings for an MD study task made some other
//                                 way (the Organizer's New menu), as the Launcher saves them
//   launchjob setup  <calcURL> <dir> <name.out> [SetupParams] [annotation=TEXT]
//                                 what the Calculation Editor stores: the molecule,
//                                 basis, theory and run type from <dir>/<name>.frag,
//                                 .gbs and .param (as an import reads them), and the
//                                 theory dialogs' values from the SetupParams file;
//                                 leaves the calculation ready; an "annotation:" line in the
//                                 .param is stored as the Annotation, annotation= overrides it
//   launchjob launch <calcURL>                            exit 0 when submitted
//   launchjob kill   <calcURL>                            RunMgmt::terminate, as the Organizer's Kill
//   launchjob killflag <calcURL> [set|clear]              prints whether a kill request is recorded
//   launchjob reason <calcURL>                            runStatusReason and the run log
//   launchjob rerun  <calcURL>                            "Reset for Rerun" (state ready)
//   launchjob jobid  <calcURL>                            prints the job id Launch parsed
//   launchjob state  <calcURL>                            prints the run state
//   launchjob status <calcURL>                            the same with the stalled note (#769)
//   launchjob launchdata <calcURL>                        the stored launch settings, one key=value a line
//   launchjob props  <calcURL>                            one property per line
//   launchjob restart <calcURL> <deckFile> <deckName>     "Reset for Restart", then
//                                                         store the edited deck
//   launchjob catchup                                     session-start catch-up of the
//                                                         calculations waiting for login (#208)
//   launchjob reconnect <calcURL>                         Run Management > Reconnect
//   launchjob machines [code]                             the Launcher's machine list
//                                                         for a code, one name per line
//   launchjob listen <topic> <seconds> <file>             append each message on <topic>
//                                                         to <file>: arrival time, url and
//                                                         "progress", newlines as \n (#284),
//                                                         and "contact" when present
//   launchjob progress <calcURL>                          the stored progress snapshot
//   launchjob contact <calcURL>                           the stored contact state (#284)
//   launchjob checkjob <calcURL>                          Check Job on Machine: its
//                                                         sentences, then "present=" etc.
//   launchjob structure <calcURL>                         the structure ECCE shows for the
//                                                         calculation, as chemsys.mvm text
//
// Credentials arrive as an AuthCache pipe file named by -pipe <file>,
// exactly as ecmd and eccejobmaster receive them.

#include <cstdlib>
#include <cstdio>
#include <unistd.h>
#include <cstring>
#include <ctime>
#ifndef _WIN32
#include <poll.h>
#endif
#include <chrono>
#include <functional>
#include <fstream>
#include <sstream>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "util/JobProgress.H"
#include "comm/JobCatchUp.H"
#include "comm/LaunchBatch.H"
#include "comm/Launch.H"
#include "comm/RunMgmt.H"
#include "comm/RCommand.H"
#include "util/LoginRecord.H"
#include "dsm/CodeFactory.H"
#include "dsm/DockSetupCalc.H"
#include "dsm/EDSIFactory.H"
#include "dsm/GromacsMDModel.H"
#include "dsm/GromacsPrepareModel.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "dsm/OrbitalGuess.H"
#include "dsm/MachinePreferences.H"
#include "dsm/PropertyTask.H"
#include "dsm/Resource.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Session.H"
#include "dsm/TaskJob.H"
#include "dsm/UmbrellaWindows.H"
#include "tdat/Fragment.H"
#include "tdat/LatticeDef.H"
#include "tdat/Queue.H"
#include "tdat/QueueMgr.H"
#include "tdat/RefMachine.H"
#include "dsm/VDoc.H"
#include "util/TDateTime.H"
#include "tdat/AuthCache.H"
#include "tdat/DefaultDavAuth.H"
#include "tdat/GUIValues.H"
#include "dsm/ICalculation.H"
#include "util/Ecce.H"
#include "util/EcceMap.H"
#include "util/EcceURL.H"
#include "util/Preferences.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"
#include "util/TypedFile.H"
#include "util/JMSMessage.H"
#include "util/JMSSubscriber.H"

using namespace std;

static const char* stateName(ResourceDescriptor::RUNSTATE s)
{
  switch (s) {
    case ResourceDescriptor::STATE_CREATED: return "created";
    case ResourceDescriptor::STATE_READY: return "ready";
    case ResourceDescriptor::STATE_SUBMITTED: return "submitted";
    case ResourceDescriptor::STATE_RUNNING: return "running";
    case ResourceDescriptor::STATE_WAITING: return "waiting";
    case ResourceDescriptor::STATE_COMPLETED: return "completed";
    case ResourceDescriptor::STATE_LOADED: return "loaded";
    case ResourceDescriptor::STATE_KILLED: return "killed";
    case ResourceDescriptor::STATE_UNSUCCESSFUL: return "unsuccessful";
    case ResourceDescriptor::STATE_FAILED: return "failed";
    case ResourceDescriptor::STATE_SYSTEM_FAILURE: return "system_failure";
    default: return "illegal";
  }
}

static TaskJob* getTask(const string& url)
{
  Resource* rsc = EDSIFactory::getResource(EcceURL(url));
  return rsc ? dynamic_cast<TaskJob*>(rsc) : 0;
}

//  The Organizer's Annotation field: the same property, stored on the calculation.
static bool setAnnotation(TaskJob* task, const string& text)
{
  if (!task->addProp(VDoc::getEcceNamespace() + ":annotation", text)) {
    cerr << "could not store the annotation" << endl;
    return false;
  }
  return true;
}

static ResourceType* typeNamed(const string& name)
{
  vector<ResourceType*> types = ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t i = 0; i < types.size(); i++)
    if (types[i]->getName() == name) return types[i];
  return 0;
}

static int doCreate(const vector<string>& a)
{
  if (a.size() < 8) { cerr << "create: wrong argument count" << endl; return 2; }
  const string& parentUrl = a[0], &name = a[1], &code = a[2], &deckFile = a[3],
                &deckName = a[4], &machine = a[5], &runDir = a[6], &user = a[7];

  Resource* parent = EDSIFactory::getResource(EcceURL(parentUrl));
  if (!parent) { cerr << "no such parent: " << parentUrl << endl; return 1; }

  ResourceDescriptor& rd = ResourceDescriptor::getResourceDescriptor();
  ResourceType* projType = 0;
  ResourceType* calcType = 0;
  vector<ResourceType*> types = rd.getResourceTypes();
  for (size_t i = 0; i < types.size(); i++) {
    if (types[i]->getName() == "project") projType = types[i];
    if (types[i]->getName() == code) calcType = types[i];
  }
  if (!projType || !calcType) { cerr << "resource types not found" << endl; return 1; }

  Resource* project = parent->createChild(name + "-project", projType);
  if (!project) { cerr << "could not create project" << endl; return 1; }
  //  A GROMACS MD task exists only inside a study.
  if (code.compare(0, 11, "gromacs_md_") == 0) {
    ResourceType* studyType = typeNamed("gromacs_md_study");
    project = studyType ? project->createChild(name + "-study", studyType) : 0;
    if (!project) { cerr << "could not create the study" << endl; return 1; }
  }
  Resource* rsc = project->createChild(name, calcType);
  TaskJob* task = rsc ? dynamic_cast<TaskJob*>(rsc) : 0;
  if (!task) { cerr << "could not create calculation" << endl; return 1; }

  ifstream deck(deckFile.c_str());
  if (!deck || !task->putInputFile(deckName, &deck)) {
    cerr << "could not store input deck" << endl;
    return 1;
  }

  Launchdata ldat;
  ldat.machine = machine;
  ldat.nodes = 1;
  ldat.totalprocs = 1;
  ldat.rundir = runDir;
  ldat.user = user;
  ldat.remoteShell = "ssh";
  ldat.maxwall = "0 0:0";
  for (size_t i = 8; i < a.size(); i++) {
    string::size_type eq = a[i].find('=');
    string k = a[i].substr(0, eq), v = eq == string::npos ? "" : a[i].substr(eq + 1);
    if (k == "queue") ldat.queue = v;
    else if (k == "nodes") ldat.nodes = strtoul(v.c_str(), 0, 10);
    else if (k == "procs") ldat.totalprocs = strtoul(v.c_str(), 0, 10);
    else if (k == "scratch") ldat.scratchdir = v;
    else if (k == "threads") ldat.threads = strtoul(v.c_str(), 0, 10);
    else if (k == "wall") ldat.maxwall = v;
    else if (k == "mem") ldat.maxmemory = strtoul(v.c_str(), 0, 10);
    else if (k == "annotation") { if (!setAnnotation(task, v)) return 1; }
    else if (k == "code") {
      const JCode* jc = CodeFactory::lookup(v.c_str());
      if (!jc || !task->application(jc)) {
        cerr << "could not store the code " << v << endl;
        return 1;
      }
    } else if (k == "theory" || k == "runtype") {
      //  The calls CalcEd::OnSave makes; ecce-series refuses a template without a theory.
      ICalculation *calc = dynamic_cast<ICalculation*>(task);
      string::size_type colon = v.find(':');
      if (k == "theory" && calc && colon != string::npos) {
        TTheory theory(v.substr(0, colon), v.substr(colon + 1));
        if (!calc->theory(&theory)) calc = 0;
      } else if (k == "runtype" && calc) {
        TRunType rt(v, false);
        if (!calc->runtype(rt)) calc = 0;
      } else calc = 0;
      if (!calc) { cerr << "could not store " << a[i] << endl; return 1; }
    } else if (k == "input") {
      // A further input stored under its own file name (an auxiliary input).
      ifstream fin(v.c_str(), std::ios::binary);
      const string base = v.substr(v.find_last_of('/') + 1);
      if (!fin || !task->putInputFile(base, &fin)) {
        cerr << "could not store the input " << v << endl;
        return 1;
      }
    } else if (k == "gui") {
      ifstream fin(v.c_str());
      GUIValues values;
      ICalculation *calc = dynamic_cast<ICalculation*>(task);
      if (!fin || values.load(fin) == 0 || !calc || !calc->guiparams(&values)) {
        cerr << "could not store GUI settings" << endl;
        return 1;
      }
    } else if (k == "xyz" || k == "mvm" || k == "pdb") {
      ifstream fin(v.c_str());
      LatticeDef *latticeToSet = 0;
      Fragment frag;
      PropertyTask* pt = dynamic_cast<PropertyTask*>(task);
      if (fin && k == "xyz") {
        //  An extended xyz with Lattice="9 numbers" makes the structure periodic.
        ifstream again(v.c_str());
        string l1, l2;
        getline(again, l1);
        getline(again, l2);
        string::size_type p = l2.find("Lattice=\"");
        double m[9];
        if (p != string::npos &&
            sscanf(l2.c_str() + p + 9, "%lf %lf %lf %lf %lf %lf %lf %lf %lf", m, m + 1, m + 2,
                   m + 3, m + 4, m + 5, m + 6, m + 7, m + 8) == 9) {
          LatticeDef *cell = new LatticeDef(1, 1, 1, 90, 90, 90);
          cell->assign(MPoint(m[0], m[1], m[2]), MPoint(m[3], m[4], m[5]), MPoint(m[6], m[7], m[8]));
          latticeToSet = cell;
        }
      }
      //  pdb: residues kept, as the Builder's import reads a protein.
      if (!fin || !(k == "mvm" ? frag.restoreMVM(fin)
                    : k == "pdb" ? frag.restorePDB(fin, 1.0, true, 1, " ", true, false, " ", false)
                    : frag.restoreXYZ(fin)) ||
          (latticeToSet && (frag.setLattice(latticeToSet), false)) ||
          !pt || !pt->fragment(&frag)) {
        cerr << "could not store the structure " << v << endl;
        return 1;
      }
    }
    else { cerr << "create: unknown setting " << a[i] << endl; return 2; }
  }
  Jobdata jdata;
  jdata.jobpath = runDir + TempStorage::getJobRunDirectoryPath(task->getURL());
  if (!task->launchdata(ldat) || !task->jobdata(jdata)) {
    cerr << "could not save launch settings" << endl;
    return 1;
  }
  task->setState(ResourceDescriptor::STATE_READY);
  cout << task->getURL().toString() << endl;
  return 0;
}

static int doMdStudy(const vector<string>& a, bool gromacs)
{
  if (a.size() < 2) { cerr << "mdstudy: wrong argument count" << endl; return 2; }
  Resource* parent = EDSIFactory::getResource(EcceURL(a[0]));
  if (!parent) { cerr << "no such parent: " << a[0] << endl; return 1; }
  const string prefix = gromacs ? "gromacs_md_" : "nwchem_md_";
  //  nwchemmdstudy ... frag=<file.mvm|.pdb>: the Prepare's structure, stored as the Builder's save does
  string fragFile;
  for (size_t i = 2; i < a.size(); i++)
    if (a[i].compare(0, 5, "frag=") == 0) fragFile = a[i].substr(5);
  bool allTasks = false;
  for (size_t i = 2; i < a.size(); i++) if (a[i] == "all") allTasks = true;
  ResourceType* studyType = typeNamed(prefix + "study");
  if (!studyType || studyType->getApplicationType() != (gromacs ? "GROMACS" : "MDStudy")) {
    cerr << prefix << "study is not registered" << endl;
    return 1;
  }
  ResourceType* projType = typeNamed("project");
  Resource* project = projType ? parent->createChild(a[1] + "-project", projType) : 0;
  if (!project) { cerr << "could not create the project" << endl; return 1; }
  Resource* study = project->createChild(a[1], studyType);
  Session* session = dynamic_cast<Session*>(study);
  if (!session) { cerr << "could not create the study" << endl; return 1; }
  cout << study->getURL().toString() << endl;
  // an NWChem MD Optimize cannot be a study's first task
  vector<string> names;
  if (gromacs) names = { "optimize", "equilibrate", "dynamics" };
  else names = allTasks ? vector<string>{ "prepare", "optimize", "energy", "dynamics" }
                        : vector<string>{ "prepare", "optimize" };
  for (size_t i = 0; i < names.size(); i++) {
    ResourceType* tt = typeNamed(prefix + names[i]);
    Resource* task = tt ? study->createChild(names[i], tt) : 0;
    if (!task) { cerr << "could not create " << names[i] << endl; return 1; }
    //  as CalcMgr does after createChild: the new task follows the last
    session->addMemberAsTarget(task, 0);
    if (!gromacs && names[i] == "prepare" && !fragFile.empty()) {
      ifstream fin(fragFile.c_str());
      Fragment frag;
      MdTask* md = dynamic_cast<MdTask*>(task);
      bool pdb = fragFile.size() > 4 && fragFile.compare(fragFile.size() - 4, 4, ".pdb") == 0;
      bool read = fin && (pdb ? frag.restorePDB(fin, 1.0, true, 1, " ", true, false, " ", false)
                              : frag.restoreMVM(fin));
      if (!read || !md || !md->fragment(&frag)) {
        cerr << "could not store the fragment " << fragFile << endl;
        return 1;
      }
    }
    cout << task->getURL().toString() << endl;
  }
  return 0;
}

//  What MDEdBase::generateInputFile does: the model through the code's
//  input generator, stored as the task's input.
static bool generateInput(TaskJob* task, ITaskModel& model,
                          const string& generator, const string& inputName)
{
  model.setUrl(task->getURL().toString());
  task->setTaskModel(&model);
  string xml = task->serializeModel(&model);
  string tmp = string(getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp") + "/launchjob-model-" + to_string(getpid()) + ".xml";
  string out = tmp + ".out";
  { ofstream f(tmp.c_str()); f << xml; }
  string cmd = Ecce::scriptCommand(string(Ecce::ecceDataControllersPath()) +
                                   "/" + generator) +
               " < \"" + tmp + "\" > \"" + out + "\"";
  int rc = system(cmd.c_str());
  bool ok = (rc == 0);
  if (ok) {
    ifstream in(out.c_str());
    ok = task->putInputFile(inputName, &in);
  }
  remove(tmp.c_str());
  remove(out.c_str());
  return ok;
}

static int doGromacsAddPrepare(const vector<string>& a)
{
  if (a.size() != 2) { cerr << "gromacsaddprepare: wrong argument count" << endl; return 2; }
  Session* session = dynamic_cast<Session*>(EDSIFactory::getResource(EcceURL(a[0])));
  ResourceType* tt = typeNamed("gromacs_md_prepare");
  Resource* r = session && tt ? session->createChild(a[1], tt) : 0;
  TaskJob* task = r ? dynamic_cast<TaskJob*>(r) : 0;
  if (!task) { cerr << "could not create " << a[1] << endl; return 1; }
  session->addMemberAsTarget(task, 0);
  cout << task->getURL().toString() << endl;
  return 0;
}

//  An empty GROMACS study in its own project: gromacsnewstudy PARENT NAME.
static int doGromacsNewStudy(const vector<string>& a)
{
  if (a.size() != 2) { cerr << "gromacsnewstudy: wrong argument count" << endl; return 2; }
  Resource* parent = EDSIFactory::getResource(EcceURL(a[0]));
  ResourceType* studyType = typeNamed("gromacs_md_study");
  ResourceType* projType = typeNamed("project");
  Resource* project = parent && projType ? parent->createChild(a[1] + "-project", projType) : 0;
  Resource* study = project && studyType ? project->createChild(a[1], studyType) : 0;
  if (!study) { cerr << "could not create the study" << endl; return 1; }
  cout << study->getURL().toString() << endl;
  return 0;
}

static int doGromacsPrepStudy(const vector<string>& a)
{
  if (a.size() < 3) { cerr << "gromacsprepstudy: wrong argument count" << endl; return 2; }
  Resource* parent = EDSIFactory::getResource(EcceURL(a[0]));
  if (!parent) { cerr << "no such parent: " << a[0] << endl; return 1; }
  ResourceType* studyType = typeNamed("gromacs_md_study");
  ResourceType* projType = typeNamed("project");
  Resource* project = projType ? parent->createChild(a[1] + "-project", projType) : 0;
  if (!studyType || !project) { cerr << "could not create the project" << endl; return 1; }
  Session* session = dynamic_cast<Session*>(project->createChild(a[1], studyType));
  if (!session) { cerr << "could not create the study" << endl; return 1; }
  cout << session->getURL().toString() << endl;

  GromacsPrepareModel pm;
  bool equilibrate = false, dynamics = false, bare = false, unopened = false;
  string fragFile;
  for (size_t i = 3; i < a.size(); i++) {
    string::size_type eq = a[i].find('=');
    string k = a[i].substr(0, eq), v = eq == string::npos ? "" : a[i].substr(eq + 1);
    if (k == "ff") pm.forceField(v);
    else if (k == "water") pm.waterModel(v);
    else if (k == "box") pm.boxType(v);
    else if (k == "dist") pm.boxDistance(atof(v.c_str()));
    else if (k == "conc") pm.ionConcentration(atof(v.c_str()));
    else if (k == "neut") pm.neutralise(v != "0");
    else if (k == "merge") pm.mergeChains(v == "1");
    else if (k == "equilibrate") equilibrate = true;
    else if (k == "dynamics") dynamics = true;
    else if (k == "bare") bare = true;
    else if (k == "unopened") unopened = true;
    else if (k == "frag") fragFile = v;
    else { cerr << "gromacsprepstudy: unknown setting " << a[i] << endl; return 2; }
  }

  vector<string> names = { "prepare", "optimize" };
  if (equilibrate) names.push_back("equilibrate");
  if (dynamics) names.push_back("dynamics");
  for (size_t i = 0; i < names.size(); i++) {
    ResourceType* tt = typeNamed("gromacs_md_" + names[i]);
    Resource* r = tt ? session->createChild(names[i], tt) : 0;
    TaskJob* task = r ? dynamic_cast<TaskJob*>(r) : 0;
    if (!task) { cerr << "could not create " << names[i] << endl; return 1; }
    session->addMemberAsTarget(task, 0);
    if (names[i] == "prepare" && bare) {
      //  as New makes it: the editor writes the recipe when it opens
    } else if (names[i] == "prepare") {
      //  the source structure, attached as the editor will
      ifstream pdb(a[2].c_str());
      string tail = a[2].substr(a[2].find_last_of('/') + 1);
      tail = tail.substr(0, tail.find_last_of('.')) + ".gmxpdb";
      if (fragFile == "-") {
        // recipe only: a Prepare whose editor was saved before any structure
      } else if (!fragFile.empty()) {
        ifstream fin(fragFile.c_str());
        Fragment frag;
        MdTask* md = dynamic_cast<MdTask*>(task);
        if (!fin || !md || !frag.restorePDB(fin, 1.0, true, 1, " ", true, false, " ")
            || !md->fragment(&frag)) {
          cerr << "could not store the fragment " << fragFile << endl;
          return 1;
        }
      } else if (!pdb || !task->putInputFile(tail, &pdb)) {
        cerr << "could not store the source structure" << endl;
        return 1;
      }
      if (!generateInput(task, pm, "md.gmxprep", "gromacs.gmxprep")) {
        cerr << "could not write the recipe" << endl;
        return 1;
      }
      task->setState(ResourceDescriptor::STATE_READY);
    } else if (!unopened) {
      ResourceDescriptor::CONTENTTYPE ct = names[i] == "optimize"
          ? ResourceDescriptor::CT_MDOPTIMIZE : names[i] == "dynamics"
          ? ResourceDescriptor::CT_MDDYNAMICS : ResourceDescriptor::CT_MDEQUILIBRATE;
      GromacsMDModel mm(ct);
      if (!generateInput(task, mm, "md.gmxtask", "gromacs.mdp")) {
        cerr << "could not write the .mdp of " << names[i] << endl;
        return 1;
      }
      task->setState(ResourceDescriptor::STATE_READY);
    }
    cout << task->getURL().toString() << endl;
  }
  return 0;
}

static int doMdSetup(const vector<string>& a)
{
  if (a.size() < 4) { cerr << "mdsetup: wrong argument count" << endl; return 2; }
  TaskJob* task = getTask(a[0]);
  if (!task) { cerr << "not a calculation: " << a[0] << endl; return 1; }
  Launchdata ldat;
  ldat.machine = a[1];
  ldat.nodes = 1;
  ldat.totalprocs = 1;
  ldat.rundir = a[2];
  ldat.user = a[3];
  ldat.remoteShell = "ssh";
  ldat.maxwall = "0 0:0";
  //  The same keys as create: without a queue, Launch Selected skips the task.
  for (size_t i = 4; i < a.size(); i++) {
    string::size_type eq = a[i].find('=');
    string k = a[i].substr(0, eq), v = eq == string::npos ? "" : a[i].substr(eq + 1);
    if (k == "queue") ldat.queue = v;
    else if (k == "nodes") ldat.nodes = strtoul(v.c_str(), 0, 10);
    else if (k == "procs") ldat.totalprocs = strtoul(v.c_str(), 0, 10);
    else if (k == "scratch") ldat.scratchdir = v;
    else if (k == "threads") ldat.threads = strtoul(v.c_str(), 0, 10);
    else if (k == "wall") ldat.maxwall = v;
    else if (k == "mem") ldat.maxmemory = strtoul(v.c_str(), 0, 10);
    else if (k == "annotation") { if (!setAnnotation(task, v)) return 1; }
    else { cerr << "mdsetup: unknown option " << a[i] << endl; return 2; }
  }
  Jobdata jdata;
  jdata.jobpath = a[2] + TempStorage::getJobRunDirectoryPath(task->getURL());
  if (!task->launchdata(ldat) || !task->jobdata(jdata)) {
    cerr << "could not save launch settings" << endl;
    return 1;
  }
  return 0;
}

static int doMdFile(const vector<string>& a)
{
  if (a.size() < 2) { cerr << "mdfile: wrong argument count" << endl; return 2; }
  TaskJob* task = getTask(a[0]);
  if (!task) { cerr << "not a calculation: " << a[0] << endl; return 1; }
  ifstream in(a[1].c_str());
  const string name = a.size() > 2 ? a[2] : a[1].substr(a[1].find_last_of('/') + 1);
  if (!in || !task->putInputFile(name, &in)) { cerr << "could not store " << name << endl; return 1; }
  return 0;
}

static int doMdMdp(const vector<string>& a)
{
  if (a.empty()) { cerr << "mdmdp: wrong argument count" << endl; return 2; }
  TaskJob* task = getTask(a[0]);
  if (!task) { cerr << "not a calculation: " << a[0] << endl; return 1; }
  GromacsMDModel mm(task->getContentType());
  if (a.size() > 1 && a[1] == "resume" && mm.getDynamicsModel())
    mm.getDynamicsModel()->setResumeOpt(true);
  if (!generateInput(task, mm, "md.gmxtask", "gromacs.mdp")) {
    cerr << "could not write the .mdp" << endl;
    return 1;
  }
  task->setState(ResourceDescriptor::STATE_READY);
  return 0;
}

//  The model of a pull run: Na and Cl pulled apart at <rate> nm/ps with
//  spring constant <k>, input regenerated (#762).
static int doMdPull(const vector<string>& a)
{
  if (a.size() < 3) { cerr << "mdpull: wrong argument count" << endl; return 2; }
  TaskJob* task = getTask(a[0]);
  if (!task) { cerr << "not a calculation: " << a[0] << endl; return 1; }
  GromacsMDModel mm(task->getContentType());
  task->getTaskModel(mm);
  InteractionModel* im = mm.getInteractionModel();
  if (!im) { cerr << "no interaction model" << endl; return 1; }
  GromacsRun run = im->getGromacsRun();
  run.groups = "Na = NA\nCl = CL";
  run.pull = true;
  run.pullGroup1 = "Na";
  run.pullGroup2 = "Cl";
  run.pullRate = atof(a[1].c_str());
  run.pullK = atof(a[2].c_str());
  im->setGromacsRun(run);
  if (!generateInput(task, mm, "md.gmxtask", "gromacs.mdp")) {
    cerr << "could not write the .mdp" << endl;
    return 1;
  }
  task->setState(ResourceDescriptor::STATE_READY);
  return 0;
}

static int doPlan(const vector<string>& a)
{
  TaskJob* task = a.empty() ? 0 : getTask(a[0]);
  if (!task) { cerr << "not a calculation" << endl; return 1; }
  LaunchBatch::Plan p = LaunchBatch::plan(task, LaunchBatch::Target());
  cout << (p.ready ? string("ready") : p.problem) << endl;
  return 0;
}

static void buildArgs(TaskJob* task, EcceMap& kv)
{
  TypedFile f;
  task->getDataFile(JCode::PRIMARY_INPUT, f);      kv["##input##"] = f.name();
  task->getDataFile(JCode::PARSE_OUTPUT, f);       kv["##parse##"] = f.name();
  task->getDataFile(JCode::PRIMARY_OUTPUT, f);     kv["##output##"] = f.name();
  task->getDataFile(JCode::PROPERTY_OUTPUT, f);    kv["##property##"] = f.name();
  task->getDataFile(JCode::AUXILIARY_OUTPUT, f);   kv["##auxiliary##"] = f.name();
  kv["##title##"] = task->getName();
  //  The names of an MD task's output files, as WxLauncher::buildArgs gives them
  MdTask* md = dynamic_cast<MdTask*>(task);
  if (md != 0) {
    kv["##output_frag##"] = md->getOutputFragmentName();
    kv["##restart##"] = md->getRestartName();
    kv["##md_output##"] = md->getMdOutputName();
    kv["##topology##"] = md->getTopologyName();
  }
  Launchdata ldat = task->launchdata();
  kv["##numProcs##"] = StringConverter::toString((int)ldat.totalprocs);
  kv["##numNodes##"] = StringConverter::toString((int)ldat.nodes);
  kv["##threads##"] = StringConverter::toString((int)(ldat.threads > 0 ? ldat.threads : 1));
  kv["##runDir##"] = task->jobdata().jobpath;
  kv["##priority##"] = "";
  //  WxLauncher sets these only for a machine whose options include Q/AA/MM/TL.
  if (!ldat.queue.empty()) {
    kv["##queue##"] = ldat.queue;
    if (getenv("LAUNCHJOB_ACCOUNT")) kv["##account_no##"] = getenv("LAUNCHJOB_ACCOUNT");
    kv["##maxmemory##"] = StringConverter::toString((size_t)ldat.maxmemory);
    int days = 0, hours = 0, mins = 0;
    char buf[32];
    sscanf(ldat.maxwall.c_str(), "%d %d:%d:00", &days, &hours, &mins);
    hours += days*24;
    sprintf(buf, "%d:%d:00", hours, mins);
    kv["##wall_clock_time##"] = buf;
    sprintf(buf, "%d", days*86400 + hours*3600 + mins*60);
    kv["##wall_clock_seconds##"] = buf;
    sprintf(buf, "%d:%d", hours, mins);
    kv["##wall_clock_hrmin##"] = buf;
  }
}

static int doLaunch(const string& url)
{
  TaskJob* task = getTask(url);
  if (!task) { cerr << "not a calculation: " << url << endl; return 1; }
  // As the Organizer's Launch: the run directory follows this calculation's
  // URL, never a job_path copied from another calculation.
  if (!LaunchBatch::storeRunDirectory(task)) {
    cerr << "could not store the run directory" << endl;
    return 1;
  }
  EcceMap kv;
  buildArgs(task, kv);
  cout << "files: input=" << kv["##input##"] << " output=" << kv["##output##"]
       << " parse=" << kv["##parse##"] << endl;

  Launch launch(task, kv, true);
  if (!launch.settingsNote().empty()) cout << "settings: " << launch.settingsNote() << endl;
  bool valid = true;
  while (valid && !launch.done()) {
    cout << "launch: " << launch.description() << endl;
    valid = launch.nextOperation();
    //  The Launcher asks; here LAUNCHJOB_WARNING=cancel answers Cancel and
    //  anything else Launch anyway.
    if (valid && !launch.launchWarning().empty()) {
      cout << "launch warning: " << launch.launchWarning() << endl;
      launch.clearLaunchWarning();
      const char *answer = getenv("LAUNCHJOB_WARNING");
      if (answer && string(answer) == "cancel") {
        cerr << "launch cancelled" << endl;
        launch.removeStaging();
        return 1;
      }
    }
    if (!valid) cerr << "launch failed: " << launch.message() << endl;
    else if (!launch.message().empty()) cout << "  " << launch.message() << endl;
    else if (!launch.info().empty()) cout << "  " << launch.info() << endl;
  }
  if (!launch.done()) return 1;
  cout << "state after launch: " << stateName(task->getState()) << endl;
  cout << "run directory: " << task->jobdata().jobpath << endl;
  return 0;
}

static int doSetup(const vector<string>& a)
{
  if (a.size() < 3) { cerr << "setup: <calcURL> <dir> <name.out> [SetupParams]" << endl; return 2; }
  TaskJob* task = getTask(a[0]);
  if (!task) { cerr << "not a calculation: " << a[0] << endl; return 1; }
  vector<string> rest(a.begin() + 3, a.end());
  string annotation;
  bool haveAnnotation = false;
  for (size_t i = 0; i < rest.size();) {
    if (rest[i].compare(0, 11, "annotation=") == 0) {
      annotation = rest[i].substr(11);
      haveAnnotation = true;
      rest.erase(rest.begin() + i);
    } else i++;
  }
  //  import() removes the .param, so the line is read first.
  if (!haveAnnotation) {
    string root = a[1] + "/" + a[2];
    size_t dot = root.find_last_of('.');
    if (dot != string::npos) root = root.substr(0, dot);
    Preferences param(root + ".param", true);
    haveAnnotation = param.isValid() && param.getString("annotation", annotation);
  }
  try {
    string message = task->import(a[1], a[2]);
    if (!message.empty()) cout << message << endl;
  } catch (EcceException& ex) {
    cerr << "setup failed: " << ex.what() << endl;
    return 1;
  }
  if (haveAnnotation && !setAnnotation(task, annotation)) return 1;
  if (!rest.empty()) {
    ifstream in(rest[0].c_str());
    GUIValues values;
    ICalculation* calc = dynamic_cast<ICalculation*>(task);
    if (!in || values.load(in) == 0 || !calc || !calc->guiparams(&values)) {
      cerr << "setup: cannot store the values in " << rest[0] << endl;
      return 1;
    }
  }
  task->setState(ResourceDescriptor::STATE_READY);
  return 0;
}

static ofstream* listenOut = 0;

static void listenMCB(JMSMessage& msg)
{
  const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
  string text = msg.getProperty("progress"), esc;
  for (char c : text) {
    if (c == '\n') esc += "\\n";
    else esc += c;
  }
  char at[32];
  snprintf(at, sizeof at, "%lld.%03lld", ms / 1000, ms % 1000);
  *listenOut << at << "\t" << msg.getProperty("url") << "\t" << esc;
  const string contact = msg.getProperty("contact");
  if (!contact.empty()) *listenOut << "\tcontact=" << contact;
  *listenOut << endl;
}

// Subscribes as the Organizer does and records what arrives.
static int doListen(const vector<string>& a)
{
  if (a.size() != 3) { cerr << "listen: <topic> <seconds> <file>" << endl; return 2; }
  ofstream out(a[2].c_str(), ios::app);
  listenOut = &out;
  JMSSubscriber sub("LaunchJobListen");
  if (!sub.subscribe(a[0].c_str(), listenMCB, false) || !sub.startSubscriber()) {
    cerr << "listen: could not subscribe" << endl;
    return 1;
  }
  out << "# listening" << endl;
#ifdef _WIN32
  cerr << "listen: not on Windows" << endl;
  return 2;
#else
  const time_t end = time(0) + atoi(a[1].c_str());
  while (time(0) < end) {
    struct pollfd p = {sub.getSocketID(), POLLIN, 0};
    if (p.fd < 0) return 1;
    if (poll(&p, 1, 500) > 0) sub.processMessage();
  }
  return 0;
#endif
}

// What CalcMgr::resetForRestart() does, then the user's edited input deck.
static int doRestart(const vector<string>& a)
{
  if (a.size() != 3) { cerr << "restart: <calcURL> <deckFile> <deckName>" << endl; return 2; }
  TaskJob* task = getTask(a[0]);
  if (!task) { cerr << "not a calculation: " << a[0] << endl; return 1; }
  if (!task->resetForRestart()) { cerr << "resetForRestart failed" << endl; return 1; }
  ifstream deck(a[1].c_str());
  if (!deck || !task->putInputFile(a[2], &deck)) {
    cerr << "could not store input deck" << endl;
    return 1;
  }
  return 0;
}

int main(int argc, char** argv)
{
  Ecce::initialize();
  DefaultDavAuth authhandler;
  EDSIFactory::addAuthEventListener(&authhandler);

  vector<string> a;
  string pipe;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "-pipe") && i + 1 < argc) pipe = argv[++i];
    else a.push_back(argv[i]);
  }
  if (a.empty()) { cerr << "usage: launchjob [-pipe file] create|launch|state|props ..." << endl; return 2; }
  if (!pipe.empty()) AuthCache::getCache().pipeIn(pipe);

  const string mode = a[0];
  a.erase(a.begin());
  if (mode == "sweeptmp") {   // the Organizer's start-up sweep (#924)
    cout << TempStorage::sweepStale(a.empty() ? 3 : atoi(a[0].c_str())) << endl;
    return 0;
  }
  if (mode == "create") return doCreate(a);
  if (mode == "restart") return doRestart(a);
  if (mode == "guess" && a.size() == 2) {
    //  What "Duplicate with Final Orbitals" does after the copy is made.
    TaskJob* target = getTask(a[0]);
    TaskJob* source = getTask(a[1]);
    if (!target || !source) { cerr << "not a calculation" << endl; return 1; }
    string why;
    if (!OrbitalGuess::attach(target, source, why)) { cerr << why << endl; return 1; }
    return 0;
  }
  if (mode == "dup3" && a.size() == 1) {
    //  CalcMgr::OnDuplicate3Click without the GUI: copy, reset, attach.
    //  Prints the copy's URL.
    TaskJob* source = getTask(a[0]);
    if (!source) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    EcceURL copyUrl(a[0]);
    if (!source->copy(copyUrl)) { cerr << source->messages() << endl; return 1; }
    TaskJob* dup = getTask(copyUrl.toString());
    if (!dup) { cerr << "copy is not a calculation" << endl; return 1; }
    dup->resetForRerun(ResourceDescriptor::STATE_CREATED);
    string why;
    //  DUP3_NO_ATTACH: leave the attaching to a later "guess" call.
    if (getenv("DUP3_NO_ATTACH") == 0 &&
        !OrbitalGuess::attach(dup, source, why)) { cerr << why << endl; return 1; }
    cout << copyUrl.toString() << endl;
    return 0;
  }
  if (mode == "uncreate" && a.size() == 1) {
    //  What a regenerated deck does first: back to created, inputs removed.
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    return t->resetForRerun(ResourceDescriptor::STATE_CREATED) ? 0 : 1;
  }
  if (mode == "available" && a.size() == 1) {
    TaskJob* t = getTask(a[0]);
    string why;
    cout << (OrbitalGuess::available(t, why) ? "yes" : "no: " + why) << endl;
    return 0;
  }
  if (mode == "guesscompat" && a.size() == 2) {
    TaskJob *task = getTask(a[0]);
    ICalculation *calc = dynamic_cast<ICalculation*>(task);
    if (!calc) return 1;
    Fragment *frag = calc->fragment();
    GUIValues *settings = calc->guiparams();
    if (!frag || frag->numAtoms() < 2) { delete frag; delete settings; return 1; }
    // Change only in memory: exercise the editor's live compatibility check.
    if (a[1] == "atom") frag->atomRef(0)->atomicNumber(6);
    if (a[1] == "order") {
      const short z = frag->atomRef(0)->atomicNumber();
      frag->atomRef(0)->atomicNumber(frag->atomRef(1)->atomicNumber());
      frag->atomRef(1)->atomicNumber(z);
    }
    if (a[1] == "position") {
      const double *xyz = frag->atomRef(0)->coordinates();
      frag->atomRef(0)->coordinates(xyz[0] + 0.1, xyz[1], xyz[2]);
    }
    if (a[1] == "cell") frag->setLattice(new LatticeDef(7, 6, 6, 90, 90, 90));
    if (a[1] == "cutoff" || a[1] == "densitycutoff") {
      GUIValue *v = new GUIValue();
      v->setValue("200");
      settings->set(a[1] == "cutoff" ? "ES.Theory.PW.EcutWfc" : "ES.Theory.PW.EcutRho", v);
    }
    if (a[1] == "basis") {
      GUIValue *v = new GUIValue();
      v->setValue("TZVP-MOLOPT-GTH");
      settings->set("ES.Theory.GPW.BasisLevel", v);
    }
    cout << OrbitalGuess::compatibilityWarning(task, frag, settings) << endl;
    delete frag;
    delete settings;
    return 0;
  }
  if (mode == "hasguess" && a.size() == 1) {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    cout << (t->hasOrbitalGuess() ? "yes" : "no") << " source="
         << OrbitalGuess::sourceName(t) << " basis="
         << OrbitalGuess::sourceBasis(t) << endl;
    return 0;
  }
  if (mode == "setup") return doSetup(a);
  if (mode == "catchup") {
    vector<JobCatchUp::Result> r = JobCatchUp::run();
    for (size_t i = 0; i < r.size(); i++)
      cout << (r[i].ok ? "ok " : "waiting ") << r[i].url << " " << r[i].message << endl;
    cout << "caught up: " << r.size() << endl;
    return 0;
  }
  if (mode == "cancelremote" && a.size() == 1) {
    //  A Cancel while the machine works: the work goes on by itself and must
    //  not touch what the call has returned.
    std::thread worker;
    bool ended = false;
    vector<string> lines;
    const bool ok = JobCatchUp::remoteAction(0, "run", false, "", vector<string>(),
        "sleep 2; echo late", 20, nullptr,
        [&](const string&, const std::function<bool()>& work, bool&) {
          worker = std::thread([&ended, work]() { work(); ended = true; });
          std::this_thread::sleep_for(std::chrono::milliseconds(300));
          return false;
        }, lines, a[0]);
    const size_t told = lines.size();
    if (worker.joinable()) worker.join();
    cout << (!ok && ended && told == 1 && lines.size() == 1 ? "cancelled" : "changed") << " lines="
         << told << "," << lines.size() << " " << (lines.empty() ? "" : lines[0]) << endl;
    return 0;
  }
  if (mode == "machines") {
    vector<MachinePreferences*> items =
        MachinePreferences::itemsForCode(a.empty() ? "" : a[0]);
    for (size_t i = 0; i < items.size(); i++)
      cout << items[i]->getRegisteredMachine()->refname() << endl;
    return 0;
  }
  if (mode == "machinelogin" && a.size() == 4) {   // asked saved user shell
    Launchdata saved;
    saved.machine = a[1];
    saved.user = a[2];
    saved.remoteShell = a[3];
    RCommandLogin login;
    string why;
    if (!JobCatchUp::loginForMachine(a[0], login, why, &saved)) cout << why << endl;
    else cout << login.user << "@" << login.machine << " " << login.remShell << endl;
    return 0;
  }
  if (mode == "login" && a.size() == 2) {   // host user
    RCommand login(a[0], "ssh", "sh", a[1]);
    cout << LoginRecord::read(a[0], a[1]).text() << endl;
    return 0;
  }
  if (mode == "queues") {
    // Each line of stdin names a machine; answers in one running program.
    string name;
    const Queue *kept = 0;
    while (getline(std::cin, name)) {
      const QueueManager *qm = QueueManager::lookup(name);
      cout << name << " registered=" << (MachinePreferences::lookup(name) != 0)
           << " scheduler=" << (qm ? qm->queueMgrName() : "none") << " queues=";
      if (qm && qm->queues())
        for (const auto& q : *qm->queues()) {
          cout << q.first << ",";
          if (!kept) kept = q.second;
        }
      cout << " kept=" << (kept ? kept->name() : "-");
      const string problem = QueueManager::problem(name);
      if (!problem.empty()) cout << " problem=" << problem;
      cout << endl;
    }
    return 0;
  }
  if (mode == "listen") return doListen(a);
  if (mode == "mdsetup") return doMdSetup(a);
  if (mode == "mdfile") return doMdFile(a);
  if (mode == "mdmdp") return doMdMdp(a);
  if (mode == "mdpull") return doMdPull(a);
  if (mode == "plan") return doPlan(a);
  if (mode == "gromacsstudy") return doMdStudy(a, true);
  if (mode == "gromacsnewstudy") return doGromacsNewStudy(a);
  if (mode == "gromacsaddprepare") return doGromacsAddPrepare(a);
  if (mode == "gromacsprepstudy") return doGromacsPrepStudy(a);
  if (mode == "apptype" && a.size() == 1) {
    Resource* r = EDSIFactory::getResource(EcceURL(a[0]));
    ResourceType* t = r ? r->getDescriptor() : 0;
    if (!t) { cerr << "no such resource: " << a[0] << endl; return 1; }
    cout << t->getApplicationType() << " " << t->getContentType() << " "
         << t->getName() << endl;
    return 0;
  }
  if (mode == "nwchemmdstudy") return doMdStudy(a, false);
  if (mode == "killflag" && a.size() >= 1) {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    if (a.size() > 1) return t->killRequested(a[1] == "set") ? 0 : 1;
    cout << (t->killRequested() ? "set" : "clear") << endl;
    return 0;
  }
  // For an MD task no stored file is this structure: it is put together on reading.
  if (mode == "docksetup" && a.size() >= 3) {
    const DockSetupCalc::Complex c = DockSetupCalc::splitComplex(a[2]);
    if (!c.found) { cerr << "no split: " << c.why << endl; return 1; }
    EcceURL folder(a[0]);
    Fragment rec, lig;
    std::istringstream rs(c.receptorPdb), ls(c.ligandPdb);
    //  Both halves bonded, as the dialog restores them (#1419).
    if (!rec.restorePDB(rs, 1.0, true, 1, " ", true, false, " ", false) ||
        !lig.restorePDB(ls, 1.0, true, 1, " ", true, false, " ", false)) {
      cerr << "the split structures could not be read" << endl;
      return 1;
    }
    string why;
    const string ru = DockSetupCalc::storeStructure(folder, a[1] + "-receptor", rec, why);
    const string lu = DockSetupCalc::storeStructure(folder, a[1] + "-ligand", lig, why);
    if (ru.empty() || lu.empty()) { cerr << "not stored: " << why << endl; return 1; }
    const DockSetupCalc::Made m = DockSetupCalc::create(folder, a[1], ru, lu);
    if (!m.ok) { cerr << m.why << endl; return 1; }
    //  Docking set-up leaves the theory to the Calculation Editor; "setup" asks for
    //  the calls its Save makes, so that the result is a template and not a stub.
    if (a.size() > 3 && a[3] == "setup") {
      ICalculation *calc = dynamic_cast<ICalculation*>(getTask(m.url));
      TTheory theory("SE", "Vina");
      TRunType rt("Docking (Vina)", false);
      if (!calc || !calc->theory(&theory) || !calc->runtype(rt)) {
        cerr << "the template could not be set up" << endl;
        return 1;
      }
    }
    cout << m.url << endl << "ligand: " << m.ligandAtoms << endl;
    return 0;
  }
  if ((mode == "guiget" || mode == "guiset") && a.size() >= 1) {
    ICalculation* calc = dynamic_cast<ICalculation*>(getTask(a[0]));
    if (!calc) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    GUIValues* g = calc->guiparams();
    if (!g) g = new GUIValues;
    int rc = 0;
    if (mode == "guiget") {
      if (a.size() == 1) {
        //  GUIValues is a std::map, so it is already in key order.
        for (GUIValues::const_iterator i = g->begin(); i != g->end(); ++i)
          cout << i->first << "=" << i->second->getValueAsString() << endl;
      } else {
        for (size_t i = 1; i < a.size(); i++) {
          GUIValue* v = g->get(a[i]);
          cout << a[i] << "=" << (v ? v->getValueAsString() : string()) << endl;
        }
      }
    } else {
      for (size_t i = 1; i < a.size(); i++) {
        const size_t eq = a[i].find('=');
        if (eq == string::npos) { cerr << "not key=value: " << a[i] << endl; rc = 2; break; }
        const string key = a[i].substr(0, eq);
        GUIValue v;
        if (GUIValue* old = g->get(key)) v = *old;
        v.m_key = key;
        if (v.m_type.empty()) v.m_type = "text_input";
        v.m_sensitive = true;
        v.m_write = true;
        v.setValue(a[i].substr(eq + 1));
        g->set(key, new GUIValue(v));
      }
      if (rc == 0 && !calc->guiparams(g)) { cerr << "not stored" << endl; rc = 1; }
    }
    delete g;
    return rc;
  }
  if (mode == "structure" && a.size() == 1) {
    PropertyTask* t = dynamic_cast<PropertyTask*>(getTask(a[0]));
    Fragment frag;
    if (!t || !t->getFragment(frag)) { cerr << "no structure: " << a[0] << endl; return 1; }
    return frag.dumpMVM(cout) ? 0 : 1;
  }
  // A stored metadata value such as ecce:annotation ("props" lists results only).
  if (mode == "meta" && a.size() == 2) {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    cout << t->getProp(VDoc::getEcceNamespace() + ":" + a[1]) << endl;
    return 0;
  }
  if (mode == "setmeta" && a.size() == 3) {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    return t->addProp(VDoc::getEcceNamespace() + ":" + a[1], a[2]) ? 0 : 1;
  }
  if (mode == "setstate" && a.size() == 2) {
    //  The stored state a job monitor would leave.
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    int found = -1;
    for (int i = 0; i <= (int)ResourceDescriptor::STATE_SYSTEM_FAILURE; i++)
      if (stateName((ResourceDescriptor::RUNSTATE)i) == a[1]) found = i;
    if (found < 0) { cerr << "no such state: " << a[1] << endl; return 1; }
    return t->setState((ResourceDescriptor::RUNSTATE)found) ? 0 : 1;
  }
  if (a.size() != 1) { cerr << mode << ": needs a calculation URL" << endl; return 2; }
  if (mode == "launch") return doLaunch(a[0]);
  if (mode == "reconnect") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    string msg;
    bool ok = JobCatchUp::reconnect(t, msg);
    cout << msg << endl;
    return ok ? 0 : 1;
  }
  if (mode == "kill") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    cout << RunMgmt::terminate(t) << endl;
    return 0;
  }
  if (mode == "reason") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    cout << t->getProp(VDoc::getEcceNamespace() + ":runStatusReason") << endl;
    cout << t->joblog() << endl;
    return 0;
  }
  if (mode == "delete") {
    //  As the Organizer's Delete: ask the resource first, remove only if it allows.
    Resource* r = EDSIFactory::getResource(EcceURL(a[0]));
    if (!r) { cerr << "no such resource: " << a[0] << endl; return 1; }
    bool allowed = false;
    string msg;
    r->getDeleteMessage(allowed, msg);
    if (!allowed) { cout << "refused: " << msg << endl; return 1; }
    cout << (r->remove() ? "deleted" : "not deleted") << endl;
    return 0;
  }
  if (mode == "rerun") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    //  As the Organizer's Reset for Rerun.
    bool ok = false;
    string kept;
    if (!UmbrellaWindows::resetKeeping(t, &ok, &kept)) ok = t->resetForRerun();
    if (!kept.empty()) cout << kept << endl;
    return ok ? 0 : 1;
  }
  if (mode == "names") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    EcceMap kv;
    buildArgs(t, kv);
    cout << "files: input=" << kv["##input##"] << " output=" << kv["##output##"]
         << " parse=" << kv["##parse##"] << endl;
    return 0;
  }
  if (mode == "progress") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    cout << t->getProp(VDoc::getEcceNamespace() + ":progress") << endl;
    return 0;
  }
  if (mode == "contact") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    cout << t->getProp(VDoc::getEcceNamespace() + ":contact") << endl;
    return 0;
  }
  if (mode == "checkjob") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    RunMgmt::MachineCheck c = RunMgmt::checkOnMachine(t);
    for (const string& l : c.describe()) cout << l << endl;
    cout << "reached=" << c.reached << " present=" << c.present
         << " outputTime=" << c.outputTime << " machineNow=" << c.machineNow
         << " status=" << (c.status.empty() ? "-" : c.status) << endl;
    return c.reached ? 0 : 1;
  }
  if (mode == "dates") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    // Stored value, then as the Organizer shows it with its default.
    string dates[2] = {t->getStartDate(), t->getCompletionDate()};
    const char* names[2] = {"start", "completion"};
    for (int i = 0; i < 2; i++) {
      string shown;
      if (!dates[i].empty())
        shown = TDateTime(dates[i]).toString(TDateTime::AmericanLocale,
                  TDateTime::withSeconds(TDateTime::HM24));
      cout << names[i] << ": " << dates[i] << endl;
      cout << "shown " << names[i] << ": " << shown << endl;
    }
    return 0;
  }
  if (mode == "jobid") {
    TaskJob* t = getTask(a[0]);
    if (!t) { cerr << "not a calculation: " << a[0] << endl; return 1; }
    cout << t->jobdata().jobid << endl;
    return 0;
  }

  TaskJob* task = getTask(a[0]);
  if (!task) { cerr << "not a calculation: " << a[0] << endl; return 1; }
  if (mode == "state") { cout << stateName(task->getState()) << endl; return 0; }
  if (mode == "status") {
    // The state as a person reads it: a running job whose output stopped
    // growing carries the job store's note (#769).
    string line = stateName(task->getState());
    JobProgress p;
    if (task->getState() == ResourceDescriptor::STATE_RUNNING &&
        p.parse(task->getProp(VDoc::getEcceNamespace() + ":progress")) &&
        p.stalled() > 0)
      line = JobProgress::stalledText(p.stalled());
    cout << line << endl;
    return 0;
  }
  if (mode == "launchdata") {
    Launchdata l = task->launchdata();
    cout << "machine=" << l.machine << "\nqueue=" << l.queue << "\nprocs=" << l.totalprocs
         << "\nnodes=" << l.nodes << "\nwall=" << l.maxwall << "\nmemory=" << l.maxmemory
         << "\nrundir=" << l.rundir << "\nprofile=" << l.profile
         << "\naccount=" << l.account << "\ngpus=" << l.gpus
         << "\ngputype=" << l.gpuType << endl;
    return 0;
  }
  if (mode == "props") {
    PropertyTask* pt = dynamic_cast<PropertyTask*>(task);
    if (!pt) { cerr << "not a property task" << endl; return 1; }
    vector<string> names = pt->propertyNames();
    for (size_t i = 0; i < names.size(); i++) cout << names[i] << endl;
    return 0;
  }
  cerr << "unknown mode " << mode << endl;
  return 2;
}
