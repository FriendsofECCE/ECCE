// GROMACS Prepare, a source that a code pack brings (#1204): the pack's dialog
// in the page, its builder, and the text about the system it made.  What the
// source is called and what it asks for is known to the pack alone.
#include "wx/wxprec.h"
#include "wx/wx.h"
#include <algorithm>
#include <fstream>
#include <map>
#include <sstream>
#include <wx/filename.h>

#include "GromacsPreparePack.H"
#include "util/Ecce.H"
#include "dsm/GromacsPrepareModel.H"
#include "dsm/EDSIFactory.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "tdat/Fragment.H"
#include "wxgui/MDEdBase.H"
#include "wxgui/WxFeedback.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxChoice.H"

// A Viewer that is open on the task reads the structure again.
static bool storeStructure(MdTask *t, Fragment& frag)
{
  if (!t->fragment(&frag)) return false;
  EDSIFactory::notifyProperty(t->getURL().toString(), "structure", "");
  return true;
}

static wxString U(const string& s) { return wxString::FromUTF8(s.c_str()); }

// The settings that apply, one name=value on each line.
string GromacsPreparePanel::PackPage::values() const
{
  string out;
  for (const details::Item& it : model->items())
    if (it.isSetting() && it.enabled && it.shown) out += it.name + "=" + it.value + "\n";
  return out;
}

void GromacsPreparePanel::PackPage::status(const std::string& text, details::Severity s)
{
  if (filling) return;
  if (text.empty()) {
    owner->p_owner->getFeedback().clearMessage();
    return;
  }
  owner->p_owner->getFeedback().setMessage(text, s == details::ERROR ? WxFeedback::ERROR
      : s == details::WARNING ? WxFeedback::WARNING : WxFeedback::INFO);
}

bool GromacsPreparePanel::isPack() const
{
  return p_model != 0 && p_model->source() == "built";
}

const GromacsPreparePanel::PackSource *GromacsPreparePanel::packSource() const
{
  for (size_t i = 0; i < p_packs.size(); i++)
    if (p_packs[i].name == p_model->builtName()) return &p_packs[i];
  return 0;
}

// wxGTK counts the width a box was given once as the width it needs, so it
// would never become narrower again: only what is in the box counts here.
class PackBoxSizer : public wxStaticBoxSizer
{
  public:
    PackBoxSizer(wxWindow *parent, const wxString& title)
      : wxStaticBoxSizer(wxVERTICAL, parent, title) {}
    wxSize CalcMin() override
    {
      int top = 0, other = 0;
      GetStaticBox()->GetBordersForSizer(&top, &other);
      const wxSize in = wxBoxSizer::CalcMin();
      return wxSize(in.x + 2 * other, in.y + top + other);
    }
};

wxStaticBoxSizer *GromacsPreparePanel::packBox(const wxString& title)
{
  return new PackBoxSizer(this, title);
}

wxSizer *GromacsPreparePanel::makePackText()
{
  wxStaticBoxSizer *sb = packBox(_("What was built"));
  p_packText = new wxTextCtrl(sb->GetStaticBox(), wxID_ANY, wxEmptyString, wxDefaultPosition,
                              wxDefaultSize, wxTE_MULTILINE | wxTE_READONLY | wxTE_WORDWRAP);
  p_packText->SetMinSize(wxSize(40 * GetTextExtent("0").x, 13 * GetCharHeight()));
  sb->Add(p_packText, 1, wxALL | wxEXPAND, 6);
  return sb;
}

void GromacsPreparePanel::OnPageSize(wxSizeEvent& ev)
{
  ev.Skip();
  if (isPack() && placePackText()) CallAfter([this]() { relayout(); });
}

// Beside the settings where the window has room for whole lines, else below
// them.  True when it moved.
bool GromacsPreparePanel::placePackText()
{
  const int room = GetParent()->GetClientSize().x - p_packSizer->CalcMin().x;
  const bool beside = room > 64 * GetTextExtent("0").x;
  if (beside == p_packBeside) return false;
  (beside ? p_leftSizer : p_rightSizer)->Detach(p_packTextSizer);
  (beside ? p_rightSizer : p_leftSizer)->Add(p_packTextSizer, 1, wxALL | wxEXPAND, 4);
  GetSizer()->GetItem(p_leftSizer)->SetProportion(beside ? 0 : 1);
  p_packBeside = beside;
  return true;
}

void GromacsPreparePanel::dropPackPage()
{
  p_packPage.reset();
}

