#include <algorithm>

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
               _("A picture of the 3-D view drawn by ECCE itself, shaded as\n"
                 "POV-Ray draws ECCE's .pov export. Larger pictures and Best\n"
                 "take longer.")),
           0, wxALL, 10);

  wxFlexGridSizer *grid = new wxFlexGridSizer(2, 8, 10);
  grid->Add(new wxStaticText(this, wxID_ANY, _("Look:")), 0, wxALIGN_CENTER_VERTICAL);
  p_look = new wxChoice(this, wxID_ANY);
  p_look->Append(_("Plain (as the viewer, fast)"));
  p_look->Append(_("Glossy (as POV-Ray)"));
  p_look->Append(_("Soft (glossy, soft shadows, ambient occlusion)"));
  p_look->Append(_("Publication (soft, outlines, more samples)"));
  p_look->SetName("RayTraceLook");
  grid->Add(p_look);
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
  p_quality->SetName("RayTraceQuality");
  grid->Add(p_quality);
  top->Add(grid, 0, wxLEFT | wxRIGHT, 10);

  p_shadows = new wxCheckBox(this, wxID_ANY, _("Soft shadows (part of the light from the upper left)"));
  p_ao = new wxCheckBox(this, wxID_ANY, _("Ambient occlusion (darker in crevices)"));
  p_outlines = new wxCheckBox(this, wxID_ANY, _("Black outlines"));
  p_fog = new wxCheckBox(this, wxID_ANY, _("Depth cueing (the back fades)"));
  p_fit = new wxCheckBox(this, wxID_ANY, _("Fill the picture with the structure"));
  p_fit->SetValue(opt.fit);
  p_white = new wxCheckBox(this, wxID_ANY, _("White background (else the view's)"));
  p_white->SetValue(white);
  p_gradient = new wxCheckBox(this, wxID_ANY, _("Light grey gradient background"));
  p_gradient->SetValue(opt.gradient);
  for (wxCheckBox *b : {p_shadows, p_ao, p_outlines, p_fog, p_fit, p_white, p_gradient})
    top->Add(b, 0, wxLEFT | wxRIGHT | wxTOP, 10);
  showOptions(opt);
  p_look->Bind(wxEVT_CHOICE, [this](wxCommandEvent &) {
    raytrace::Options o = options();
    const int l = p_look->GetSelection();
    raytrace::applyLook((raytrace::Look)std::max(0, l), o);
    showOptions(o);
  });

  wxSizer *buttons = CreateStdDialogButtonSizer(wxOK | wxCANCEL);
  if (buttons) top->Add(buttons, 0, wxEXPAND | wxALL, 10);
  SetSizerAndFit(top);
}

void RayTraceOptionsDialog::showOptions(const raytrace::Options &opt)
{
  p_look->SetSelection((int)opt.look);   // the choices in the order of raytrace::Look
  p_quality->SetSelection(opt.quality == raytrace::DRAFT ? 0 : (opt.quality == raytrace::BEST ? 2 : 1));
  p_shadows->SetValue(opt.softShadows);
  p_ao->SetValue(opt.ambientOcclusion);
  p_outlines->SetValue(opt.outlines);
  p_fog->SetValue(opt.depthCue > 0);
}

raytrace::Options RayTraceOptionsDialog::options() const
{
  raytrace::Options o = p_start;
  o.width = p_width->GetValue();
  o.height = p_height->GetValue();
  const int l = p_look->GetSelection();
  o.look = (raytrace::Look)std::max(0, l);
  const int q = p_quality->GetSelection();
  o.quality = q == 0 ? raytrace::DRAFT : (q == 2 ? raytrace::BEST : raytrace::GOOD);
  o.softShadows = p_shadows->GetValue();
  o.ambientOcclusion = p_ao->GetValue();
  o.outlines = p_outlines->GetValue();
  o.depthCue = p_fog->GetValue() ? 0.25f : 0.0f;
  o.gradient = p_gradient->GetValue();
  o.fit = p_fit->GetValue();
  return o;
}

bool RayTraceOptionsDialog::white() const
{
  return p_white->GetValue();
}
