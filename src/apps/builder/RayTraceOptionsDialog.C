#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/sizer.h>
#include <wx/spinctrl.h>
#include <wx/stattext.h>

#include "RayTraceOptionsDialog.H"

RayTraceOptionsDialog::RayTraceOptionsDialog(wxWindow *parent, const raytrace::Options &opt,
                                             bool white)
  : wxDialog(parent, wxID_ANY, _("Ray-traced Image"), wxDefaultPosition, wxDefaultSize,
             wxDEFAULT_DIALOG_STYLE),
    p_start(opt)
{
  SetName("RayTraceOptionsDialog");
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL);
  top->Add(new wxStaticText(this, wxID_ANY,
               _("A picture of the 3-D view with shadows and soft shading,\n"
                 "drawn by ECCE itself. Larger pictures and Best take longer.")),
           0, wxALL, 10);

  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 8, 10);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Width (pixels):")), 0, wxALIGN_CENTER_VERTICAL);
  p_width = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                           wxSP_ARROW_KEYS, 16, 8000, opt.width);
  p_width->SetName("RayTraceWidth");
  grid->Add(p_width);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Height (pixels):")), 0, wxALIGN_CENTER_VERTICAL);
  p_height = new wxSpinCtrl(this, wxID_ANY, wxEmptyString, wxDefaultPosition, wxDefaultSize,
                            wxSP_ARROW_KEYS, 16, 8000, opt.height);
  p_height->SetName("RayTraceHeight");
  grid->Add(p_height);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Quality:")), 0, wxALIGN_CENTER_VERTICAL);
  p_quality = new wxChoice(this, wxID_ANY);
  p_quality->Append(_("Draft (fast, rough edges)"));
  p_quality->Append(_("Good"));
  p_quality->Append(_("Best (slow)"));
  p_quality->SetSelection(opt.quality == raytrace::DRAFT ? 0 : (opt.quality == raytrace::BEST ? 2 : 1));
  p_quality->SetName("RayTraceQuality");
  grid->Add(p_quality);
  top->Add(grid, 0, wxLEFT | wxRIGHT, 10);

  p_shadows = new wxCheckBox(this, wxID_ANY, _("Shadows"));
  p_shadows->SetValue(opt.shadows);
  p_ao = new wxCheckBox(this, wxID_ANY, _("Ambient occlusion (darker in crevices)"));
  p_ao->SetValue(opt.ambientOcclusion);
  p_outlines = new wxCheckBox(this, wxID_ANY, _("Black outlines"));
  p_outlines->SetValue(opt.outlines);
  p_white = new wxCheckBox(this, wxID_ANY, _("White background (else the view's)"));
  p_white->SetValue(white);
  for (wxCheckBox *b : {p_shadows, p_ao, p_outlines, p_white})
    top->Add(b, 0, wxLEFT | wxRIGHT | wxTOP, 10);

  wxSizer *buttons = CreateStdDialogButtonSizer(wxOK | wxCANCEL);
  if (buttons) top->Add(buttons, 0, wxEXPAND | wxALL, 10);
  SetSizerAndFit(top);
}

raytrace::Options RayTraceOptionsDialog::options() const
{
  raytrace::Options o = p_start;
  o.width = p_width->GetValue();
  o.height = p_height->GetValue();
  const int q = p_quality->GetSelection();
  o.quality = q == 0 ? raytrace::DRAFT : (q == 2 ? raytrace::BEST : raytrace::GOOD);
  o.shadows = p_shadows->GetValue();
  o.ambientOcclusion = p_ao->GetValue();
  o.outlines = p_outlines->GetValue();
  return o;
}

bool RayTraceOptionsDialog::white() const
{
  return p_white->GetValue();
}
