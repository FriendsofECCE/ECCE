#include "SeedEditor.H"

#include <algorithm>
#include <sstream>

#include <wx/checkbox.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/statbox.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>
#include <wx/button.h>

using std::string;

static const int PAD = 6;

SeedEditor::SeedEditor(wxWindow* parent)
  : wxDialog(parent, wxID_ANY, _("Seed Editor"), wxDefaultPosition,
             wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER)
{
  wxBoxSizer* outer = new wxBoxSizer(wxVERTICAL);
  outer->Add(new wxStaticText(this, wxID_ANY,
      _("Tick what the course shows; everything else is hidden, never blocked.")),
      0, wxALL, PAD);

  wxFlexGridSizer* top = new wxFlexGridSizer(2, PAD, PAD);
  top->AddGrowableCol(1);
  top->Add(new wxStaticText(this, wxID_ANY, _("Name:")), 0, wxALIGN_CENTER_VERTICAL);
  p_name = new wxTextCtrl(this, wxID_ANY);
  top->Add(p_name, 1, wxGROW);
  top->Add(new wxStaticText(this, wxID_ANY, _("Description:")), 0, wxALIGN_CENTER_VERTICAL);
  p_about = new wxTextCtrl(this, wxID_ANY);
  top->Add(p_about, 1, wxGROW);
  outer->Add(top, 0, wxGROW | wxLEFT | wxRIGHT, PAD);

  wxBoxSizer* columns = new wxBoxSizer(wxHORIZONTAL);
  const char* sections[] = {"Codes", "Results", "Tools"};
  const wxString titles[] = {_("Codes"), _("Results"), _("Tools")};
  for (int s = 0; s < 3; s++) {
    wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, this, titles[s]);
    for (const Seed::Group& g : Seed::groups()) {
      if (g.section != sections[s]) continue;
      wxCheckBox* tick = new wxCheckBox(box->GetStaticBox(), wxID_ANY,
                                        wxString::FromUTF8(g.label.c_str()));
      tick->Bind(wxEVT_CHECKBOX, &SeedEditor::OnChange, this);
      box->Add(tick, 0, wxALL, 2);
      p_ticks[g.key] = tick;
    }
    columns->Add(box, 1, wxGROW | wxALL, PAD);
  }
  outer->Add(columns, 0, wxGROW);

  outer->Add(new wxStaticText(this, wxID_ANY,
      _("Single items, one a line: \"add menu Isotope Pattern\", \"remove panel Bond Orders\" (optional):")),
      0, wxLEFT | wxRIGHT, PAD);
  p_items = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                           wxSize(-1, 50), wxTE_MULTILINE);
  outer->Add(p_items, 0, wxGROW | wxALL, PAD);

  outer->Add(new wxStaticText(this, wxID_ANY, _("Preview:")), 0, wxLEFT | wxRIGHT, PAD);
  p_preview = new wxTextCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition,
                             wxSize(-1, 110), wxTE_MULTILINE | wxTE_READONLY);
  outer->Add(p_preview, 1, wxGROW | wxALL, PAD);

  wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
  wxButton* openButton = new wxButton(this, wxID_OPEN, _("Open a Seed..."));
  wxButton* saveButton = new wxButton(this, wxID_SAVE, _("Save"));
  p_id = new wxStaticText(this, wxID_ANY, wxEmptyString);
  buttons->Add(openButton, 0, wxRIGHT, PAD);
  buttons->Add(saveButton, 0, wxRIGHT, PAD);
  buttons->Add(p_id, 1, wxALIGN_CENTER_VERTICAL);
  buttons->Add(new wxButton(this, wxID_CLOSE, _("Close")), 0);
  outer->Add(buttons, 0, wxGROW | wxALL, PAD);

  p_name->Bind(wxEVT_TEXT, &SeedEditor::OnChange, this);
  p_about->Bind(wxEVT_TEXT, &SeedEditor::OnChange, this);
  p_items->Bind(wxEVT_TEXT, &SeedEditor::OnChange, this);
  openButton->Bind(wxEVT_BUTTON, &SeedEditor::OnOpen, this);
  saveButton->Bind(wxEVT_BUTTON, &SeedEditor::OnSave, this);
  Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Hide(); }, wxID_CLOSE);

  SetSizerAndFit(outer);
  updatePreview();
}

Seed::Entry SeedEditor::entry() const
{
  Seed::Entry e;
  e.name = p_name->GetValue().ToStdString();
  e.about = p_about->GetValue().ToStdString();
  for (const Seed::Group& g : Seed::groups()) {
    auto at = p_ticks.find(g.key);
    if (at != p_ticks.end() && at->second->GetValue()) e.show.push_back(g.key);
  }
  std::istringstream lines(p_items->GetValue().ToStdString());
  string line;
  while (std::getline(lines, line)) {
    std::istringstream words(line);
    string verb;
    Seed::Item item;
    if (!(words >> verb >> item.kind)) continue;
    std::getline(words >> std::ws, item.pattern);
    if (item.pattern.empty() ||
        (item.kind != "code" && item.kind != "panel" && item.kind != "menu"))
      continue;
    if (verb == "add") e.add.push_back(item);
    if (verb == "remove") e.remove.push_back(item);
  }
  return e;
}

