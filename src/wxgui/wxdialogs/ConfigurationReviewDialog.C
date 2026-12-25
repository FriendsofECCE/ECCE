#include "wx/wxprec.h"
#include "wx/wx.h"
#include "wx/collpane.h"
#include "wx/display.h"
#include "wx/scrolwin.h"
#include "wx/statbox.h"

#include <algorithm>

#include "wxgui/ewxButton.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ConfigurationReviewDialog.H"

using ConfigurationReview::Item;

namespace {

const int PAD = 5;

wxString text(const std::string& s) { return wxString::FromUTF8(s.c_str()); }

wxString place(const std::string& address, const std::string& frontend)
{
  return frontend.empty() ? text(address)
      : wxString::Format(_("%s, through %s"), text(address), text(frontend));
}

} // namespace


ConfigurationReviewDialog::ConfigurationReviewDialog(wxWindow* parent,
    const std::vector<Item>& machines, const std::vector<Item>& servers,
    const std::string& commands, const wxString& leftOut)
  : wxDialog(parent, wxID_ANY, _("What the File Brings"), wxDefaultPosition,
             wxDefaultSize, wxDEFAULT_DIALOG_STYLE|wxRESIZE_BORDER),
    p_machines(machines), p_servers(servers)
{
  wxBoxSizer* top = new wxBoxSizer(wxVERTICAL);
  top->Add(new ewxStaticText(this, wxID_ANY,
      _("Nothing is changed yet. ECCE sends your passwords and jobs to these addresses.\n"
        "Load the file only if you know who made it.")), 0, wxALL, 2*PAD);

  wxScrolledWindow* page = new wxScrolledWindow(this, wxID_ANY,
      wxDefaultPosition, wxDefaultSize, wxVSCROLL);
  page->SetScrollRate(0, 10);
  wxBoxSizer* column = new wxBoxSizer(wxVERTICAL);
  if (!leftOut.empty()) {
    wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, page, _("Left out"));
    ewxStaticText* reasons =
        new ewxStaticText(box->GetStaticBox(), wxID_ANY, leftOut);
    reasons->Wrap(600);
    box->Add(reasons, 0, wxALL, PAD);
    column->Add(box, 0, wxGROW|wxALL, PAD);
  }
  addList(page, column, _("Machines"), p_machines, p_machineTicks, false);
  addList(page, column, _("Data servers"), p_servers, p_serverTicks, true);
  if (!commands.empty()) {
    wxCollapsiblePane* fold = new wxCollapsiblePane(page, wxID_ANY,
        _("Commands and set-up lines"), wxDefaultPosition, wxDefaultSize,
        wxCP_DEFAULT_STYLE|wxCP_NO_TLW_RESIZE);
    wxTextCtrl* all = new wxTextCtrl(fold->GetPane(), wxID_ANY, text(commands),
        wxDefaultPosition, wxSize(-1, 200),
        wxTE_MULTILINE|wxTE_READONLY|wxTE_DONTWRAP);
    wxBoxSizer* inner = new wxBoxSizer(wxVERTICAL);
    inner->Add(all, 1, wxGROW);
    fold->GetPane()->SetSizer(inner);
    fold->Bind(wxEVT_COLLAPSIBLEPANE_CHANGED,
               [page, fold](wxCollapsiblePaneEvent&) {
      page->Layout();
      page->FitInside();
      if (fold->IsExpanded()) page->Scroll(0, page->GetScrollRange(wxVERTICAL));
    });
    column->Add(fold, 0, wxGROW|wxALL, PAD);
  }
  page->SetSizer(column);
  const wxSize whole = column->GetMinSize();
  const int room = wxDisplay(parent != nullptr && parent->IsShown() ? parent : this)
                       .GetClientArea().height / 2;
  // Room for the commands, which open inside the page.
  page->SetMinSize(wxSize(
      std::max(whole.x + wxSystemSettings::GetMetric(wxSYS_VSCROLL_X), 560),
      std::min(whole.y + (commands.empty() ? 0 : 120), room)));
  page->FitInside();
  top->Add(page, 1, wxGROW|wxLEFT|wxRIGHT, PAD);

  wxString how = _("Merge: adds what is in the file; the rest of your settings stay.\n"
      "Replace: also removes your other ECCE data servers, and your settings of these machines that the file does not have.\n"
      "SSH folders and your other machines stay in both cases.");
  if (!p_machines.empty())
    how += "\n" + wxString(_("Next, ECCE asks for your user name, project and run directory on each machine."));
  ewxStaticText* note = new ewxStaticText(this, wxID_ANY, how);
  note->Wrap(page->GetMinSize().x);
  top->Add(note, 0, wxALL, 2*PAD);

  wxBoxSizer* buttons = new wxBoxSizer(wxHORIZONTAL);
  buttons->AddStretchSpacer();
  for (const auto& b : { std::make_pair((int)wxID_CANCEL, wxString(_("Cancel"))),
                         std::make_pair((int)wxID_NO, wxString(_("Replace"))),
                         std::make_pair((int)wxID_YES, wxString(_("Merge"))) }) {
    ewxButton* button = new ewxButton(this, b.first, b.second);
    const int id = b.first;
    button->Bind(wxEVT_BUTTON, [this, id](wxCommandEvent&) { EndModal(id); });
    buttons->Add(button, 0, wxLEFT, PAD);
  }
  top->Add(buttons, 0, wxGROW|wxALL, 2*PAD);
  SetSizerAndFit(top);
  CentreOnParent();
}


