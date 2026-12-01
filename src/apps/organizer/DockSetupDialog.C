#include "DockSetupDialog.H"

#include <memory>
#include <wx/bmpcbox.h>
#include <wx/button.h>
#include <wx/image.h>
#include <wx/log.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "dsm/ChemistryTask.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Series.H"
#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"
#include "util/SFile.H"
#include "util/TempStorage.H"

static wxBitmap thumbnailOf(const std::string& url)
{
  wxBitmap bmp;
  ChemistryTask *ct = dynamic_cast<ChemistryTask*>(EDSIFactory::getResource(EcceURL(url)));
  if (!ct) return bmp;
  SFile *tmp = TempStorage::getTempFile();
  if (ct->getThumbnail(tmp)) {
    wxLogNull quiet;
    wxImage img(tmp->path(), wxBITMAP_TYPE_JPEG);
    if (img.IsOk()) bmp = wxBitmap(img.Scale(48, 48, wxIMAGE_QUALITY_HIGH));
  }
  tmp->remove();
  delete tmp;
  return bmp;
}

DockSetupDialog::DockSetupDialog(wxWindow *parent, const EcceURL& folder,
                                 const std::string& preselect)
  : wxDialog(parent, wxID_ANY, _("Docking set-up")), p_folder(folder)
{
  p_items = DockSetupCalc::structures(folder);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  p_receptor = new wxBitmapComboBox(this, wxID_ANY, "", wxDefaultPosition, wxSize(360, -1),
                                    0, nullptr, wxCB_READONLY);
  p_ligand = new wxBitmapComboBox(this, wxID_ANY, "", wxDefaultPosition, wxSize(360, -1),
                                  0, nullptr, wxCB_READONLY);
  p_receptor->SetName("dock-receptor");
  p_ligand->SetName("dock-ligand");
  // Neither picker takes typed text: a structure outside the project has no name or thumbnail.
  p_receptor->Append(_("(choose)"));
  p_ligand->Append(_("(choose)"));
  int pre = 0;
  for (size_t i = 0; i < p_items.size(); i++) {
    const wxBitmap b = thumbnailOf(p_items[i].url);
    const wxString n = wxString::FromUTF8(p_items[i].name.c_str());
    p_receptor->Append(n, b);
    p_ligand->Append(n, b);
    if (p_items[i].url == preselect && p_items[i].protein) pre = (int)i + 1;
  }
  p_receptor->SetSelection(pre);
  p_ligand->SetSelection(0);
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 5, 5);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Receptor")), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_receptor);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Ligand")), 0, wxALIGN_CENTER_VERTICAL);
  grid->Add(p_ligand);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Name")), 0, wxALIGN_CENTER_VERTICAL);
  p_name = new wxTextCtrl(this, wxID_ANY, "docking");
  grid->Add(p_name, 1, wxEXPAND);
  top->Add(grid, 0, wxALL, 10);
  p_summary = new wxStaticText(this, wxID_ANY, "");
  top->Add(p_summary, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
  wxStdDialogButtonSizer *bs = new wxStdDialogButtonSizer();
  wxButton *create = new wxButton(this, wxID_OK, _("Create"));
  bs->AddButton(create);
  bs->AddButton(new wxButton(this, wxID_CANCEL));
  bs->Realize();
  top->Add(bs, 0, wxEXPAND | wxALL, 10);
  SetSizerAndFit(top);
  p_receptor->Bind(wxEVT_COMBOBOX, &DockSetupDialog::OnChange, this);
  p_ligand->Bind(wxEVT_COMBOBOX, &DockSetupDialog::OnChange, this);
  refresh();
}

std::string DockSetupDialog::receptorUrl() const
{
  const int i = p_receptor->GetSelection();
  return i > 0 ? p_items[i - 1].url : std::string();
}

std::string DockSetupDialog::ligandUrl() const
{
  const int i = p_ligand->GetSelection();
  return i > 0 ? p_items[i - 1].url : std::string();
}

std::string DockSetupDialog::calcName() const { return p_name->GetValue().ToStdString(); }

void DockSetupDialog::OnChange(wxCommandEvent&) { refresh(); }

void DockSetupDialog::refresh()
{
  std::string rn, ln, why;
  std::unique_ptr<Fragment> r, l;
  if (!receptorUrl().empty()) r.reset(Series::structure(receptorUrl(), "", rn, why));
  if (!ligandUrl().empty()) l.reset(Series::structure(ligandUrl(), "", ln, why));
  p_summary->SetLabel(wxString::FromUTF8(DockSetup::summaryLine(rn, r.get(), ln, l.get()).c_str()));
  FindWindow(wxID_OK)->Enable(r && l && receptorUrl() != ligandUrl());
  Layout();
}
