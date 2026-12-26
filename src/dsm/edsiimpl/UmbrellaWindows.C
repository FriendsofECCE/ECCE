#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>

#include "dsm/UmbrellaWindows.H"
#include "dsm/EDSIFactory.H"
#include "dsm/GromacsMDModel.H"
#include "dsm/MdTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceType.H"
#include "util/ResourceUtils.H"
#include "dsm/Session.H"
#include "dsm/TaskJob.H"
#include "tdat/DynamicsModel.H"
#include "tdat/InteractionModel.H"
#include "util/InvalidException.H"
#include "util/DavException.H"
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

//  The .mdp of a model, made as the editor's Save does (md.gmxtask, then
//  ai.gromacs).  The generator goes by the type the task has; `asType` puts
//  another in its place.
static bool makeMdp(MdTask *task, GromacsMDModel& model, const string& asType,
                    string *mdp, string *why)
{
  const JCode *codecap = task->application();
  string gen;
  if (codecap) codecap->get_string("TaskInputGenerator", gen);
  if (gen.empty()) {
    if (why) *why = "no input generator for " + task->getName();
    return false;
  }
  SFile *in = TempStorage::getTempFile();
  SFile *out = TempStorage::getTempFile();
  {
    string xml = task->serializeModel(&model);
    const size_t from = xml.find("<TaskType>"), to = xml.find("</TaskType>");
    if (!asType.empty() && from != string::npos && to != string::npos)
      xml.replace(from + 10, to - from - 10, asType);
    std::ofstream o(in->path().c_str());
    o << xml;
  }
  Spawn::Options o;
  o.inputFile = in->path();
  o.outputFile = out->path();
  o.err = Spawn::CAPTURE;
  const Spawn::Result run = Spawn::run(
      Spawn::script(Ecce::codeFile(Ecce::CodeParsers, gen)), o);
  const bool ok = run.ok();
  if (ok) *mdp = readFile(out->path());
  else if (why) {
    const string line = run.err.substr(0, run.err.find_first_of("\r\n"));
    *why = "the input of " + task->getName() + " could not be generated" +
           (line.empty() ? string() : ": " + line);
  }
  in->remove(); delete in;
  out->remove(); delete out;
  return ok;
}

//  Windows are many: with the input written and Ready they can be launched
//  with Launch Selected without opening each one.
static bool writeInput(MdTask *task, GromacsMDModel& model, string *why)
{
  const JCode *codecap = task->application();
  const string inputFile = codecap ? codecap->getCodeFile(JCode::PRIMARY_INPUT).name() : "";
  string mdp;
  if (!makeMdp(task, model, "", &mdp, why)) return false;
  std::istringstream text(mdp);
  if (inputFile.empty() || !task->putInputFile(inputFile, &text)) {
    if (why) *why = "the input of " + task->getName() + " could not be stored";
    return false;
  }
  task->setState(ResourceDescriptor::STATE_READY);
  return true;
}

