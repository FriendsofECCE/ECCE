#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "util/Ecce.H"
#include "util/EcceMap.H"
#include "util/EcceURL.H"
#include "util/IOException.H"
#include "util/ResourceUtils.H"
#include "util/SDirectory.H"
#include "util/SFile.H"
#include "util/Spawn.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"
#include "util/TypedFile.H"
#include "tdat/DynamicsModel.H"
#include "tdat/InteractionModel.H"
#include "tdat/PropVector.H"
#include "dsm/GromacsCalc.H"
#include "dsm/GromacsMDModel.H"
#include "dsm/GromacsRunSettings.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "dsm/NWChemMDModelXMLizer.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/Session.H"
#include "dsm/UmbrellaWindows.H"

using std::endl;
using std::ifstream;
using std::istream;
using std::ofstream;
using std::string;
using std::vector;

//  The settings of a model as text, without the mark of those taken over.
static string settingsText(MdTask *task, MDCompositeModel& model)
{
  InteractionModel *im = model.getInteractionModel();
  const GromacsRun run = im->getGromacsRun();
  GromacsRun bare = run;
  bare.taken = "";
  im->setGromacsRun(bare);
  const string xml = task->serializeModel(&model);
  im->setGromacsRun(run);
  const string::size_type from = xml.find("<Interaction>");
  return from == string::npos ? xml : xml.substr(from, xml.rfind('>') + 1 - from);
}

//  The same on every platform, as it is stored with the task (FNV-1a).
static string markOf(const string& text)
{
  unsigned long long h = 14695981039346656037ULL;
  for (size_t i = 0; i < text.size(); i++) {
    h ^= (unsigned char)text[i];
    h *= 1099511628211ULL;
  }
  std::ostringstream o;
  o << std::hex << h;
  return o.str();
}


//  A task made after an equilibration has "Resume" ticked from the start; that
//  is not a choice of the user's, and no topology asks for it.
class WithoutResume
{
public:
  explicit WithoutResume(MDCompositeModel& model) : p_dm(model.getDynamicsModel()),
      p_was(p_dm != 0 && p_dm->getResumeOpt()) { if (p_was) p_dm->setResumeOpt(false); }
  ~WithoutResume() { if (p_was) p_dm->setResumeOpt(true); }
private:
  DynamicsModel *p_dm;
  bool p_was;
};

static string plainText(MdTask *task, MDCompositeModel& model)
{
  WithoutResume plain(model);
  return settingsText(task, model);
}

static bool markFits(MdTask *task, MDCompositeModel& model)
{
  const string mark = model.getInteractionModel()->getGromacsRun().taken;
  return !mark.empty() && (markOf(plainText(task, model)) == mark ||
                           markOf(settingsText(task, model)) == mark);
}

//  ECCE's defaults for a task.  The PME grid stays unset, so that grompp picks
//  it from the box: one guessed from a structure without its water is too coarse.
static void prepareModel(MdTask *task, MDCompositeModel& model)
{
  model.setUrl(task->getURL().toString());
}

//  The grid has no field for GROMACS, and the editors guess it from the structure
//  of the moment: a step made before the structure was there is still untouched.
static string withoutGrid(string text)
{
  const string end = "</GridDimensions>";
  const string::size_type from = text.find("<GridDimensions>"), to = text.find(end);
  if (from != string::npos && to != string::npos) text.erase(from, to + end.size() - from);
  return text;
}

static string inputName(MdTask *task)
{
  const JCode *codecap = task->application();
  return codecap == 0 ? "" : codecap->getCodeFile(JCode::PRIMARY_INPUT).name();
}

static bool storedInput(MdTask *task, string& text)
{
  std::unique_ptr<istream> is(task->getDataFile(JCode::PRIMARY_INPUT));
  if (!is) return false;
  StringConverter::streamToText(*is, text);
  return true;
}

//  The start time follows the task before this one, which may have changed since.
static string withoutClock(const string& mdp)
{
  std::istringstream in(mdp);
  string out, line;
  while (std::getline(in, line)) {
    line.erase(line.find_last_not_of(" \t\r") + 1);
    if (!line.empty() && line.compare(0, 5, "tinit") != 0) out += line + "\n";
  }
  return out;
}

