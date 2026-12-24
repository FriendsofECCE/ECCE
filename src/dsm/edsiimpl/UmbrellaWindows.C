#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "dsm/UmbrellaWindows.H"
#include "dsm/EDSIFactory.H"
#include "dsm/GromacsMDModel.H"
#include "dsm/MdTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "dsm/Session.H"
#include "dsm/TaskJob.H"
#include "tdat/DynamicsModel.H"
#include "tdat/InteractionModel.H"
#include "util/InvalidException.H"
#include "util/Ecce.H"
#include "util/Spawn.H"
#include "util/EcceURL.H"
#include "util/Filesystem.H"
#include "util/MiniJson.H"
#include "util/SFile.H"
#include "util/TempStorage.H"
#include "dsm/JCode.H"
#include "util/TypedFile.H"
#include <unistd.h>
#include "dsm/VDoc.H"

using std::string;
using std::vector;

string UmbrellaWindows::propName(const char *what)
{
  return VDoc::getEcceNamespace() + ":umbrella." + what;
}

static ResourceType *typeNamed(const string& name)
{
  vector<ResourceType*> types =
      ResourceDescriptor::getResourceDescriptor().getResourceTypes();
  for (size_t i = 0; i < types.size(); i++)
    if (types[i]->getName() == name) return types[i];
  return 0;
}

static string readFile(const string& path)
{
  std::ifstream in(path.c_str(), std::ios::binary);
  std::ostringstream all;
  all << in.rdbuf();
  return all.str();
}

//  The editor's Save writes the .mdp (md.gmxtask, then ai.gromacs) and sets
//  Ready; windows are many, so the same is done here and they can be launched
//  with Launch Selected without opening each one.
static bool writeInput(MdTask *task, GromacsMDModel& model, string *why)
{
  const JCode *codecap = task->application();
  string gen;
  if (codecap) codecap->get_string("TaskInputGenerator", gen);
  const string inputFile = codecap ? codecap->getCodeFile(JCode::PRIMARY_INPUT).name() : "";
  if (gen.empty() || inputFile.empty()) {
    if (why) *why = "no input generator for " + task->getName();
    return false;
  }
  SFile *in = TempStorage::getTempFile();
  SFile *out = TempStorage::getTempFile();
  {
    std::ofstream o(in->path().c_str());
    o << task->serializeModel(&model);
  }
  Spawn::Options o;
  o.inputFile = in->path();
  o.outputFile = out->path();
  o.err = Spawn::CAPTURE;
  const Spawn::Result run = Spawn::run(
      Spawn::script(Ecce::codeFile(Ecce::CodeParsers, gen)), o);
  bool ok = run.ok();
  if (ok) {
    std::ifstream ifs(out->path().c_str());
    ok = task->putInputFile(inputFile, &ifs);
  }
  if (ok) task->setState(ResourceDescriptor::STATE_READY);
  else if (why) {
    const string line = run.err.substr(0, run.err.find_first_of("\r\n"));
    *why = "the input of " + task->getName() + " could not be generated" +
           (line.empty() ? string() : ": " + line);
  }
  in->remove(); delete in;
  out->remove(); delete out;
  return ok;
}

//  One window task: linked after `from`, the pull task's model with no
//  pull, and the window's structure when it has one of its own.
static MdTask *makeTask(Session *session, ResourceType *type, MdTask *from,
                        MdTask *pull, const string& name, int steps,
                        bool resume, const UmbrellaWindows::Window& w,
                        const string& groBytes, const string& role,
                        string *why)
{
  Resource *made = session->createChild(name, type);
  MdTask *task = dynamic_cast<MdTask*>(made);
  if (!task) { if (why) *why = "could not create " + name; return 0; }
  try {
    session->addMemberAsTarget(task, from);
  } catch (InvalidException& ex) {
    task->remove();
    if (why) *why = string("could not link ") + name + ": " + ex.what();
    return 0;
  }
  //  The model comes from the pull task, not from `from`: the equilibration
  //  task's own values would otherwise reach the production one by way of
  //  the study's defaults, but the pull settings must be the pull task's.
  GromacsMDModel model(task->getContentType());
  pull->getTaskModel(model);
  //  The input generator reads the task type from the model's URL.
  model.setUrl(task->getURL().toString());
  if (InteractionModel *im = model.getInteractionModel()) {
    GromacsRun run = im->getGromacsRun();
    run.pullRate = 0;
    run.pullInit = w.target;
    im->setGromacsRun(run);
  }
  if (DynamicsModel *dm = model.getDynamicsModel()) {
    dm->setEquilibrationSteps(0);
    dm->setDataSteps(steps);
    dm->setResumeOpt(resume);
  }
  task->setTaskModel(&model);

  if (!groBytes.empty()) {
    char fname[64];
    snprintf(fname, sizeof fname, "window_%02d.gro", w.number);
    std::istringstream in(groBytes);
    if (!task->putInputFile(fname, &in)) {
      if (why) *why = "the structure could not be stored on " + name;
      return 0;
    }
  }
  task->launchdata(pull->launchdata());
  if (!writeInput(task, model, why)) return 0;

  char num[16];
  snprintf(num, sizeof num, "%d", w.number);
  char dist[32];
  snprintf(dist, sizeof dist, "%.4f", w.target);
  //  Its name only: windows and pull run share a study, which may be moved.
  task->addProp(UmbrellaWindows::propName("pull"),
                pull->getURL().getFilePathTail());
  task->addProp(UmbrellaWindows::propName("window"), num);
  task->addProp(UmbrellaWindows::propName("role"), role);
  task->addProp(UmbrellaWindows::propName("distance"), dist);
  return task;
}