//  The pull task's model as a window has it: no pulling, held at `target`.
static void windowModel(MdTask *pull, const string& url, double target,
                        int steps, bool resume, GromacsMDModel *model)
{
  pull->getTaskModel(*model);
  //  The input generator reads the task type from the model's URL.
  model->setUrl(url);
  if (InteractionModel *im = model->getInteractionModel()) {
    GromacsRun run = im->getGromacsRun();
    run.pullRate = 0;
    run.pullInit = target;
    im->setGromacsRun(run);
  }
  if (DynamicsModel *dm = model->getDynamicsModel()) {
    dm->setEquilibrationSteps(0);
    dm->setDataSteps(steps);
    dm->setResumeOpt(resume);
  }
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
  windowModel(pull, task->getURL().toString(), w.target, steps, resume, &model);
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

static bool isPullRun(MdTask *pull, string *why)
{
  if (!pull || !pull->getSession()) {
    if (why) *why = "the pull run is not in a study";
    return false;
  }
  if (pull->getApplicationType() != ResourceDescriptor::AT_GROMACS ||
      pull->getContentType() != ResourceDescriptor::CT_MDDYNAMICS) {
    if (why) *why = "not a GROMACS Dynamics task";
    return false;
  }
  return true;
}

//  Windows added later (to fill a gap in the PMF) continue the numbering,
//  so that they do not collide with the names of the first batch.
static int lastNumber(MdTask *pull)
{
  int last = 0;
  for (const string role : { "eq", "prod", "windows" })
    for (Resource *r : UmbrellaWindows::tasks(pull, role))
      last = std::max(last, atoi(r->getProp(UmbrellaWindows::propName("window")).c_str()));
  return last;
}

bool UmbrellaWindows::create(MdTask *pull, const vector<Window>& found,
                             int eqSteps, int prodSteps,
                             vector<string> *names, string *why)
{
  if (!isPullRun(pull, why)) return false;
  Session *session = pull->getSession();
  ResourceType *eqType = typeNamed("gromacs_md_equilibrate");
  ResourceType *prodType = typeNamed("gromacs_md_dynamics");
  if (!eqType || !prodType) {
    if (why) *why = "the GROMACS task types are not registered";
    return false;
  }
  const string base = pull->getURL().getFilePathTail();
  vector<Window> windows = found;
  const int last = lastNumber(pull);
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

//  Length of a run in ps, from its .mdp.
static double lengthOf(const string& mdp)
{
  double dt = 0.001, steps = 0;
  std::istringstream in(mdp);
  string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == string::npos) continue;
    std::istringstream key(line.substr(0, eq));
    string name;
    key >> name;
    if (name == "dt") dt = atof(line.c_str() + eq + 1);
    else if (name == "nsteps") steps = atof(line.c_str() + eq + 1);
  }
  return dt * steps;
}

//  A stored text file of a task, "" when it has none.
static string storedText(TaskJob *job, const char *folder, const char *file)
{
  const string url = job->getURL().toString();
  if (url.compare(0, 7, "file://") == 0)
    return readFile(UmbrellaWindows::localFolder(job, {}) + "/" + folder + "/" + file);
  SFile *tmp = TempStorage::getTempFile();
  const EcceURL from = job->getURL().getChild(folder).getChild(file);
  string text;
  if (job->getAnyFile(from, tmp)) text = readFile(tmp->path());
  tmp->remove();
  delete tmp;
  return text;
}

static bool isActive(ResourceDescriptor::RUNSTATE state)
{
  return state > ResourceDescriptor::STATE_READY && state < ResourceDescriptor::STATE_COMPLETED;
}

//  The names of a finished window's files that ECCE does not have.
static string notHeld(TaskJob *job, int number)
{
  char tag[16];
  snprintf(tag, sizeof tag, "w%02d_", number);
  const bool local = job->getURL().toString().compare(0, 7, "file://") == 0;
  const ecce::fs::path folder = local ? ecce::fs::path(UmbrellaWindows::localFolder(job, {})) / "Outputs"
                                      : ecce::fs::path();
  vector<string> names;
  if (!local) {
    std::unique_ptr<VDoc> vdoc(EDSIFactory::getVdoc(job->getURL()));
    try {
      if (vdoc) for (const EcceURL& u : vdoc->getOutputs()) names.push_back(u.getFilePathTail());
    } catch (DavException&) {}
  }
  string away;
  for (const char *f : { "topol.tpr", "pullf.xvg", "pullx.xvg", "confout.gro", "md.log" }) {
    const string name = string(tag) + f;
    std::error_code ec;
    bool have = std::find(names.begin(), names.end(), name) != names.end();
    if (local) {
      const auto size = ecce::fs::file_size(folder / name, ec);
      have = !ec && size > 0;
    }
    if (!have) away += (away.empty() ? "" : ", ") + name;
  }
  return away;
}