static bool takesPart(TaskJob *job)
{
  if (job == 0 || job->getApplicationType() != ResourceDescriptor::AT_GROMACS ||
      job->getState() > ResourceDescriptor::STATE_READY)
    return false;
  const ResourceDescriptor::CONTENTTYPE type = job->getContentType();
  return (type == ResourceDescriptor::CT_MDOPTIMIZE || type == ResourceDescriptor::CT_MDEQUILIBRATE ||
          type == ResourceDescriptor::CT_MDDYNAMICS || type == ResourceDescriptor::CT_MDENERGY) &&
         job->getProp(UmbrellaWindows::propName("role")) != "windows";
}

string GromacsRunSettings::topologyHead(MdTask *task)
{
  Session *session = task == 0 ? 0 : task->getSession();
  auto before = [session](MdTask *t) {
    return session == 0 ? 0 : dynamic_cast<MdTask*>(t->getInputProvider(session));
  };
  string name;
  MdTask *t = task;
  for (bool first = true; t != 0; first = false, t = before(t)) {
    const vector<EcceURL> files = GromacsCalc::startFile(
        t, JCode::TOPOLOGY_OUTPUT, first, t->getTopologyName());
    if (files.empty()) continue;
    name = files[0].getFilePathTail();
    break;
  }
  if (t == 0) {
    //  A system built in Prepare whose job has not run yet.
    name = "topol.gmxmin";
    for (t = task; t != 0; t = before(t)) {
      const vector<string> files = t->getDataFileNames(JCode::AUXILIARY_INPUT);
      if (std::find(files.begin(), files.end(), name) != files.end()) break;
    }
  }
  if (t == 0) return "";
  std::unique_ptr<istream> is(t->getAnyFile(name));
  string head, line;
  while (is && std::getline(*is, line)) {
    if (line.find_first_not_of(" \t\r") != string::npos && line[0] != ';') break;
    head += line + "\n";
  }
  return head;
}

bool GromacsRunSettings::asked(MdTask *task)
{
  return topologyHead(task).find("ECCE-RUN") != string::npos;
}

bool GromacsRunSettings::untouched(MdTask *task, MDCompositeModel& model)
{
  if (markFits(task, model)) return true;
  GromacsMDModel fresh(task->getContentType());
  prepareModel(task, fresh);
  return withoutGrid(plainText(task, model)) == withoutGrid(plainText(task, fresh));
}

bool GromacsRunSettings::followsTopology(MdTask *task)
{
  GromacsMDModel model(task->getContentType());
  prepareModel(task, model);
  task->getTaskModel(model);
  return markFits(task, model);
}

GromacsRunSettings::Taken
GromacsRunSettings::take(MdTask *task, MDCompositeModel& model, bool store)
{
  Taken t;
  if (!takesPart(task) || model.getInteractionModel() == 0) return t;
  const string head = topologyHead(task);
  if (head.find("ECCE-RUN") == string::npos || !untouched(task, model)) return t;

  SDirectory *dir = 0;
  try {
    const string before = task->serializeModel(&model);
    string stored;
    const bool hasInput = store && storedInput(task, stored);
    if (hasInput && withoutClock(stored) != withoutClock(inputText(task, model))) {
      t.problem = "The input file of " + task->getName() + " is not the one its tabs give, so it was edited or is of "
                  "an older version. It stays as it is; the topology asks for settings of its own.";
      return t;
    }

    dir = TempStorage::getTempDirectory("ECCErunlines");
    if (dir == 0) throw IOException("No temporary folder could be made.", WHERE);
    const string old = dir->path() + "/model.xml", top = dir->path() + "/topol.top",
                 next = dir->path() + "/new.xml";
    {
      GromacsMDModel fresh(task->getContentType());
      prepareModel(task, fresh);
      const string xml = task->serializeModel(&fresh);
      ofstream m(old.c_str(), std::ios::binary), o(top.c_str(), std::ios::binary);
      m << xml.substr(0, xml.rfind('>') + 1) << "\n";
      o << head;
    }
    vector<string> argv = Spawn::script(Ecce::codeFile(Ecce::CodeParsers, "gmx_run_lines.py"));
    argv.push_back(old);
    argv.push_back(top);
    argv.push_back(next);
    Spawn::Options o;
    o.noInput = true;
    o.timeout = 60;
    const Spawn::Result r = Spawn::run(argv, o);
    string xml;
    {
      ifstream is(next.c_str(), std::ios::binary);
      if (is) StringConverter::streamToText(is, xml);
    }
    if (!r.ok()) {
      t.problem = "The topology asks for settings of its own, and they could not be read: "
                  "compare them with the tabs before you launch.";
    } else if (!xml.empty()) {
      const bool resume = model.getDynamicsModel() != 0 && model.getDynamicsModel()->getResumeOpt();
      model.reset();
      InteractionModel *im = model.getInteractionModel();
      EcceMap props;
      NWChemMDModelXMLizer().deserialize(xml, model, props);
      GromacsRun run = im->getGromacsRun();
      run.taken = markOf(plainText(task, model));
      im->setGromacsRun(run);
      if (resume) model.getDynamicsModel()->setResumeOpt(true);
      t.said = r.out.substr(0, r.out.find('\n'));
      t.changed = task->serializeModel(&model) != before;
      const bool runs = model.getDynamicsModel() == 0 || model.getDynamicsModel()->getDataSteps() > 0;
      if (store && runs && (t.changed || !hasInput)) {
        //  The input first: if it cannot be stored, the task stays untouched.
        std::istringstream text(inputText(task, model));
        if (!task->putInputFile(inputName(task), &text))
          throw IOException("The input file of " + task->getName() + " could not be stored.", WHERE);
        t.ready = true;
      }
      if (store && t.changed) task->setTaskModel(&model);
      if (t.ready) task->setState(ResourceDescriptor::STATE_READY);
    }
  } catch (EcceException& ex) {
    t.said = "";
    t.problem = ex.what();
  }
  if (dir != 0) {
    dir->remove();
    delete dir;
  }
  return t;
}