void GromacsPreparePanel::showPack()
{
  const PackSource *src = packSource();
  if (src != 0 && !p_packPage) {
    std::unique_ptr<PackPage> page(new PackPage);
    details::Params par;
    par.restoreFlag = "GUIValues";      // no file: the values come from the model below
    par.readOnly = "Writable";
    string err;
    if (page->desc.load(Ecce::codeFile(Ecce::CodeCodereg, src->dialog))) {
      page->model.reset(new details::Model(page->desc, par));
      if (page->model->build(err)) {
        page->owner = this;
        page->model->hideFooter = page->model->rangeTips = true;
        page->host = new wxPanel(p_packHost);
        page->panel = new details::DetailsPanel(page->host, *page->model, []() {},
            [this]() { if (p_packPage && !p_packPage->filling) { relayout(); fitToSource(); } });
        page->model->attach(page.get(), page.get());
        page->model->initialize();
        std::istringstream in(p_model->builtValues());
        string line;
        while (std::getline(in, line)) {
          const size_t eq = line.find('=');
          const int i = eq == string::npos ? -1 : page->model->find(line.substr(0, eq));
          if (i >= 0) page->model->setValue(i, line.substr(eq + 1));
        }
        page->model->checkDependency();
        p_packHost->GetSizer()->Add(page->host, 1, wxEXPAND);
        p_packPage = std::move(page);
        //  A setting the pack has gained since is no change by the user.
        const bool unchanged = p_model->builtWith() == p_model->builtValues();
        p_model->builtValues(p_packPage->values());
        if (unchanged && !p_model->builtWith().empty()) p_model->builtWith(p_model->builtValues());
        p_packPage->filling = false;
      }
    }
    if (!p_packPage)
      p_owner->getFeedback().setMessage("The settings of this source could not be read (" +
          src->dialog + "). " + err, WxFeedback::ERROR);
  }
  p_packHost->Enable(p_editable);
  p_packBuild->Enable(p_editable && p_packPage);
  showPackText();
}

// A setting was changed in the pack's dialog.
void GromacsPreparePanel::packEdited()
{
  if (!p_packPage || p_model == 0) return;
  const string now = p_packPage->values();
  if (now == p_model->builtValues()) return;
  p_model->builtValues(now);
  showPackText();
  changed();
}

void GromacsPreparePanel::showPackText()
{
  bool stored = false;
  if (MdTask *t = task()) {
    const vector<string> names = t->getDataFileNames(JCode::AUXILIARY_INPUT);
    for (size_t i = 0; i < names.size(); i++) stored = stored || names[i] == "topol.gmxmin";
  }
  stored = stored && !p_model->builtWith().empty();
  const bool fresh = stored && p_model->builtWith() == p_model->builtValues();
  wxString text;
  if (packSource() == 0)
    text = _("The code pack that made this system is not installed on this computer. The system "
             "that was built can be used; to change it, install the pack.\n\n");
  else if (!stored)
    text = _("Nothing has been built yet. Choose the settings and press Build.");
  else if (!fresh)
    text = _("The settings have changed since this system was built. Press Build to build it "
             "again.\n\n");
  if (stored) text += U(p_model->builtText());
  if (text != p_packText->GetValue()) p_packText->ChangeValue(text);
  p_packFrame->SetBackgroundColour(fresh || packSource() == 0
      ? p_packFrame->GetParent()->GetBackgroundColour() : wxColour(204, 0, 0));
  p_packFrame->Refresh();
}

void GromacsPreparePanel::OnPackBuild(wxCommandEvent&)
{
  string message;
  buildAndTell(true, message);
}

bool GromacsPreparePanel::buildAndTell(bool withDialog, string& message)
{
  const bool built = buildPack(withDialog, message);
  p_owner->getFeedback().setMessage(message, built ? WxFeedback::INFO : WxFeedback::ERROR);
  return built;
}

static string fileText(const string& path)
{
  std::ifstream in(path.c_str(), std::ios::binary);
  std::ostringstream os;
  os << in.rdbuf();
  return os.str();
}