//  The windows of one `<pull>-windows`.
static vector<UmbrellaWindows::Row> windowRows(TaskJob *job)
{
  vector<UmbrellaWindows::Row> out;
  const ResourceDescriptor::RUNSTATE state = job->getState();
  const bool over = state >= ResourceDescriptor::STATE_COMPLETED;
  const bool running = state > ResourceDescriptor::STATE_SUBMITTED && !over;
  const bool sent = state == ResourceDescriptor::STATE_SUBMITTED;
  //  The table the job keeps (docs/claude: #1506); a task made Ready again has
  //  that of its last run. Before the first, the windows its input lists.
  string text = storedText(job, "Props", "WINDOWSTATE");
  const size_t at = text.find("<string");
  if (at != string::npos) {
    const size_t begin = text.find('>', at);
    text = begin == string::npos ? string() : text.substr(begin + 1, text.find("</", begin) - begin - 1);
  }
  for (const auto& e : { std::make_pair("&lt;", "<"), std::make_pair("&gt;", ">"),
                         std::make_pair("&quot;", "\""), std::make_pair("&apos;", "'"),
                         std::make_pair("&amp;", "&") })
    for (size_t at = 0; (at = text.find(e.first, at)) != string::npos; at++)
      text.replace(at, strlen(e.first), e.second);
  const bool table = text.find('|') != string::npos || atoi(text.c_str()) > 0;
  if (table) std::replace(text.begin(), text.end(), '|', '\n');
  else text = storedText(job, "Inputs", "gromacs.gmxwin");
  std::istringstream in(text);
  string line;
  while (std::getline(in, line)) {
    UmbrellaWindows::Row row;
    row.task = job;
    row.single = false;
    std::istringstream words(line);
    string of;
    if (table) {
      //  gensub's winState: number distance state phase ps of [reason]
      if (!(words >> row.number >> row.distance >> row.state >> row.phase >> row.ps >> row.length))
        continue;
      std::getline(words, row.reason);
      row.reason.erase(0, row.reason.find_first_not_of(' '));
      //  a finished window names the input it was made with, for the job script
      if (row.reason.compare(0, 4, "key=") == 0) {
        row.key = row.reason.substr(4);
        row.reason.clear();
      }
      if (row.state == "done") {
        //  While the job runs, its files are still on the machine.
        const string away = running ? string() : notHeld(job, row.number);
        if (!away.empty()) {
          row.state = "failed";
          row.reason = "it was finished, but these results did not arrive in ECCE: " + away +
                       ". Reconnect or run the job again.";
        }
      }
      if (sent && row.state != "done") { row.state = "waiting"; row.reason.clear(); }
      if (!running && row.state == "running") row.state = "stopped";
      if (!running && !sent && row.state == "waiting") row.state = over ? "not run" : "not started";
    } else {
      if (line.compare(0, 9, "%section ") == 0) break;
      if (!(words >> of) || of != "%window" || !(words >> row.number >> row.distance)) continue;
      row.state = over ? "not run" : state > ResourceDescriptor::STATE_READY ? "waiting" : "not started";
    }
    out.push_back(row);
  }
  return out;
}

bool UmbrellaWindows::runsAll(const Resource *task)
{
  return task && task->getProp(propName("role")) == "windows";
}

vector<string> UmbrellaWindows::held(TaskJob *job)
{
  vector<string> out;
  for (const Row& r : windowRows(job))
    if (r.state == "done" && !r.key.empty() && notHeld(job, r.number).empty())
      out.push_back(std::to_string(r.number) + " " + r.key);
  return out;
}

//  The input `ecce-umbrella pack` writes: its settings, without comments, and
//  distance, cksum and size of each window's structure by number.
struct Deck {
  string settings, eq, prod;
  std::map<int, string> windows;
};

