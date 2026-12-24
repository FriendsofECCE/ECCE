// For compilers that support precompilation, includes "wx/wx.h".
#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <algorithm>
  using std::ifstream;
  using std::istringstream;

#include "util/EcceURL.H"
#include "util/Ecce.H"
#include "util/Preferences.H"

#include "tdat/Fragment.H"
#include "tdat/FragmentSummary.H"

#include "dsm/EDSIFactory.H"
#include "dsm/GromacsCalc.H"
#include "dsm/GromacsIncludes.H"
#include "dsm/GromacsStructure.H"
#include "dsm/JCode.H"
#include "dsm/MdTask.H"
#include "dsm/ResourceDescriptor.H"
#include "dsm/Session.H"

#include "wxgui/ewxButton.H"
#include "wxgui/ewxFileDialog.H"
#include "wxgui/ewxListBox.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/MDEdBase.H"
#include "wxgui/GromacsInputsPanel.H"

static const wxWindowID ID_ATTACH_TOP = wxNewId();
static const wxWindowID ID_REMOVE_TOP = wxNewId();
static const wxWindowID ID_ATTACH_GRO = wxNewId();
static const wxWindowID ID_REMOVE_GRO = wxNewId();
static const wxWindowID ID_ATTACH_INC = wxNewId();
static const wxWindowID ID_REMOVE_INC = wxNewId();
static const wxWindowID ID_LIST_INC   = wxNewId();

// The three kinds of file, as the JCode types GROMACS.edml declares them
static const int TOPOLOGY  = JCode::TOPOLOGY_OUTPUT;
static const int STRUCTURE = JCode::RESTART_OUTPUT;
static const int INCLUDE   = JCode::AUXILIARY_INPUT;

static string extensionless(const string& path)
{
  size_t slash = path.find_last_of("/\\");
  string tail = (slash == string::npos) ? path : path.substr(slash + 1);
  size_t dot = tail.find_last_of('.');
  return (dot == string::npos || dot == 0) ? tail : tail.substr(0, dot);
}

static string tailOf(const string& path)
{
  size_t slash = path.find_last_of("/\\");
  return (slash == string::npos) ? path : path.substr(slash + 1);
}


// Text that wraps to the width the editor gives it.  A fixed Wrap() or a
// long label set the page's minimum width, so the page scrolled sideways
// and cut off the buttons.  The unwrapped text is kept on the window.
struct WrapData : public wxClientData {
  wxString raw;
  int width;
};

static void rewrap(wxStaticText *text)
{
  WrapData *d = dynamic_cast<WrapData*>(text->GetClientObject());
  const int w = text->GetClientSize().x;
  //  Wrapping changes the label, which resizes it: only act on a new width.
  if (d == 0 || w < 60 || w == d->width) return;
  d->width = w;
  text->Freeze();
  text->SetLabel(d->raw);
  text->Wrap(w);
  text->Thaw();
}

static void setWrapped(wxStaticText *text, const wxString& value)
{
  WrapData *d = new WrapData;
  d->raw = value;
  d->width = -1;
  text->SetClientObject(d);
  text->SetLabel(value);
  rewrap(text);
}

static void makeWrapping(wxStaticText *text)
{
  text->SetMinSize(wxSize(50, -1));
  text->Bind(wxEVT_SIZE, [text](wxSizeEvent& e) {
    e.Skip();
    text->CallAfter([text]() { rewrap(text); });
  });
}