bool UmbrellaWindows::create(MdTask *pull, const vector<Window>& found,
                             int eqSteps, int prodSteps,
                             vector<string> *names, string *why)
{
  Session *session = pull ? pull->getSession() : 0;
  if (!session) { if (why) *why = "the pull run is not in a study"; return false; }
  if (pull->getApplicationType() != ResourceDescriptor::AT_GROMACS ||
      pull->getContentType() != ResourceDescriptor::CT_MDDYNAMICS) {
    if (why) *why = "not a GROMACS Dynamics task";
    return false;
  }
  ResourceType *eqType = typeNamed("gromacs_md_equilibrate");
  ResourceType *prodType = typeNamed("gromacs_md_dynamics");
  if (!eqType || !prodType) {
    if (why) *why = "the GROMACS task types are not registered";
    return false;
  }
  const string base = pull->getURL().getFilePathTail();
  //  Windows added later (to fill a gap in the PMF) continue the numbering,
  //  so that they do not collide with the names of the first batch.
  vector<Window> windows = found;
  int last = 0;
  for (const string role : { "eq", "prod" })
    for (Resource *r : tasks(pull, role))
      last = std::max(last, atoi(r->getProp(propName("window")).c_str()));
  for (size_t i = 0; i < windows.size(); i++) windows[i].number = last + 1 + (int)i;
  for (size_t i = 0; i < windows.size(); i++) {
    const Window& w = windows[i];
    const string groBytes = readFile(w.groFile);
    if (groBytes.empty()) {
      if (why) *why = "cannot read " + w.groFile;
      return false;
    }
    char tag[16];
    snprintf(tag, sizeof tag, "-w%02d", w.number);
    MdTask *prev = pull;
    MdTask *eq = 0;
    if (eqSteps > 0) {
      eq = makeTask(session, eqType, pull, pull, base + tag + "-eq", eqSteps,
                    false, w, groBytes, "eq", why);
      if (!eq) return false;
      if (names) names->push_back(eq->getURL().getFilePathTail());
      prev = eq;
    }
    //  Production continues from the equilibration's structure and
    //  velocities; with none, it starts from the window structure itself.
    MdTask *prod = makeTask(session, prodType, prev, pull, base + tag,
                            prodSteps, eq != 0, w, eq ? string() : groBytes,
                            "prod", why);
    if (!prod) return false;
    if (names) names->push_back(prod->getURL().getFilePathTail());
  }
  session->saveLinkbase();
  return true;
}

//  The study's links (pull -> eq -> prod) decide: the stored name stays behind
//  when the pull run is renamed, and a later run may then take that name.
//  The name is for a window whose links are gone.  Older windows hold the
//  pull run's full address; in a copied study that is the original's.
static bool isWindowOf(Resource *task, MdTask *pull, Session *session)
{
  const string number = UmbrellaWindows::propName("window");
  Resource *from = task->getInputProvider(session);
  if (from && from->getProp(UmbrellaWindows::propName("role")) == "eq" &&
      from->getProp(number) == task->getProp(number))
    from = from->getInputProvider(session);
  if (from) return from->getURL() == pull->getURL();
  string name = task->getProp(UmbrellaWindows::propName("pull"));
  if (name.find('/') != string::npos) name = EcceURL(name).getFilePathTail();
  return !name.empty() && name == pull->getURL().getFilePathTail();
}

vector<Resource*> UmbrellaWindows::tasks(MdTask *pull, const string& role)
{
  vector<Resource*> out;
  Session *session = pull ? pull->getSession() : 0;
  if (!session) return out;
  vector<Resource*> members = session->getMembers();
  for (size_t i = 0; i < members.size(); i++)
    if (members[i]->getProp(propName("role")) == role &&
        isWindowOf(members[i], pull, session))
      out.push_back(members[i]);
  std::sort(out.begin(), out.end(), [](Resource *a, Resource *b) {
    return atoi(a->getProp(propName("window")).c_str()) <
           atoi(b->getProp(propName("window")).c_str());
  });
  return out;
}

static Spawn::Result umbrella(const string& format, const vector<string>& args)
{
  const char *home = getenv("ECCE_HOME");
  vector<string> argv = Spawn::script(
      home && *home ? string(home) + "/bin/ecce-umbrella" : string("ecce-umbrella"));
  argv.push_back(format);   // a global option: it comes before the subcommand
  argv.insert(argv.end(), args.begin(), args.end());
  Spawn::Options o;
  o.err = Spawn::DISCARD;
  return Spawn::run(argv, o);
}