static Deck readDeck(const string& text)
{
  Deck d;
  string *part = 0;
  std::istringstream in(text);
  string line;
  while (std::getline(in, line)) {
    line = line.substr(0, line.find_first_of(";\r"));
    std::istringstream words(line);
    string word, all;
    while (words >> word) all += (all.empty() ? "" : " ") + word;
    if (all.empty()) continue;
    if (all.compare(0, 9, "%section ") == 0) {
      part = all == "%section equilibration" ? &d.eq : &d.prod;
      d.settings += all + "\n";
    } else if (part) {
      *part += all + "\n";
      d.settings += all + "\n";
    } else if (all.compare(0, 8, "%window ") == 0) {
      std::istringstream w(all.substr(8));
      int number = 0;
      string distance, member, sum, size;
      if (w >> number >> distance >> member >> sum >> size)
        d.windows[number] = distance + " " + sum + " " + size;
    }
  }
  return d;
}

//  What the Launcher says of a job that runs `n` windows; `kept` are finished.
static void setLaunchNote(TaskJob *task, int n, int kept, const Deck& deck)
{
  const double eqPs = lengthOf(deck.eq), prodPs = lengthOf(deck.prod);
  std::ostringstream note;
  if (n == 0)
    note << "All " << kept << " umbrella windows of this calculation are finished, so the job "
            "has nothing to compute.";
  else {
    note << "This job runs " << n << " umbrella windows one after the other: " << n << " x ";
    if (eqPs > 0) note << "(" << eqPs << " + " << prodPs << ") ps";
    else note << prodPs << " ps";
    note << " = " << n * (eqPs + prodPs) << " ps in all. The time limit covers all of them, "
            "not one window.";
    if (kept > 0)
      note << " The " << kept << " finished windows are kept, and a window that was stopped goes on "
              "from its last checkpoint when it is run in the same folder.";
  }
  task->addProp(VDoc::getEcceNamespace() + ":launch.note", note.str());
}

static int finished(const vector<UmbrellaWindows::Row>& all)
{
  return std::count_if(all.begin(), all.end(),
                       [](const UmbrellaWindows::Row& r) { return r.state == "done"; });
}

string UmbrellaWindows::keptByReset(TaskJob *job)
{
  if (!runsAll(job)) return "";
  const vector<Row> all = windowRows(job);
  const int done = finished(all);
  if (done == 0) return "";
  return std::to_string(done) + " of " + std::to_string(all.size()) + " windows of " +
         job->getURL().getFilePathTail() + " are finished. Their results are kept, and they "
         "are not computed again.";
}

bool UmbrellaWindows::resetKeeping(TaskJob *job, bool *ok, string *said)
{
  if (!runsAll(job)) return false;
  const vector<Row> all = windowRows(job);
  const int done = finished(all);
  if (done == 0) return false;
  const int left = (int)all.size() - done;
  const bool reset = job->resetForRestart();
  if (ok) *ok = reset;
  if (reset) setLaunchNote(job, left, done, readDeck(storedText(job, "Inputs", "gromacs.gmxwin")));
  if (said && reset) {
    const string name = job->getURL().getFilePathTail();
    *said = left == 0
        ? "All " + std::to_string(done) + " windows of " + name + " are finished, and their results "
          "are kept. To compute them again, use Duplicate for Rerun."
        : std::to_string(done) + " of " + std::to_string(all.size()) + " windows of " + name +
          " are finished and their results are kept; the job runs the other " +
          std::to_string(left) + ".";
  }
  return true;
}