GromacsInputsPanel::GromacsInputsPanel(MDEdBase *owner, wxWindow *parent)
  : ewxPanel(parent, wxID_ANY)
{
  p_owner = owner;
  p_editable = true;

  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);

  ewxStaticText *intro = new ewxStaticText(this, wxID_ANY,
      _("GROMACS runs a system you have built elsewhere (pdb2gmx, CHARMM-GUI, "
        "a collaborator). Attach its topology and starting structure here; a "
        "task without its own uses those of an earlier task in the study."));
  makeWrapping(intro);
  setWrapped(intro, intro->GetLabel());
  top->Add(intro, 0, wxALL | wxEXPAND, 10);

  //  Each file on a line of its own under its label and buttons: beside them
  //  a long name was cut off unless the window was made wider.
  wxBoxSizer *files = new wxBoxSizer(wxVERTICAL);

  wxBoxSizer *r1 = new wxBoxSizer(wxHORIZONTAL);
  r1->Add(new ewxStaticText(this, wxID_ANY, _("Topology:")), 0,
          wxALIGN_CENTER_VERTICAL);
  r1->AddStretchSpacer();
  p_attachTop = new ewxButton(this, ID_ATTACH_TOP, _("Attach..."));
  p_removeTop = new ewxButton(this, ID_REMOVE_TOP, _("Remove"));
  r1->Add(p_attachTop, 0, wxRIGHT, 4);
  r1->Add(p_removeTop, 0);
  files->Add(r1, 0, wxEXPAND);
  p_topology = new ewxStaticText(this, wxID_ANY, wxEmptyString,
                          wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
  p_topology->SetMinSize(wxSize(50, -1));
  files->Add(p_topology, 0, wxEXPAND | wxLEFT | wxTOP, 4);

  wxBoxSizer *r2 = new wxBoxSizer(wxHORIZONTAL);
  r2->Add(new ewxStaticText(this, wxID_ANY, _("Starting structure:")), 0,
          wxALIGN_CENTER_VERTICAL);
  r2->AddStretchSpacer();
  p_attachGro = new ewxButton(this, ID_ATTACH_GRO, _("Attach..."));
  p_removeGro = new ewxButton(this, ID_REMOVE_GRO, _("Remove"));
  r2->Add(p_attachGro, 0, wxRIGHT, 4);
  r2->Add(p_removeGro, 0);
  files->Add(r2, 0, wxEXPAND | wxTOP, 12);
  p_structure = new ewxStaticText(this, wxID_ANY, wxEmptyString,
                          wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
  p_structure->SetMinSize(wxSize(50, -1));
  files->Add(p_structure, 0, wxEXPAND | wxLEFT | wxTOP, 4);

  //  Only shown once a run has written one.
  p_finalLabel = new ewxStaticText(this, wxID_ANY, _("Final structure:"));
  files->Add(p_finalLabel, 0, wxTOP, 12);
  p_final = new ewxStaticText(this, wxID_ANY, wxEmptyString,
                          wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_MIDDLE);
  p_final->SetMinSize(wxSize(50, -1));
  files->Add(p_final, 0, wxEXPAND | wxLEFT | wxTOP, 4);
  p_finalLabel->Hide();
  p_final->Hide();

  files->Add(new ewxStaticText(this, wxID_ANY, _("Include files:")), 0,
             wxTOP, 12);
  wxBoxSizer *r3 = new wxBoxSizer(wxHORIZONTAL);
  p_includes = new ewxListBox(this, ID_LIST_INC, wxDefaultPosition,
                              wxSize(50, 90));
  r3->Add(p_includes, 1, wxEXPAND | wxRIGHT, 8);
  wxBoxSizer *b3 = new wxBoxSizer(wxVERTICAL);
  p_attachInc = new ewxButton(this, ID_ATTACH_INC, _("Attach..."));
  p_removeInc = new ewxButton(this, ID_REMOVE_INC, _("Remove"));
  b3->Add(p_attachInc, 0, wxBOTTOM, 4);
  b3->Add(p_removeInc, 0);
  r3->Add(b3);
  files->Add(r3, 0, wxEXPAND | wxTOP, 4);

  top->Add(files, 0, wxALL | wxEXPAND, 10);

  p_status = new ewxStaticText(this, wxID_ANY, wxEmptyString);
  makeWrapping(p_status);
  top->Add(p_status, 0, wxALL | wxEXPAND, 10);

  SetSizer(top);

  Bind(wxEVT_BUTTON, &GromacsInputsPanel::OnAttachTopology, this, ID_ATTACH_TOP);
  Bind(wxEVT_BUTTON, &GromacsInputsPanel::OnRemoveTopology, this, ID_REMOVE_TOP);
  Bind(wxEVT_BUTTON, &GromacsInputsPanel::OnAttachStructure, this, ID_ATTACH_GRO);
  Bind(wxEVT_BUTTON, &GromacsInputsPanel::OnRemoveStructure, this, ID_REMOVE_GRO);
  Bind(wxEVT_BUTTON, &GromacsInputsPanel::OnAttachInclude, this, ID_ATTACH_INC);
  Bind(wxEVT_BUTTON, &GromacsInputsPanel::OnRemoveInclude, this, ID_REMOVE_INC);
  Bind(wxEVT_LISTBOX, &GromacsInputsPanel::OnIncludeSelected, this, ID_LIST_INC);
}

GromacsInputsPanel::~GromacsInputsPanel()
{
  p_owner = 0;
}

MdTask *GromacsInputsPanel::task() const
{
  if (p_url.empty()) return 0;
  try {
    return dynamic_cast<MdTask*>(EDSIFactory::getResource(EcceURL(p_url)));
  } catch (...) {
    return 0;
  }
}

void GromacsInputsPanel::setContext(const string& url)
{
  p_url = url;
  refresh();
}

void GromacsInputsPanel::setEditable(bool editable)
{
  p_editable = editable;
  refresh();
}

/**
 * Where a kind of file is found for the task: on the task itself, or on the
 * nearest earlier one that has it.  Names the file and where it is.
 */
//  The task whose file of this type a launch takes, and the file's name.
MdTask *GromacsInputsPanel::provider(int fileType, string& name,
                                     bool& own) const
{
  name = "";
  own = false;
  MdTask *t = task();
  if (t == 0) return 0;
  Session *session = t->getSession();
  bool first = true;
  while (t != 0) {
    vector<EcceURL> files = GromacsCalc::startFile(
        t, (JCode::CodeFileType)fileType, first,
        fileType == STRUCTURE ? t->getRestartName() : t->getTopologyName());
    if (!files.empty()) {
      own = first;
      name = files[0].getFilePathTail();
      return t;
    }
    first = false;
    t = (session == 0) ? 0
        : dynamic_cast<MdTask*>(t->getInputProvider(session));
  }
  return 0;
}

bool GromacsInputsPanel::describe(int fileType, string& text, bool& own) const
{
  MdTask *t = provider(fileType, text, own);
  if (t == 0) return false;
  //  Stored as .gmxtop (not an NWChem topology); attached as .top.
  const string stored = ".gmxtop";
  if (text.size() > stored.size() &&
      text.compare(text.size() - stored.size(), stored.size(), stored) == 0)
    text.replace(text.size() - stored.size(), stored.size(), ".top");
  if (!own) text += "   (from " + t->getName() + ")";
  return true;
}

static void copyFile(MdTask *t, const string& name, const string& path)
{
  std::unique_ptr<istream> is(t->getAnyFile(name));
  if (!is || std::ifstream(path.c_str())) return;
  std::ofstream out(path.c_str(), std::ios::binary);
  if (is->peek() != EOF) out << is->rdbuf();
}

bool GromacsInputsPanel::stage(const string& dir)
{
  string name;
  bool own;
  MdTask *t = provider(STRUCTURE, name, own);
  if (t != 0) copyFile(t, name, dir + "/conf.gro");
  t = provider(TOPOLOGY, name, own);
  if (t != 0) copyFile(t, name, dir + "/topol.top");
  //  As Launch: the task's own include files, then those of earlier tasks.
  MdTask *user = task();
  Session *session = user == 0 ? 0 : user->getSession();
  while (user != 0) {
    const vector<string> files = user->getDataFileNames(JCode::AUXILIARY_INPUT);
    for (size_t i = 0; i < files.size(); i++)
      if (files[i].find(".gmxpdb") == string::npos)
        copyFile(user, files[i], dir + "/" + files[i]);
    user = session == 0 ? 0
         : dynamic_cast<MdTask*>(user->getInputProvider(session));
  }
  //  Built in Prepare, whose job has not run.  Only a system that is run as it
  //  was built (its topology has ECCE-RUN lines): others still get water and ions.
  if (std::ifstream((dir + "/topol.top").c_str()) || !builtNotRun()) return false;
  static const char *const built[][2] = {{"topol.gmxmin", "topol.top"}, {"conf.gmxmin", "conf.gro"}};
  for (const auto& f : built) {
    const string to = dir + "/" + f[1];
    if (!std::ifstream(to.c_str())) std::rename((dir + "/" + f[0]).c_str(), to.c_str());
  }
  return true;
}

void GromacsInputsPanel::refresh()
{
  string text;
  bool own = false;
  bool havetop = describe(TOPOLOGY, text, own);
  p_topology->SetLabel(wxString::FromUTF8((havetop ? text :
                       string("none attached")).c_str()));
  p_removeTop->Enable(havetop && own && p_editable);
  p_attachTop->Enable(p_editable);

  bool havegro = describe(STRUCTURE, text, own);
  p_structure->SetLabel(wxString::FromUTF8((havegro ? text :
                        string("none attached")).c_str()));
  p_removeGro->Enable(havegro && own && p_editable);
  p_attachGro->Enable(p_editable);

  MdTask *t = task();
  string result;
  if (t != 0) result = GromacsCalc::finalGroUrl(t).getFilePathTail();
  p_final->SetLabel(wxString::FromUTF8(result.c_str()));
  p_finalLabel->Show(!result.empty());
  p_final->Show(!result.empty());

  p_includes->Clear();
  if (t != 0) {
    Session *session = t->getSession();
    bool first = true;
    vector<string> seen;
    while (t != 0) {
      vector<string> names = t->getDataFileNames(JCode::AUXILIARY_INPUT);
      for (size_t i = 0; i < names.size(); i++) {
        if (std::find(seen.begin(), seen.end(), names[i]) != seen.end())
          continue;
        seen.push_back(names[i]);
        string label = GromacsIncludes::decodeName(names[i]) + (first ? "" : "   (from " + t->getName() + ")");
        p_includes->Append(wxString::FromUTF8(label.c_str()),
                           new wxStringClientData(
                             wxString::FromUTF8((first ? "own" : "other"))));
      }
      first = false;
      t = (session == 0) ? 0
          : dynamic_cast<MdTask*>(t->getInputProvider(session));
    }
  }
  p_attachInc->Enable(p_editable);
  p_removeInc->Enable(false);

  string why;
  if (inputsReady(why) && !p_editable) {
    setWrapped(p_status, _("The calculation has been submitted or has run: "
                           "its inputs stay as they are until Reset."));
  } else if (inputsReady(why)) {
    setWrapped(p_status, _("Ready: a topology and a starting structure are attached."));
  } else {
    setWrapped(p_status, wxString::FromUTF8(("Not ready to run: " + why).c_str()));
  }
  Layout();
}

string GromacsInputsPanel::topologyHead()
{
  string name;
  bool own;
  MdTask *t = provider(TOPOLOGY, name, own);
  if (t == 0) {
    //  A system built in Prepare whose job has not run yet.
    t = task();
    Session *session = t == 0 ? 0 : t->getSession();
    name = "topol.gmxmin";
    while (t != 0) {
      const vector<string> files = t->getDataFileNames(JCode::AUXILIARY_INPUT);
      if (std::find(files.begin(), files.end(), name) != files.end()) break;
      t = session == 0 ? 0 : dynamic_cast<MdTask*>(t->getInputProvider(session));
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

vector<string> GromacsInputsPanel::moleculeNames()
{
  vector<string> names;
  MdTask *t = task();
  Session *session = (t == 0) ? 0 : t->getSession();
  while (t != 0) {
    if (!t->getDataFileNames(JCode::TOPOLOGY_OUTPUT).empty()) {
      istream *is = t->getDataFile(JCode::TOPOLOGY_OUTPUT);
      if (is != 0) {
        std::ostringstream text;
        text << is->rdbuf();
        delete is;
        names = GromacsStructure::moleculeNames(text.str());
      }
      break;
    }
    t = (session == 0) ? 0
        : dynamic_cast<MdTask*>(t->getInputProvider(session));
  }
  return names;
}

vector<string> GromacsInputsPanel::residueNames()
{
  vector<string> names;
  MdTask *t = task();
  Session *session = (t == 0) ? 0 : t->getSession();
  while (t != 0) {
    if (!t->getDataFileNames(JCode::RESTART_OUTPUT).empty()) {
      istream *is = t->getDataFile(JCode::RESTART_OUTPUT);
      if (is != 0) {
        std::ostringstream text;
        text << is->rdbuf();
        delete is;
        names = GromacsStructure::residueNames(text.str());
      }
      break;
    }
    t = (session == 0) ? 0
        : dynamic_cast<MdTask*>(t->getInputProvider(session));
  }
  return names;
}

bool GromacsInputsPanel::builtNotRun()
{
  string name;
  bool own;
  return provider(TOPOLOGY, name, own) == 0 &&
         topologyHead().find("ECCE-RUN") != string::npos;
}

bool GromacsInputsPanel::inputsReady(string& why)
{
  string text;
  bool own;
  bool top = describe(TOPOLOGY, text, own);
  bool gro = describe(STRUCTURE, text, own);
  why = "";
  if (!top && builtNotRun())
    why = "the system was built in Prepare, and Prepare has not run yet. Run it first.";
  else if (!top && !gro) why = "no topology and no starting structure are attached.";
  else if (!top)    why = "no topology is attached.";
  else if (!gro)    why = "no starting structure is attached.";
  return top && gro;
}

void GromacsInputsPanel::report(const string& message, bool error)
{
  if (error) {
    ewxMessageDialog dlg(this, wxString::FromUTF8(message.c_str()),
                         "ECCE GROMACS inputs", wxOK | wxICON_ERROR);
    dlg.ShowModal();
  } else {
    setWrapped(p_status, wxString::FromUTF8(message.c_str()));
    Layout();
  }
}

bool GromacsInputsPanel::pickFile(const wxString& title,
                                  const wxString& wildcard, string& path)
{
  Preferences prefs("GromacsInputs");
  string dir;
  prefs.getString("GromacsInputs.Dir", dir);
  if (dir.empty()) dir = Ecce::realUserHome();

  ewxFileDialog dlg(this, title, dir, "", wildcard, wxFD_OPEN | wxFD_FILE_MUST_EXIST,
                    wxDefaultPosition);
  if (dlg.ShowModal() != wxID_OK) return false;
  path = dlg.GetPath().ToStdString();
  prefs.setString("GromacsInputs.Dir", dlg.GetDirectory().ToStdString());
  prefs.saveFile();
  return true;
}

static bool readWhole(const string& path, string& contents, string& message)
{
  ifstream in(path.c_str(), std::ios::binary);
  if (!in) {
    message = "The file " + path + " could not be opened.";
    return false;
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  contents = ss.str();
  if (contents.empty()) {
    message = "The file " + path + " is empty.";
    return false;
  }
  return true;
}

void GromacsInputsPanel::removeOwn(int fileType)
{
  MdTask *t = task();
  if (t == 0) return;
  vector<string> names = t->getDataFileNames((JCode::CodeFileType)fileType);
  for (size_t i = 0; i < names.size(); i++) {
    // A task's own files are in its input collection; those of an earlier
    // task are not listed here, because Remove is for this task's.
    t->putInputFile(names[i], 0);
  }
}

bool GromacsInputsPanel::attach(int fileType, const string& storedName,
                                const string& contents)
{
  MdTask *t = task();
  if (t == 0) return false;
  removeOwn(fileType);
  istringstream in(contents);
  return t->putInputFile(storedName, &in);
}

// The files the topology includes that sit beside it (a force-field folder
// such as min.ff/) go with it; GROMACS's own library is left to grompp.
string GromacsInputsPanel::attachTopologyIncludes(const string& topPath)
{
  MdTask *t = task();
  if (t == 0) return "";
  vector<GromacsIncludes::File> found;
  vector<string> system, missing;
  GromacsIncludes::collect(topPath, found, system, missing);

  int stored = 0;
  for (size_t i = 0; i < found.size(); i++) {
    string contents, err;
    if (!readWhole(found[i].path, contents, err)) {
      missing.push_back(found[i].name);
      continue;
    }
    string name = GromacsIncludes::encodeName(found[i].name);
    istringstream in(contents);
    t->putInputFile(name, 0);
    if (t->putInputFile(name, &in)) stored++;
    else missing.push_back(found[i].name);
  }

  string out = " " + std::to_string(stored) + " include file" +
               (stored == 1 ? "" : "s") + " found beside it and attached.";
  if (!missing.empty()) {
    out += " Not found:";
    for (size_t i = 0; i < missing.size(); i++) out += " " + missing[i];
    out += ".";
  }
  return out;
}

bool GromacsInputsPanel::attachFile(Kind kind, const string& path,
                                    string& message)
{
  string contents;
  if (!readWhole(path, contents, message)) return false;

  if (kind == TOPOLOGY_FILE) {
    if (contents.find("[") == string::npos &&
        contents.find("#include") == string::npos) {
      message = "This does not look like a GROMACS topology: it has no "
                "[ sections ] and includes no force field.";
      return false;
    }
    if (!attach(TOPOLOGY, extensionless(path) + ".gmxtop", contents)) {
      message = "The topology could not be stored.";
      return false;
    }
    message = "Attached " + tailOf(path) + " as the topology." +
              attachTopologyIncludes(path);
  } else if (kind == STRUCTURE_FILE) {
    // Read here as well as by grompp: it is what lets the Builder show the
    // structure, and a file that is not a .gro is refused before it is
    // stored.
    string pdb, err;
    int natoms = GromacsStructure::groToPdb(contents, pdb, err);
    if (natoms < 0) {
      message = "This is not a usable .gro file: " + err;
      return false;
    }
    if (!attach(STRUCTURE, extensionless(path) + ".gro", contents)) {
      message = "The structure could not be stored.";
      return false;
    }
    // Read as a .gro, not via the PDB above: the PDB reader drops CRYST1,
    // and the box is what the Builder draws as the cell.
    MdTask *t = task();
    Fragment frag;
    istringstream gin(contents);
    if (t != 0 && frag.restoreGRO(gin, true)) {
      t->fragment(&frag);
    }
    FragmentSummary summary;
    istringstream pin(pdb);
    summary.scanPDB(pin);
    if (p_owner) p_owner->gromacsStructureAttached(summary.bondedAcrossCell());
    char buf[200];
    snprintf(buf, sizeof(buf), "Attached %s: %d atoms.", tailOf(path).c_str(),
             natoms);
    message = buf;
  } else {
    MdTask *t = task();
    if (t == 0) {
      message = "The task could not be found.";
      return false;
    }
    string name = tailOf(path);
    istringstream in(contents);
    // The same name replaces: the topology refers to it by that name.
    t->putInputFile(name, 0);
    if (!t->putInputFile(name, &in)) {
      message = "The file could not be stored: " + t->messages();
      return false;
    }
    message = "Attached " + name + ".";
  }
  refresh();
  setWrapped(p_status, wxString::FromUTF8(message.c_str()));
  Layout();
  if (p_owner) p_owner->gromacsInputsChanged();
  return true;
}

void GromacsInputsPanel::OnAttachTopology(wxCommandEvent&)
{
  string path, message;
  if (pickFile(_("Attach a GROMACS topology"),
               _("GROMACS topologies (*.top;*.gmxtop)|*.top;*.gmxtop|All files|*"),
               path) &&
      !attachFile(TOPOLOGY_FILE, path, message))
    report(message, true);
}

void GromacsInputsPanel::OnAttachStructure(wxCommandEvent&)
{
  string path, message;
  if (pickFile(_("Attach a starting structure"),
               _("GROMACS structures (*.gro)|*.gro|All files|*"), path) &&
      !attachFile(STRUCTURE_FILE, path, message))
    report(message, true);
}

void GromacsInputsPanel::OnAttachInclude(wxCommandEvent&)
{
  string path, message;
  if (pickFile(_("Attach an include file"),
               _("GROMACS include files (*.itp;*.ndx)|*.itp;*.ndx|All files|*"),
               path) &&
      !attachFile(INCLUDE_FILE, path, message))
    report(message, true);
}

string GromacsInputsPanel::summary()
{
  string why;
  bool ready = inputsReady(why);
  string out = "topology: " + string(p_topology->GetLabel().ToUTF8()) +
               "; structure: " + string(p_structure->GetLabel().ToUTF8()) +
               (p_final->IsShown() ? "; final structure: " +
                  string(p_final->GetLabel().ToUTF8()) : string()) +
               "; includes: " + std::to_string(p_includes->GetCount()) +
               "; " + (ready ? string("Ready") : "Not ready: " + why);
  return out;
}

void GromacsInputsPanel::OnRemoveTopology(wxCommandEvent&)
{
  removeOwn(TOPOLOGY);
  refresh();
  if (p_owner) p_owner->gromacsInputsChanged();
}

void GromacsInputsPanel::OnRemoveStructure(wxCommandEvent&)
{
  removeOwn(STRUCTURE);
  refresh();
  if (p_owner) p_owner->gromacsInputsChanged();
}

void GromacsInputsPanel::OnIncludeSelected(wxCommandEvent&)
{
  int sel = p_includes->GetSelection();
  bool own = false;
  if (sel != wxNOT_FOUND) {
    wxStringClientData *d =
      dynamic_cast<wxStringClientData*>(p_includes->GetClientObject(sel));
    own = (d != 0 && d->GetData() == "own");
  }
  p_removeInc->Enable(own && p_editable);
}

void GromacsInputsPanel::OnRemoveInclude(wxCommandEvent&)
{
  int sel = p_includes->GetSelection();
  MdTask *t = task();
  if (sel == wxNOT_FOUND || t == 0) return;
  string label = p_includes->GetString(sel).ToStdString();
  size_t sp = label.find("   (from ");
  string name = GromacsIncludes::encodeName(
                  (sp == string::npos) ? label : label.substr(0, sp));
  t->putInputFile(name, 0);
  refresh();
  if (p_owner) p_owner->gromacsInputsChanged();
}