void ConfigurationReviewDialog::addList(wxScrolledWindow* page, wxSizer* column,
    const wxString& title, const Items& items, std::vector<wxCheckBox*>& ticks,
    bool server)
{
  if (items.empty()) return;
  wxStaticBoxSizer* box = new wxStaticBoxSizer(wxVERTICAL, page, title);
  wxWindow* sb = box->GetStaticBox();
  for (const Item& item : items) {
    wxString line = text(item.name) + ":  " + place(item.address, item.frontend);
    if (server)
      line += "\n      " + wxString(item.certificate
          ? _("The file has a certificate, which ECCE will trust for this address.")
          : _("No certificate in the file."));
    box->Add(new ewxStaticText(sb, wxID_ANY, line), 0, wxALL, PAD);
    wxCheckBox* tick = nullptr;
    if (item.changed) {
      wxString warning;
      if (!item.oldAddress.empty() &&
          (item.oldAddress != item.address || item.oldFrontend != item.frontend))
        warning = wxString::Format(_("You already have %s, at another address: %s"),
            text(item.name), place(item.oldAddress, item.oldFrontend));
      if (item.newCertificate)
        warning += (warning.empty() ? wxString() : wxString("\n")) +
            wxString(_("You already trust another certificate for this address."));
      ewxStaticText* mark = new ewxStaticText(sb, wxID_ANY, warning);
      mark->SetForegroundColour(wxColour(128, 0, 0));
      box->Add(mark, 0, wxLEFT|wxRIGHT, 4*PAD);
      tick = new wxCheckBox(sb, wxID_ANY, item.newCertificate
          ? _("Use what the file has instead (ask the person who made the file)")
          : _("Use the address of the file instead"));
      tick->SetValue(false);
      box->Add(tick, 0, wxLEFT|wxRIGHT|wxBOTTOM, 4*PAD);
    }
    ticks.push_back(tick);
  }
  column->Add(box, 0, wxGROW|wxALL, PAD);
}


ConfigurationReviewDialog::Items ConfigurationReviewDialog::answered(
    Items items, const std::vector<wxCheckBox*>& ticks)
{
  for (size_t i = 0; i < items.size() && i < ticks.size(); ++i)
    items[i].accepted = ticks[i] == nullptr || ticks[i]->GetValue();
  return items;
}


std::vector<Item> ConfigurationReviewDialog::machines() const
{ return answered(p_machines, p_machineTicks); }


std::vector<Item> ConfigurationReviewDialog::servers() const
{ return answered(p_servers, p_serverTicks); }


int ConfigurationReviewDialog::tickForTest(const std::string& name, bool on)
{
  for (int list = 0; list < 2; ++list) {
    const Items& items = list ? p_servers : p_machines;
    const std::vector<wxCheckBox*>& ticks = list ? p_serverTicks : p_machineTicks;
    for (size_t i = 0; i < ticks.size(); ++i)
      if (items[i].name == name) {
        if (ticks[i] == nullptr) return -1;
        ticks[i]->SetValue(on);
        return on ? 1 : 0;
      }
  }
  return -1;
}