bool UmbrellaWindows::createAll(MdTask *pull, const vector<Window>& windows,
                                int eqSteps, int prodSteps,
                                Resource **made, string *why, string *said)
{
  if (made) *made = 0;
  if (!isPullRun(pull, why)) return false;
  string own, unheard;
  if (!why) why = &own;
  if (!said) said = &unheard;
  if (windows.empty()) { *why = "there are no windows"; return false; }
  if (prodSteps <= 0) { *why = "the production needs a number of steps"; return false; }
  Session *session = pull->getSession();
  ResourceType *type = typeNamed("gromacs_md_dynamics");
  if (!type) { *why = "the GROMACS task types are not registered"; return false; }

  //  The pull run is a Dynamics task as the new one is, so the inputs can be
  //  made, and compared with the stored ones, before there is a new task.
  const string url = pull->getURL().toString();
  const double first = windows[0].target;
  string eq, prod;
  if (eqSteps > 0) {
    GromacsMDModel m(ResourceDescriptor::CT_MDEQUILIBRATE);
    windowModel(pull, url, first, eqSteps, false, &m);
    if (!makeMdp(pull, m, ResourceUtils::contentTypeToString(ResourceDescriptor::CT_MDEQUILIBRATE),
                 &eq, why)) return false;
  }
  {
    GromacsMDModel m(pull->getContentType());
    windowModel(pull, url, first, prodSteps, eqSteps > 0, &m);
    if (!makeMdp(pull, m, "", &prod, why)) return false;
  }

  //  The two inputs are written beside the start structures.
  const ecce::fs::path dir = ecce::fs::path(windows[0].groFile).parent_path();
  const string deck = "gromacs.gmxwin", archive = "window_starts.gmxtgz";
  int number = 0;
  auto pack = [&](const vector<Window>& some) {
    vector<string> args = { "pack", "--out", (dir / deck).string(),
                            "--archive", (dir / archive).string() };
    auto mdpFile = [&](const char *option, const string& text) {
      const string path = (dir / (string(option + 2) + ".mdp")).string();
      std::ofstream(path.c_str(), std::ios::binary) << text;
      args.push_back(option);
      args.push_back(path);
    };
    if (!eq.empty()) mdpFile("--eq", eq);
    mdpFile("--prod", prod);
    number = lastNumber(pull);
    for (const Window& w : some) {
      //  as the model stores a distance, so that pack finds it in the .mdp
      std::ostringstream row;
      row << ++number << ':' << w.target << ':' << w.groFile;
      args.push_back(row.str());
    }
    return runCli(args, 0, why);
  };
  if (!pack(windows)) return false;
  Deck now = readDeck(readFile((dir / deck).string()));

  //  Asked for again: what earlier jobs finished, or are at, is not made twice.
  struct Earlier { TaskJob *job; int open, wanted; };
  vector<Earlier> earlier;
  vector<string> best(windows.size());      // done, going, or "" for each window
  string going, others;
  for (Resource *r : tasks(pull, "windows")) {
    TaskJob *job = dynamic_cast<TaskJob*>(r);
    if (!job) continue;
    const string name = job->getURL().getFilePathTail();
    const Deck was = readDeck(storedText(job, "Inputs", deck.c_str()));
    if (was.settings != now.settings) { others = name; continue; }
    std::map<int, string> state;
    Earlier e = { job, 0, 0 };
    for (const Row& row : windowRows(job)) {
      state[row.number] = row.state;
      if (row.state != "done") e.open++;
    }
    size_t i = 0;
    bool same = false;
    for (const auto& w : now.windows) {     // in the order of `windows`
      for (const auto& o : was.windows) {
        if (o.second != w.second) continue;
        same = true;
        const string s = state[o.first];
        if (s == "done") best[i] = "done";
        else if (isActive(job->getState()) && (s == "waiting" || s == "running")) {
          if (best[i].empty()) best[i] = "going";
          going = name;
        } else e.wanted++;
      }
      i++;
    }
    //  The same settings with other distances or structures: say so as well.
    if (!same) others = name;
    if (!isActive(job->getState())) earlier.push_back(e);
  }
  vector<Window> todo;
  for (size_t i = 0; i < windows.size(); i++) if (best[i].empty()) todo.push_back(windows[i]);
  const int done = std::count(best.begin(), best.end(), "done");
  const int away = std::count(best.begin(), best.end(), "going");
  const string all = std::to_string(windows.size());
  if (done > 0)
    *said = todo.empty() && away == 0
        ? "All " + all + " windows are finished with these settings; there is nothing to run."
        : std::to_string(done) + " of " + all + " windows are finished and are not run again.";
  if (away > 0)
    *said += (said->empty() ? "" : " ") + std::to_string(away) + " more are in the job of " + going +
             ", which has not ended.";
  if (todo.empty()) return true;

  //  The same job once more goes on from the checkpoints in its folder.
  for (size_t i = earlier.size(); i-- > 0; ) {
    const Earlier& e = earlier[i];
    if (e.open != (int)todo.size() || e.wanted != e.open) continue;
    string message;
    const string name = e.job->getURL().getFilePathTail();
    if ((e.job->getState() != ResourceDescriptor::STATE_READY) &&
        (!e.job->canChangeState(message) || !e.job->resetForRestart())) {
      *why = name + " could not be made ready again" + (message.empty() ? "" : ": " + message);
      return false;
    }
    setLaunchNote(e.job, e.open, (int)readDeck(storedText(e.job, "Inputs", deck.c_str())).windows.size() - e.open, now);
    *said += (said->empty() ? "" : " ") + name + " is ready to run the " +
             (done + away > 0 ? "other " : "") + std::to_string(e.open) + " windows.";
    if (made) *made = e.job;
    return true;
  }
  if (done + away == 0 && !others.empty())
    *said = "The settings or the start structures are not those of " + others +
            ", so all windows are run from the beginning. The results of " + others + " are kept.";
  if (todo.size() < windows.size() && !pack(todo)) return false;

  vector<string> names;
  for (Resource *r : session->getMembers()) names.push_back(r->getURL().getFilePathTail());
  const string base = pull->getURL().getFilePathTail() + "-windows";
  string name = base;
  for (int i = 2; std::find(names.begin(), names.end(), name) != names.end(); i++)
    name = base + "-" + std::to_string(i);

  MdTask *task = 0;
  try {
    task = dynamic_cast<MdTask*>(session->createChild(name, type));
    if (!task) { *why = "could not create " + name; return false; }
    session->addMemberAsTarget(task, pull);
    GromacsMDModel model(task->getContentType());
    windowModel(pull, task->getURL().toString(), first, prodSteps, eqSteps > 0, &model);
    task->setTaskModel(&model);
    for (const string& f : { deck, archive }) {
      std::ifstream in((dir / f).string().c_str(), std::ios::binary);
      if (!in || !task->putInputFile(f, &in)) {
        *why = f + " could not be stored on " + name;
        task->remove();
        return false;
      }
    }

    task->launchdata(pull->launchdata());
    task->addProp(propName("pull"), pull->getURL().getFilePathTail());
    task->addProp(propName("role"), "windows");
    task->addProp(propName("window"), std::to_string(number));   // the last one's
    setLaunchNote(task, (int)todo.size(), 0, now);
    task->setState(ResourceDescriptor::STATE_READY);
  } catch (InvalidException& ex) {
    if (task) task->remove();
    *why = "could not make " + name + ": " + ex.what();
    return false;
  }
  session->saveLinkbase();
  *said += (said->empty() ? "" : " ") + string("Made one calculation with ") +
           std::to_string(todo.size()) + " windows: " + name + ".";
  if (made) *made = task;
  return true;
}