void SeedEditor::load(const Seed::Entry& e)
{
  p_name->ChangeValue(wxString::FromUTF8(e.name.c_str()));
  p_about->ChangeValue(wxString::FromUTF8(e.about.c_str()));
  for (auto& t : p_ticks)
    t.second->SetValue(std::find(e.show.begin(), e.show.end(), t.first) != e.show.end());
  string items;
  for (const Seed::Item& i : e.add) items += "add " + i.kind + " " + i.pattern + "\n";
  for (const Seed::Item& i : e.remove) items += "remove " + i.kind + " " + i.pattern + "\n";
  p_items->ChangeValue(wxString::FromUTF8(items.c_str()));
  updatePreview();
}

void SeedEditor::updatePreview()
{
  const Seed::Entry e = entry();
  string shown, hidden;
  for (const Seed::Group& g : Seed::groups()) {
    if (g.number == 0) continue;
    const bool on = std::find(e.show.begin(), e.show.end(), g.key) != e.show.end();
    (on ? shown : hidden) += (on ? shown : hidden).empty() ? g.label : ", " + g.label;
  }
  string text = "Shown: " + (shown.empty() ? string("only what no group names") : shown) +
                "\nHidden: " + (hidden.empty() ? string("nothing") : hidden);
  for (const Seed::Item& i : e.add) text += "\nAlso shown: " + i.kind + " " + i.pattern;
  for (const Seed::Item& i : e.remove) text += "\nAlso hidden: " + i.kind + " " + i.pattern;
  p_preview->ChangeValue(wxString::FromUTF8(text.c_str()));
}

bool SeedEditor::save(string& error)
{
  Seed::Entry e = entry();
  if (e.name.empty()) { error = "Give the seed a name first."; return false; }
  const string id = Seed::saveLocal(e, error);
  if (id.empty()) return false;
  p_savedId = id;
  p_id->SetLabel(wxString::Format(_("Saved: seed %s"), wxString::FromUTF8(id.c_str())));
  Layout();
  return true;
}

bool SeedEditor::open(const string& id, string& error)
{
  Seed::reload();
  const Seed::Entry* e = Seed::find(id, error);
  if (!e) return false;
  load(*e);
  p_savedId = e->id;
  p_id->SetLabel(wxString::Format(_("Seed %s"), wxString::FromUTF8(e->id.c_str())));
  Layout();
  return true;
}

void SeedEditor::OnChange(wxCommandEvent&)
{
  updatePreview();
}

void SeedEditor::OnSave(wxCommandEvent&)
{
  string error;
  if (!save(error))
    wxMessageBox(wxString::FromUTF8(error.c_str()), _("Seed Editor"),
                 wxOK | wxICON_ERROR, this);
}

void SeedEditor::OnOpen(wxCommandEvent&)
{
  wxTextEntryDialog ask(this, _("Seed:"), _("Open a Seed"));
  if (ask.ShowModal() != wxID_OK) return;
  string error;
  if (!open(ask.GetValue().ToStdString(), error))
    wxMessageBox(wxString::FromUTF8(error.c_str()), _("Seed Editor"),
                 wxOK | wxICON_ERROR, this);
}

string SeedEditor::test(const string& line)
{
  std::istringstream words(line);
  string what, rest;
  words >> what;
  std::getline(words >> std::ws, rest);
  string error;
  if (what == "name") {
    p_name->SetValue(wxString::FromUTF8(rest.c_str()));
  } else if (what == "about") {
    p_about->SetValue(wxString::FromUTF8(rest.c_str()));
  } else if (what == "items") {
    // "|" separates lines.
    std::replace(rest.begin(), rest.end(), '|', '\n');
    p_items->SetValue(wxString::FromUTF8(rest.c_str()));
  } else if (what == "tick") {
    std::istringstream r(rest);
    string key, on;
    r >> key >> on;
    auto at = p_ticks.find(key);
    if (at == p_ticks.end()) return "FAIL: no group " + key;
    at->second->SetValue(on == "on");
    updatePreview();
  } else if (what == "save") {
    if (!save(error)) return "FAIL: " + error;
  } else if (what == "open") {
    if (!open(rest, error)) return "FAIL: " + error;
  } else if (what != "state") {
    return "unknown seededitor command";
  }
  const Seed::Entry e = entry();
  string shown;
  for (const string& k : e.show) shown += (shown.empty() ? "" : ",") + k;
  string preview = p_preview->GetValue().ToStdString();
  std::replace(preview.begin(), preview.end(), '\n', '|');
  return "id=" + p_savedId + " name=[" + e.name + "] shown=" + shown +
         " preview=[" + preview + "]";
}