bool GromacsPreparePanel::buildPack(bool withDialog, string& message)
{
  const PackSource *src = isPack() ? packSource() : 0;
  if (src == 0 || !p_packPage) { message = "This source cannot build a system here."; return false; }
  struct Scratch {
    wxString path;
    ~Scratch() { if (!path.empty()) wxFileName::Rmdir(path, wxPATH_RMDIR_RECURSIVE); }
  } scratch;
  const wxString temp = wxFileName::CreateTempFileName("ecce-build");
  if (!temp.empty()) wxRemoveFile(temp);
  if (temp.empty() || !wxMkdir(temp)) { message = "No scratch directory could be made."; return false; }
  scratch.path = temp;
  const string dir(temp.ToUTF8()), out = dir + "/out", given = p_packPage->values();
  std::ofstream(dir + "/values") << given;

  vector<string> argv;
  argv.push_back(Ecce::scriptCommand(Ecce::codeFile(Ecce::CodeParsers, src->builder)));
  argv.push_back(dir + "/values");
  argv.push_back(out);
  string so, se;
  int status = -1;
  if (!runBuilder(argv, U(src->label), _("Building the system..."), withDialog, so, se, status)) {
    message = src->builder + " could not be started (is python3 installed?).";
    return false;
  }
  if (status != 0) {
    se.erase(se.find_last_not_of(" \n") + 1);
    size_t from = se.size() > 600 ? se.size() - 600 : 0;
    while (from < se.size() && (se[from] & 0xc0) == 0x80) from++;    // not inside a letter
    message = se.empty() ? src->builder + " failed." : se.substr(from);
    return false;
  }
  if (!storeMineral(out, message)) return false;
  p_model->builtValues(given);
  p_model->builtWith(given);
  p_model->builtText(fileText(out + "/summary.txt"));

  // The Viewer shows the beads at once, not only after the first run.
  argv.clear();
  argv.push_back(Ecce::scriptCommand(string(Ecce::ecceHome()) + "/scripts/parsers/gmx_beads.py"));
  argv.push_back(out + "/topol.top");
  argv.push_back(out + "/conf.gro");
  argv.push_back(dir + "/beads.mvm");
  string undrawn;                       // why there are no beads to show
  if (!runBuilder(argv, U(src->label), _("Drawing the system..."), withDialog, so, se, status))
    undrawn = "gmx_beads.py could not be started.";
  else if (status != 0)
    undrawn = se.empty() ? "gmx_beads.py failed." : se;
  else {
    std::ifstream in((dir + "/beads.mvm").c_str());
    Fragment made;
    MdTask *t = task();
    if (!in) undrawn = "Its particles are not all beads.";
    else if (!made.restoreMVM(in, 1.0, false)) undrawn = "The beads could not be read.";
    else if (t == 0 || !storeStructure(t, made)) {
      undrawn = t ? t->messages() : "";
      if (undrawn.empty()) undrawn = "The task's folder did not accept the beads.";
    }
  }
  showPackText();
  changed();
  // The text may be below the visible part of the page: its first line here too.
  const string& all = p_model->builtText();
  message = "The system has been built: " + all.substr(0, all.find('\n')) + "\nSave, then Launch.";
  if (!undrawn.empty())
    message += " The Viewer cannot draw it and keeps what it showed before: " + undrawn;
  return true;
}

// Saved with another source: the beads would hide its atoms in the Viewer, and
// the later tasks would take the settings and groups of the old topology.
void GromacsPreparePanel::dropBuiltSystem()
{
  MdTask *t = task();
  if (t == 0 || p_model == 0 || isPack() || p_model->builtWith().empty()) return;
  Fragment none;
  storeStructure(t, none);
  static const char *const old[] = { "topol.gmxmin", "conf.gmxmin", "index.ndx" };
  const vector<string> names = t->getDataFileNames(JCode::AUXILIARY_INPUT);
  for (const char *name : old)
    if (std::find(names.begin(), names.end(), name) != names.end()) t->putInputFile(name, 0);
  p_model->builtWith("");
  p_model->builtText("");
}

// Test hook: a setting of the pack's dialog by its name, as a user's edit.
bool GromacsPreparePanel::packSet(const string& name, const string& value, string& message)
{
  const int i = p_packPage ? p_packPage->model->find(name) : -1;
  if (i < 0) { message = "no such setting"; return false; }
  const details::Item& it = p_packPage->model->items()[i];
  if (!it.shown || !it.enabled) { message = "does not apply now"; return false; }
  string text = value;
  for (const string& c : it.choices) if (c.substr(0, c.find(' ')) == value) text = c;
  p_packPage->model->userEdit(i, text);
  p_packPage->panel->itemUpdated(i);
  if (it.value != text && it.kind == "combo") { message = "no such choice"; return false; }
  return true;
}