vector<UmbrellaWindows::Row> UmbrellaWindows::rows(MdTask *pull)
{
  vector<Row> out;
  for (Resource *r : tasks(pull, "windows"))
    if (TaskJob *job = dynamic_cast<TaskJob*>(r)) {
      const vector<Row> one = windowRows(job);
      out.insert(out.end(), one.begin(), one.end());
    }
  for (Resource *r : tasks(pull, "prod")) {
    TaskJob *job = dynamic_cast<TaskJob*>(r);
    if (!job) continue;
    Row row;
    row.task = r;
    row.single = true;
    row.number = atoi(r->getProp(propName("window")).c_str());
    row.distance = atof(r->getProp(propName("distance")).c_str());
    const ResourceDescriptor::RUNSTATE state = job->getState();
    if (state == ResourceDescriptor::STATE_COMPLETED || state == ResourceDescriptor::STATE_LOADED) row.state = "done";
    else if (state > ResourceDescriptor::STATE_COMPLETED) row.state = "failed";
    else if (state == ResourceDescriptor::STATE_RUNNING || state == ResourceDescriptor::STATE_WAITING) row.state = "running";
    else if (state == ResourceDescriptor::STATE_SUBMITTED) row.state = "waiting";
    else row.state = "not started";
    if (row.state == "failed") row.reason = job->getProp(VDoc::getEcceNamespace() + ":runStatusReason");
    out.push_back(row);
  }
  return out;
}