GromacsRunSettings::Taken GromacsRunSettings::atLaunch(TaskJob *job)
{
  Taken t;
  MdTask *task = dynamic_cast<MdTask*>(job);
  if (task == 0 || !takesPart(task) || !asked(task)) return t;
  try {
    GromacsMDModel model(task->getContentType());
    prepareModel(task, model);
    task->getTaskModel(model);
    t = take(task, model, true);
    if (!t.changed) t.said = "";
  } catch (EcceException& ex) {
    t.problem = ex.what();
  }
  return t;
}

bool GromacsRunSettings::writtenAtLaunch(TaskJob *job)
{
  MdTask *task = dynamic_cast<MdTask*>(job);
  if (task == 0 || !takesPart(task) || !asked(task)) return false;
  try {
    GromacsMDModel model(task->getContentType());
    prepareModel(task, model);
    task->getTaskModel(model);
    return untouched(task, model);
  } catch (EcceException&) {
    return false;
  }
}


// A GROMACS Dynamics task that follows another Dynamics task carries on the
// simulation clock: the next .mdp's tinit starts where the previous
// run ended.  The provider's stored .mdp is the only place that end state is
// written, so it is read here and injected into the model XML that
// generateInputFile pipes to md.gmxtask.  No provider (or a provider that is
// not a GROMACS Dynamics task) means the clock starts at 0.
static string providerClockXml(MdTask *task)
{
  if (task == 0) return "";
  if (task->getApplicationType() != ResourceDescriptor::AT_GROMACS) return "";
  ResourceDescriptor::CONTENTTYPE ct = task->getContentType();
  if (ct != ResourceDescriptor::CT_MDDYNAMICS &&
      ct != ResourceDescriptor::CT_MDEQUILIBRATE) return "";

  Session *s = task->getSession();
  MdTask *prov = s ? dynamic_cast<MdTask*>(task->getInputProvider(s)) : 0;
  if (prov == 0) return "";
  if (prov->getApplicationType() != ResourceDescriptor::AT_GROMACS) return "";
  ResourceDescriptor::CONTENTTYPE pct = prov->getContentType();
  if (pct != ResourceDescriptor::CT_MDDYNAMICS &&
      pct != ResourceDescriptor::CT_MDEQUILIBRATE) return "";

  istream *is = prov->getDataFile(JCode::PRIMARY_INPUT);
  if (is == 0) return "";
  string text;
  StringConverter::streamToText(*is, text);
  delete is;

  double dt = 0, tinit = 0;
  long nsteps = 0, initStep = 0;
  string pull;                    // what a pull after this one must know
  bool pulls = false;
  std::istringstream in(text);
  string line;
  while (std::getline(in, line)) {
    size_t eq = line.find('=');
    if (eq == string::npos) continue;
    string key = line.substr(0, eq);
    size_t b = key.find_first_not_of(" \t");
    size_t e = key.find_last_not_of(" \t");
    if (b == string::npos) continue;
    key = key.substr(b, e - b + 1);
    //  grompp matches .mdp option names with - and _ alike and without
    //  regard to case (as the extra-line merge does), so a key a user wrote
    //  as "DT" or "init_step" is the same key here.
    for (size_t i = 0; i < key.size(); i++) {
      if (key[i] == '_') key[i] = '-';
      else if (key[i] >= 'A' && key[i] <= 'Z') key[i] += 'a' - 'A';
    }
    string whole = line.substr(eq + 1, line.find(';', eq) - eq - 1);
    if (key.compare(0, 4, "pull") == 0 || key == "dt" || key == "nsteps" ||
        key == "tinit" || key == "init-step") {
      pull += key + " =";
      for (size_t i = 0; i < whole.size(); i++) {
        if (whole[i] == '&') pull += "&amp;";
        else if (whole[i] == '<') pull += "&lt;";
        else if (whole[i] == '>') pull += "&gt;";
        else if (whole[i] != '\r') pull += whole[i];
      }
      pull += "&#10;";
    }
    std::istringstream vs(line.substr(eq + 1));
    string val;
    vs >> val;                    // first whitespace-delimited token
    if (val.empty() || val[0] == ';') continue;
    size_t semi = val.find(';');
    if (semi != string::npos) val = val.substr(0, semi);
    if (key == "dt") dt = atof(val.c_str());
    else if (key == "nsteps") nsteps = atol(val.c_str());
    else if (key == "tinit") tinit = atof(val.c_str());
    else if (key == "init-step") initStep = atol(val.c_str());
    else if (key == "pull") pulls = val[0] == 'y' || val[0] == 'Y';
  }

  std::ostringstream os;
  //  GROMACS's clock is tinit + (init-step + step) * dt; older stored runs
  //  have both, and the times in their results are of that clock.
  os.precision(12);
  os << "<ProviderEndTime>" << (tinit + (initStep + nsteps) * dt)
     << "</ProviderEndTime>";
  if (pulls) {
    //  md.gmxtask decides whether a pull after it goes on with its spring;
    //  a stored point (time, coordinate, force) says where that spring was.
    os << endl << "<ProviderPull>" << pull << "</ProviderPull>";
    PropVector *t = dynamic_cast<PropVector*>(prov->getProperty("PULLTIME"));
    PropVector *x = dynamic_cast<PropVector*>(prov->getProperty("PULLDIST"));
    PropVector *f = dynamic_cast<PropVector*>(prov->getProperty("PULLFORCE"));
    if (t && x && f && !t->values().empty() && !x->values().empty() &&
        !f->values().empty()) {
      os << endl << "<ProviderPullPoint>" << t->values().front() << " "
         << x->values().front() << " " << f->values().front()
         << "</ProviderPullPoint>";
    }
  }
  return os.str();
}

