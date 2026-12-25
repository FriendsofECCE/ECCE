#include "wx/wxprec.h"
#include "wx/wx.h"
#include "wx/display.h"
#include "wx/scrolwin.h"
#include "wx/statbox.h"

#include <algorithm>

#include "wxgui/ewxButton.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/PersonalSettingsDialog.H"

using PersonalSettings::Row;

namespace {

const int PAD = 5;

wxString text(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

std::string value(const wxTextCtrl* c)
{
  return std::string(c->GetValue().utf8_str());
}

void put(wxTextCtrl* c, const std::string& s)
{
  if (c != nullptr && value(c) != s) c->ChangeValue(text(s));
}

bool sameAnswers(const Row& a, const Row& b)
{
  return a.username == b.username && a.project == b.project &&
         (a.pattern != b.pattern || a.runDirectory == b.runDirectory);
}

} // namespace


PersonalSettingsDialog::PersonalSettingsDialog(wxWindow* parent,
                                               const std::vector<Row>& rows)
  : wxDialog(parent, wxID_ANY, _("Your Settings for the Machines"),
             wxDefaultPosition, wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER),
    p_rows(rows), p_fields(rows.size())
{
  wxBoxSizer* top = new wxBoxSizer(wxVERTICAL);
  top->Add(new ewxStaticText(this, wxID_ANY,
      _("These settings are your own, so the file does not have them.\n"
        "You can leave a box empty and fill it in later in Register Machines.")),
      0, wxALL, 2*PAD);

  wxScrolledWindow* page = new wxScrolledWindow(this, wxID_ANY,
      wxDefaultPosition, wxDefaultSize, wxVSCROLL);
  page->SetScrollRate(0, 10);
  wxBoxSizer* column = new wxBoxSizer(wxVERTICAL);
  for (size_t i = 0; i < p_rows.size(); ++i) addMachine(page, column, i);
  page->SetSizer(column);
  const wxSize whole = column->GetMinSize();
  const int room = wxDisplay(parent != nullptr && parent->IsShown() ? parent : this)
                       .GetClientArea().height * 7 / 10;
  page->SetMinSize(wxSize(whole.x + wxSystemSettings::GetMetric(wxSYS_VSCROLL_X),
                          std::min(whole.y, room)));
  page->FitInside();
  top->Add(page, 1, wxGROW|wxLEFT|wxRIGHT, PAD);

  wxStdDialogButtonSizer* buttons = new wxStdDialogButtonSizer;
  ewxButton* save = new ewxButton(this, wxID_OK, _("Save"));
  buttons->AddButton(save);
  buttons->AddButton(new ewxButton(this, wxID_CANCEL, _("Later")));
  buttons->Realize();
  save->SetDefault();
  top->Add(buttons, 0, wxGROW|wxALL, 2*PAD);

  refill();
  SetSizerAndFit(top);
  CentreOnParent();
}


void PersonalSettingsDialog::addMachine(wxWindow* page, wxSizer* column,
                                        size_t row)
{
  const Row& r = p_rows[row];
  Fields& f = p_fields[row];
  wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, page,
      text(r.host == r.machine ? r.machine : r.machine + " (" + r.host + ")"));
  wxWindow* sb = box->GetStaticBox();
  wxFlexGridSizer* grid = new wxFlexGridSizer(2, PAD, PAD);
  grid->AddGrowableCol(1);
  auto add = [&](const wxString& label, bool directory) {
    grid->Add(new ewxStaticText(sb, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    ewxTextCtrl* c = new ewxTextCtrl(sb, wxID_ANY, wxEmptyString,
                                     wxDefaultPosition, wxSize(360, -1));
    grid->Add(c, 1, wxGROW);
    c->Bind(wxEVT_TEXT, [this, row, directory](wxCommandEvent&) {
      typed(row, directory); });
    return c;
  };
  if (r.asksUser) f.user = add(_("User name:"), false);
  if (r.asksProject) f.project = add(_("Project (account):"), false);
  f.directory = add(_("Run directory:"), true);
  if (!r.pattern.empty()) {
    grid->AddSpacer(0);
    grid->Add(new ewxStaticText(sb, wxID_ANY,
        wxString::Format(_("The file suggests %s"), text(r.pattern))));
  }
  box->Add(grid, 0, wxGROW|wxALL, PAD);

  const std::vector<size_t> others = PersonalSettings::sameHost(p_rows, row);
  if (!others.empty() && others.front() > row) {
    f.share = new wxCheckBox(sb, wxID_ANY, others.size() == 1
        ? wxString::Format(_("The same answers for %s, on the same host"),
                           text(p_rows[others.front()].machine))
        : wxString::Format(_("The same answers for the %d other machines on this host"),
                           (int)others.size()));
    bool same = true;
    for (size_t i : others) same = same && sameAnswers(r, p_rows[i]);
    f.share->SetValue(same);
    f.share->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) { refill(); });
    box->Add(f.share, 0, wxLEFT|wxRIGHT|wxBOTTOM, PAD);
  }
  column->Add(box, 0, wxGROW|wxALL, PAD);
}


int PersonalSettingsDialog::leader(size_t row) const
{
  const std::vector<size_t> others = PersonalSettings::sameHost(p_rows, row);
  if (others.empty() || others.front() > row) return -1;
  const Fields& f = p_fields[others.front()];
  return f.share != nullptr && f.share->GetValue() ? (int)others.front() : -1;
}


void PersonalSettingsDialog::typed(size_t row, bool directory)
{
  if (p_filling) return;
  Row& r = p_rows[row];
  const Fields& f = p_fields[row];
  if (f.user != nullptr) r.username = value(f.user);
  if (f.project != nullptr) r.project = value(f.project);
  if (directory) {
    r.runDirectory = value(f.directory);
    r.ownDirectory = !r.runDirectory.empty();
  } else
    PersonalSettings::fillDirectory(r);
  refill();
}


// Shows the rows, and greys what another machine answers for.
void PersonalSettingsDialog::refill()
{
  p_filling = true;
  for (size_t i = 0; i < p_fields.size(); ++i)
    if (p_fields[i].share != nullptr && p_fields[i].share->GetValue())
      PersonalSettings::share(p_rows, i);
  for (size_t i = 0; i < p_fields.size(); ++i) {
    const Fields& f = p_fields[i];
    const int by = leader(i);
    put(f.user, p_rows[i].username);
    put(f.project, p_rows[i].project);
    put(f.directory, p_rows[i].runDirectory);
    if (f.user != nullptr) f.user->Enable(by < 0);
    if (f.project != nullptr) f.project->Enable(by < 0);
    f.directory->Enable(by < 0 || p_rows[i].pattern != p_rows[by].pattern);
  }
  p_filling = false;
}


bool PersonalSettingsDialog::typeForTest(size_t row, const std::string& field,
                                         const std::string& to)
{
  if (row >= p_fields.size()) return false;
  const Fields& f = p_fields[row];
  if (field == "share") {
    if (f.share == nullptr) return false;
    f.share->SetValue(!to.empty());
    wxCommandEvent event(wxEVT_CHECKBOX, f.share->GetId());
    event.SetEventObject(f.share);
    return f.share->GetEventHandler()->ProcessEvent(event);
  }
  ewxTextCtrl* c = field == "user" ? f.user :
                   field == "project" ? f.project : f.directory;
  if (c == nullptr || !c->IsEnabled()) return false;
  c->SetValue(text(to));   // sends wxEVT_TEXT
  return true;
}