//  A folder for one window of a job that ran them all, laid out as a
//  calculation of its own: what ecce-umbrella reads.
static string windowFolder(const UmbrellaWindows::Row& row, const ecce::fs::path& dir)
{
  char tag[16];
  snprintf(tag, sizeof tag, "w%02d", row.number);
  const vector<string> files = { "pullf.xvg", "pullx.xvg" };
  vector<string> stored;
  for (const string& f : files) stored.push_back(string(tag) + "_" + f);
  const string from = UmbrellaWindows::localFolder(row.task, stored);
  if (from.empty()) return "";
  const ecce::fs::path to = dir / (row.task->getURL().getFilePathTail() + " " + tag);
  std::error_code ec;
  ecce::fs::create_directories(to / "Outputs", ec);
  for (size_t i = 0; i < files.size(); i++)
    ecce::fs::copy_file(ecce::fs::path(from) / "Outputs" / stored[i], to / "Outputs" / files[i], ec);
  //  while the job runs, a finished window's files are still on the machine
  return readFile((to / "Outputs" / files[0]).string()).empty() ? string() : to.string();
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
                           int *used, string *why, vector<string> *missing)
{
  vector<string> args = { "wham" };
  int n = 0;
  const vector<Row> all = rows(pull);
  static int serial = 0;
  const ecce::fs::path dir = ecce::fs::temp_directory_path() /
      ("ecce-umbw-" + std::to_string((long)getpid()) + "-" + std::to_string(serial++));
  struct Cleaner {
    ecce::fs::path dir;
    ~Cleaner() { std::error_code ec; ecce::fs::remove_all(dir, ec); }
  } cleaner = { dir };
  vector<double> have;
  vector<const Row*> away;   // done, but its results are not here
  for (const Row& r : all) {
    if (r.state != "done") continue;
    const string f = r.single ? localFolder(r.task, { "pullf.xvg", "pullx.xvg" })
                              : windowFolder(r, dir);
    if (f.empty()) { away.push_back(&r); continue; }
    args.push_back(f);
    have.push_back(r.distance);
    n++;
  }
  if (used) *used = n;
  //  A window that another run finished at the same distance is not missing.
  if (missing) {
    missing->clear();
    for (const Row& r : all) {
      const bool notHere = std::find(away.begin(), away.end(), &r) != away.end();
      if ((r.state == "done" && !notHere) ||
          std::any_of(have.begin(), have.end(), [&](double d) { return std::fabs(d - r.distance) < 1e-4; }))
        continue;
      char what[64];
      snprintf(what, sizeof what, "window %d at %.3f nm (", r.number, r.distance);
      missing->push_back(what + (notHere ? string("done, its results are not back yet") : r.state) + ")");
    }
  }
  if (n < 2) {
    if (why) *why = all.empty()
        ? "the pull run " + pull->getName() +
          " has no window calculations in this study: create them first"
        : "fewer than two windows of the pull run " +
          pull->getName() + " are finished (" +
          std::to_string(n) + " of " + std::to_string(all.size()) + ")";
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
