// The GROMACS run control in the MD editor (#1483): the shared dialog as a
// view of the task model, through md.gmxtask, which alone knows how the
// dialog's keys and units map onto the model.
#include "wx/wxprec.h"
#include "wx/wx.h"
#include <fstream>
#include <map>
#include <sstream>

#include "GromacsRunControl.H"
#include "util/Ecce.H"
#include "util/EcceMap.H"
#include "util/SDirectory.H"
#include "util/Spawn.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"
#include "dsm/MDCompositeModel.H"
#include "dsm/NWChemMDModelXMLizer.H"
#include "wxgui/MDEdBase.H"
#include "wxgui/WxFeedback.H"

using std::string;

GromacsRunControl::GromacsRunControl(MDEdBase *owner, wxWindow *parent, bool optimize)
  : wxPanel(parent, wxID_ANY), p_owner(owner)
{
  details::Params par;
  par.restoreFlag = "GUIValues";      // no file: the values come from the model
  par.readOnly = "Writable";
  par.vars["runtype"] = optimize ? "Geometry" : "Dynamics";
  string err;
  if (p_desc.load(Ecce::codeFile(Ecce::CodeCodereg, "gromacsruntype.dlg"))) {
    p_model.reset(new details::Model(p_desc, par));
    if (p_model->build(err)) {
      p_model->hideFooter = p_model->rangeTips = true;
      //  The panel makes this host's sizer (itself and its footer); added to
      //  it again it is drawn in a second, lower slot.  FitInside: the scroll
      //  height follows the rows a run type shows or hides.
      p_panel = new details::DetailsPanel(this, *p_model, []() {},
          [this]() {
            Layout();
            if (wxWindow *page = GetParent()) { page->FitInside(); page->Layout(); }
          });
      p_model->attach(this, this);
      p_model->initialize();
    } else {
      p_model.reset();
    }
  } else {
    err = p_desc.error;
  }
  if (!p_model) {
    SetSizer(new wxBoxSizer(wxVERTICAL));
    p_problem = "The run control could not be read (gromacsruntype.dlg). " + err;
    GetSizer()->Add(new wxStaticText(this, wxID_ANY, wxString::FromUTF8(p_problem.c_str())), 0, wxALL, 8);
  }
  p_filling = false;
}

GromacsRunControl::~GromacsRunControl()
{
  if (p_panel != 0) p_panel->Destroy();   // before its model
}

string GromacsRunControl::values() const
{
  string out;
  if (!p_model) return out;
  for (const details::Item& it : p_model->items())
    if (it.isSetting() && it.enabled && it.shown) out += it.name + "=" + it.value + "\n";
  return out;
}

// md.gmxtask with the editor's model as model.xml in a fresh folder, and
// args naming files there.  True when it ran; out is its standard output, or
// for --apply the model it wrote.
bool GromacsRunControl::run(const std::vector<string>& args, string& out)
{
  SDirectory *dir = TempStorage::getTempDirectory("ECCErunctl");
  if (dir == 0) { p_problem = "No temporary folder could be made."; return false; }
  const string folder = dir->path();
  {
    string xml;
    EcceMap props;
    NWChemMDModelXMLizer().serialize(p_owner->getMDModel(), xml, props);
    std::ofstream(folder + "/model.xml", std::ios::binary) << xml;
    std::ofstream(folder + "/values", std::ios::binary) << out;
  }
  std::vector<string> argv = Spawn::script(Ecce::codeFile(Ecce::CodeParsers, "md.gmxtask"));
  for (size_t i = 0; i < args.size(); i++) argv.push_back(i == 0 ? args[i] : folder + "/" + args[i]);
  Spawn::Options o;
  o.noInput = true;
  o.timeout = 60;
  o.err = Spawn::CAPTURE;
  const Spawn::Result r = Spawn::run(argv, o);
  bool ok = r.ok();
  if (!ok) {
    p_problem = r.err.empty() ? "md.gmxtask did not run: " + r.problem : r.err;
  } else if (args[0] == "--apply") {
    std::ifstream is((folder + "/out.xml").c_str(), std::ios::binary);
    out.clear();
    if (is) StringConverter::streamToText(is, out);
    ok = !out.empty();
    if (!ok) p_problem = "md.gmxtask wrote no model.";
  } else {
    out = r.out;
  }
  dir->remove();
  delete dir;
  return ok;
}

void GromacsRunControl::refresh()
{
  if (!p_model) return;
  string out;
  if (!run({"--runcontrol-values", "model.xml"}, out)) {
    p_owner->getFeedback().setMessage("The run control could not be filled: " + p_problem, WxFeedback::ERROR);
    return;
  }
  p_filling = true;
  std::istringstream in(out);
  string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    const int i = eq == string::npos ? -1 : p_model->find(line.substr(0, eq));
    if (i >= 0) p_model->setValue(i, line.substr(eq + 1));
  }
  p_model->checkDependency();
  p_shown = values();
  p_problem.clear();
  p_filling = false;
  Layout();
}

void GromacsRunControl::setEditable(bool on)
{
  if (p_panel != 0) p_panel->Enable(on);
}

void GromacsRunControl::send(const string&)
{
  if (!p_filling) CallAfter([this]() { apply(); });
}

void GromacsRunControl::status(const string& text, details::Severity s)
{
  if (p_filling) return;
  if (text.empty()) {
    p_owner->getFeedback().clearMessage();
    return;
  }
  p_owner->getFeedback().setMessage(text, s == details::ERROR ? WxFeedback::ERROR
      : s == details::WARNING ? WxFeedback::WARNING : WxFeedback::INFO);
}

// Only what changed goes back, so a value no one touched keeps its stored text.
void GromacsRunControl::apply()
{
  if (!p_model) return;
  const string now = values();
  std::map<string, string> before;
  {
    std::istringstream in(p_shown);
    string line;
    while (std::getline(in, line)) before[line.substr(0, line.find('='))] = line;
  }
  string changed;
  std::istringstream in(now);
  string line;
  while (std::getline(in, line))
    if (before[line.substr(0, line.find('='))] != line) changed += line + "\n";
  if (changed.empty()) return;
  string xml = changed;
  if (!run({"--apply", "model.xml", "values", "out.xml"}, xml)) {
    p_owner->getFeedback().setMessage(p_problem, WxFeedback::ERROR);
    return;
  }
  MDCompositeModel& m = p_owner->getMDModel();
  const string url = m.getUrl();
  EcceMap props;
  m.reset();
  NWChemMDModelXMLizer().deserialize(xml, m, props);
  m.setUrl(url);
  p_problem.clear();
  p_owner->refreshGUI();       // the other pages, Launch, and this page again
  p_owner->setSaveState(true);
}

string GromacsRunControl::set(const string& name, const string& value)
{
  if (!p_model) return p_problem;
  const int i = p_model->find(name);
  if (i < 0) return "no setting " + name;
  p_model->setValue(i, value);
  p_model->checkDependency();
  apply();
  return p_problem;
}