string GromacsRunSettings::inputText(MdTask *task, MDCompositeModel& model)
{
   const JCode *codecap = task->application();
   if (codecap == 0) {
     throw IOException("Could not find code cap file", WHERE);
   }

   string modelXml = task->serializeModel(&model);

   // A chained task continues the provider's clock: insert the provider's
   // end state just before the root element closes, where md.gmxtask reads
   // it from the Top section.
   string clockXml = providerClockXml(task);
   if (!clockXml.empty()) {
     string::size_type pos = modelXml.rfind("</NWChemMDModel>");
     if (pos != string::npos) modelXml.insert(pos, clockXml);
   }

   // Write the model to a file
   SFile *tmpModel = TempStorage::getTempFile();
   ofstream outfile(tmpModel->path().c_str());
   outfile << modelXml;
   outfile.flush();
   outfile.close();

   // Run the conversion script
   SFile *tmpInput = TempStorage::getTempFile();
   string inputGenFile;
   codecap->get_string("TaskInputGenerator", inputGenFile);
   if (inputGenFile.empty()) {
     throw IOException("Could not find input generator file name", WHERE);
   }
   Spawn::Options o;
   o.inputFile = tmpModel->path();
   o.outputFile = tmpInput->path();
   int istatus = Spawn::run(
      Spawn::script(Ecce::codeFile(Ecce::CodeParsers, inputGenFile)), o).status;
   string text;
   {
      ifstream is(tmpInput->path().c_str(), std::ios::binary);
      StringConverter::streamToText(is, text);
   }
   tmpInput->remove();
   delete tmpInput;
   tmpModel->remove();
   delete tmpModel;
   if (istatus != 0) {
      throw IOException("Input file generation failed.", WHERE);
   }
   return text;
}

