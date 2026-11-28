#include "PocketPicker.H"
#include <wx/button.h>
#include <wx/listctrl.h>
#include <wx/sizer.h>
#include <wx/stattext.h>

PocketPicker::PocketPicker(wxWindow *parent, std::function<void(int)> onSelect,
                           std::function<void()> onUse)
  : wxDialog(parent, wxID_ANY, "Binding Pockets", wxDefaultPosition,
             wxSize(560, 300), wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER),
    p_onSelect(onSelect)
{
  SetName("PocketPicker");
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  p_note = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_note, 0, wxALL | wxEXPAND, 6);
  p_list = new wxListCtrl(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                          wxLC_REPORT | wxLC_SINGLE_SEL);
  p_list->AppendColumn("#", wxLIST_FORMAT_LEFT, 36);
  p_list->AppendColumn("Volume (\xC3\x85\xC2\xB3)", wxLIST_FORMAT_RIGHT, 90);
  p_list->AppendColumn("Enclosure", wxLIST_FORMAT_RIGHT, 80);
  p_list->AppendColumn("Lining residues", wxLIST_FORMAT_LEFT, 320);
  top->Add(p_list, 1, wxLEFT | wxRIGHT | wxEXPAND, 6);
  p_status = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_status, 0, wxALL | wxEXPAND, 6);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  p_use = new wxButton(this, wxID_ANY, "Use for search box");
  p_use->SetName("PocketUse");
  wxButton *close = new wxButton(this, wxID_CLOSE, "Close");
  row->Add(p_use, 0, wxALL, 6);
  row->AddStretchSpacer();
  row->Add(close, 0, wxALL, 6);
  top->Add(row, 0, wxEXPAND);
  SetSizer(top);
  p_list->Bind(wxEVT_LIST_ITEM_SELECTED, &PocketPicker::onItem, this);
  p_use->Bind(wxEVT_BUTTON, [onUse](wxCommandEvent&) { onUse(); });
  close->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { Hide(); });
}

void PocketPicker::setRows(const std::vector<Row>& rows, const std::string& note)
{
  p_quiet = true;
  p_list->DeleteAllItems();
  p_sel = 0;
  p_rows = (int)rows.size();
  for (size_t i = 0; i < rows.size(); i++) {
    long k = p_list->InsertItem((long)i, wxString::Format("%d", (int)i + 1));
    p_list->SetItem(k, 1, wxString::Format("%.0f", rows[i].volume));
    p_list->SetItem(k, 2, wxString::Format("%.1f", rows[i].enclosure));
    p_list->SetItem(k, 3, wxString::FromUTF8(rows[i].lining));
  }
  p_note->SetLabel(wxString::FromUTF8(note));
  p_quiet = false;
}

void PocketPicker::select(int n)
{
  if (n < 1 || n > p_rows) return;
  p_quiet = true;
  p_list->SetItemState(n - 1, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,
                       wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);
  p_list->EnsureVisible(n - 1);
  p_quiet = false;
  p_sel = n;
}

void PocketPicker::onItem(wxListEvent& e)
{
  if (p_quiet) return;
  p_sel = (int)e.GetIndex() + 1;
  if (p_onSelect) p_onSelect(p_sel);
}

void PocketPicker::setCanUse(bool can, const std::string& why)
{
  p_use->Enable(can);
  p_use->SetToolTip(wxString::FromUTF8(can ? "Place the Vina search box around the selected pocket" : why));
}

bool PocketPicker::canUse() const { return p_use->IsEnabled(); }

void PocketPicker::setStatus(const std::string& text)
{
  p_status->SetLabel(wxString::FromUTF8(text));
}