bool UmbrellaWindows::runCli(const vector<string>& args, MiniJson *out,
                             string *why)
{
  string text = umbrella("--json", args).out;
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
    text.pop_back();
  const size_t nl = text.rfind('\n');
  const string last = nl == string::npos ? text : text.substr(nl + 1);
  string err;
  MiniJson j;
  if (!MiniJson::parse(last, j, err) || j.type() != MiniJson::Object) {
    if (why) *why = "ecce-umbrella could not be run (is it installed?)";
    return false;
  }
  if (!j.get("error").str().empty()) {
    if (why) *why = j.get("error").str();
    return false;
  }
  if (out) *out = j;
  return true;
}

string UmbrellaWindows::localFolder(Resource *task, const vector<string>& files)
{
  const string url = task->getURL().toString();
  if (url.compare(0, 7, "file://") == 0) {
    string p = url.substr(7);
    while (p.size() > 1 && p.back() == '/') p.pop_back();
    return p;
  }
  TaskJob *job = dynamic_cast<TaskJob*>(task);
  if (!job) return "";
  static int serial = 0;
  const ecce::fs::path dir = ecce::fs::temp_directory_path() /
      ("ecce-umb-" + std::to_string((long)getpid()) + "-" + std::to_string(serial++));
  std::error_code ec;
  ecce::fs::create_directories(dir / "Outputs", ec);
  for (const string& f : files) {
    SFile *dest = new SFile((dir / "Outputs" / f).string());
    SFile *got = job->getAnyFile(task->getURL().getChild("Outputs").getChild(f), dest);
    if (got != dest) delete got;
    delete dest;
  }
  return dir.string();
}

bool UmbrellaWindows::find(MdTask *pull, double spacing, const string& from,
                           const string& to, const string& outDir,
                           vector<Window> *windows, MiniJson *json,
                           string *why)
{
  const string folder = localFolder(pull,
      { "traj.xtc", "topol.tpr", "pullx.xvg", "pullf.xvg" });
  if (folder.empty()) { if (why) *why = "the pull run has no stored files"; return false; }
  vector<string> args = { outDir.empty() ? "windows" : "extract", folder };
  if (!outDir.empty()) { args.push_back("--out"); args.push_back(outDir); }
  char sp[32];
  snprintf(sp, sizeof sp, "%g", spacing);
  args.push_back("--spacing"); args.push_back(sp);
  if (!from.empty()) { args.push_back("--from"); args.push_back(from); }
  if (!to.empty()) { args.push_back("--to"); args.push_back(to); }
  MiniJson j;
  if (!runCli(args, &j, why)) return false;
  if (windows) {
    windows->clear();
    int n = 0;
    for (const MiniJson& w : j.get("windows").items()) {
      Window x;
      x.number = ++n;
      x.distance = atof(w.get("distance").str().c_str());
      const string t = w.get("target").str();
      x.target = t.empty() ? x.distance : atof(t.c_str());
      x.groFile = w.get("file").str();
      windows->push_back(x);
    }
  }
  if (json) *json = j;
  return true;
}

bool UmbrellaWindows::wham(MdTask *pull, double temperature, bool jacobian, double noise,
                           double begin,
                           bool csv, MiniJson *json, string *csvText,
                           int *used, string *why)
{
  vector<string> args = { "wham" };
  int n = 0;
  vector<Resource*> prod = tasks(pull, "prod");
  for (Resource *r : prod) {
    TaskJob *t = dynamic_cast<TaskJob*>(r);
    if (!t || t->getState() != ResourceDescriptor::STATE_COMPLETED) continue;
    const string f = localFolder(r, { "topol.tpr", "pullf.xvg", "pullx.xvg" });
    if (f.empty()) continue;
    args.push_back(f);
    n++;
  }
  if (used) *used = n;
  if (n < 2) {
    if (why) *why = prod.empty()
        ? "the pull run " + pull->getName() +
          " has no window calculations in this study: create them first"
        : "fewer than two window calculations of the pull run " +
          pull->getName() + " are Complete (" +
          std::to_string(n) + " of " + std::to_string(prod.size()) + ")";
    return false;
  }
  char tbuf[32];
  snprintf(tbuf, sizeof tbuf, "%g", temperature);
  args.push_back("--temp"); args.push_back(tbuf);
  if (jacobian) args.push_back("--jacobian");
  if (noise > 0) {
    snprintf(tbuf, sizeof tbuf, "%g", noise);
    args.push_back("--noise"); args.push_back(tbuf);
  }
  if (begin > 0) {
    snprintf(tbuf, sizeof tbuf, "%.10g", begin);
    args.push_back("--begin"); args.push_back(tbuf);
  }
  if (!csv) return runCli(args, json, why);
  const Spawn::Result run = umbrella("--csv", args);
  if (!run.ok() || run.out.empty()) { if (why) *why = "ecce-umbrella wham --csv failed"; return false; }
  if (csvText) *csvText = run.out;
  return true;
}
