#include "wxgui/OptionsFold.H"

#include <algorithm>
#include <vector>

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/slider.h>
#include <wx/spinctrl.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

#include "wxgui/ewxConfig.H"

namespace {
const char *INIFILE = "wxbuilder.ini";
//  About two rows of controls: the least an open fold may shrink to.
const int FLOOR = 80;

wxString foldLabel(bool open)
{
  return wxString::FromUTF8(open ? "Options \xE2\x96\xBE" : "Options \xE2\x96\xB8");
}

wxString controlName(wxWindow *w)
{
  wxString name = dynamic_cast<wxTextCtrl*>(w) ? wxString() : w->GetLabel();
  name.Replace("\n", " ");
  return name.empty() ? wxString(w->GetClassInfo()->GetClassName()) : name;
}
}

//  Not a wxCollapsiblePane: that resizes the docked frame when it toggles.
OptionsFold::OptionsFold(wxWindow *panel, const char *key, const wxString& tip,
                         long buttonStyle)
  : wxScrolledWindow(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                     wxVSCROLL | wxTAB_TRAVERSAL),
    p_panel(panel),
    p_button(new wxButton(panel, wxID_ANY, foldLabel(false), wxDefaultPosition,
                          wxDefaultSize, buttonStyle)),
    p_key(key)
{
  p_button->SetToolTip(tip);
  p_button->MoveBeforeInTabOrder(this);
  SetScrollRate(0, 10);
  Hide();
}

void OptionsFold::start(wxWindow *plot)
{
  p_plot = plot;
  if (ewxConfig *cfg = ewxConfig::getConfig(INIFILE)) cfg->Read(p_key, &p_open, false);
  p_button->SetLabel(foldLabel(p_open));
  Show(p_open);
  p_button->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { setOpen(!p_open); });
  //  Before the panel's own layout, which follows in the default handler.
  p_panel->Bind(wxEVT_SIZE, [this](wxSizeEvent& event) {
    event.Skip();
    const wxSize size = p_panel->GetClientSize();
    fit(size.x, size.y);
  });
  refit();
}

void OptionsFold::setOpen(bool open)
{
  p_open = open;
  p_button->SetLabel(foldLabel(open));
  Show(open);
  refit();
  if (ewxConfig *cfg = ewxConfig::getConfig(INIFILE)) {
    cfg->Write(p_key, open);
    cfg->Flush();   // the Builder may be closed without writing the file
  }
}

void OptionsFold::refit()
{
  const wxSize size = p_panel->GetClientSize();
  fit(size.x, size.y);
  p_panel->Layout();
}

//  Wrapped rows report a height for the width they last had, so lay them out
//  at this width and take the lowest edge.
int OptionsFold::contentHeight(int width)
{
  GetSizer()->SetMinSize(1, 1);
  GetSizer()->SetDimension(0, 0, width, 10000);
  int bottom = 0;
  for (wxSizerItem *item : GetSizer()->GetChildren()) {
    if (!item->IsShown()) continue;
    const int border = item->GetFlag() & wxBOTTOM ? item->GetBorder() : 0;
    bottom = std::max(bottom, item->GetRect().GetBottom() + 1 + border);
  }
  return bottom;
}

void OptionsFold::fit(int w, int h)
{
  wxSizer *outer = p_panel->GetSizer();
  wxSizerItem *own = outer ? outer->GetItem(this, true) : nullptr;
  if (!own || !p_open || !GetSizer() || w < 40 || h < 40) return;
  int border = 0;
  if (own->GetFlag() & wxLEFT) border += own->GetBorder();
  if (own->GetFlag() & wxRIGHT) border += own->GetBorder();
  const int bar = std::max(16, wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, this));
  const int inner = std::max(40, w - border - bar);
  if (p_onWidth) p_onWidth(inner);
  p_content = contentHeight(inner);
  GetSizer()->SetMinSize(1, p_content);

  SetMinSize(wxSize(60, FLOOR));
  outer->SetDimension(0, 0, w, h);   // the other wrapped rows get this width too
  const int room = h - (outer->GetMinSize().y - FLOOR);
  const int plot = p_plot ? p_plot->GetEffectiveMinSize().y : 0;
  const int most = std::min(room, (room + plot) / 2);
  SetMinSize(wxSize(60, std::min(p_content, std::max(FLOOR, most))));
  outer->SetDimension(0, 0, w, h);
  FitInside();
  Layout();   // measuring moved the controls; an unchanged size lays out nothing
}

bool OptionsFold::Layout()
{
  if (!GetSizer()) return false;
  const wxSize client = GetClientSize();
  GetSizer()->SetDimension(CalcScrolledPosition(wxPoint(0, 0)),
                           wxSize(client.x, std::max(client.y, p_content)));
  return true;
}

OptionsFold *OptionsFold::find(wxWindow *root)
{
  if (!root) return nullptr;
  if (auto *fold = dynamic_cast<OptionsFold*>(root)) return fold;
  for (wxWindow *child : root->GetChildren())
    if (OptionsFold *fold = child->IsTopLevel() ? nullptr : find(child)) return fold;
  return nullptr;
}

wxString OptionsFold::state() const
{
  wxString out = wxString::Format("open=%d", p_open ? 1 : 0);
  wxString label;
  for (wxWindow *c : GetChildren()) {
    if (!c->IsShown()) continue;
    wxString value;
    if (auto *text = dynamic_cast<wxStaticText*>(c)) { label = controlName(text); continue; }
    if (auto *choice = dynamic_cast<wxChoice*>(c)) value = choice->GetStringSelection();
    else if (auto *check = dynamic_cast<wxCheckBox*>(c)) {
      label = controlName(check);
      value = check->GetValue() ? "1" : "0";
    }
    else if (auto *text = dynamic_cast<wxTextCtrl*>(c)) value = text->GetValue();
    else if (auto *spin = dynamic_cast<wxSpinCtrl*>(c)) value = wxString::Format("%d", spin->GetValue());
    else if (auto *slider = dynamic_cast<wxSlider*>(c)) value = wxString::Format("%d", slider->GetValue());
    else continue;
    out += " " + label + "=" + value + ";";
  }
  return out;
}

wxString OptionsFold::layoutReport(int w, int h)
{
  wxSizer *outer = p_panel->GetSizer();
  if (!outer) return "no layout";
  fit(w, h);
  outer->SetDimension(0, 0, w, h);
  wxString shown, cut;
  auto note = [&](wxWindow *c, bool bad) {
    shown += (shown.empty() ? "" : ",") + controlName(c);
    if (bad) {
      const wxRect r = c->GetRect();
      cut += wxString::Format("%s%s(x=%d y=%d w=%d h=%d best=%d)", cut.empty() ? "" : ",",
                              controlName(c), r.x, r.y, r.width, r.height, c->GetBestSize().x);
    }
  };
  for (wxWindow *c : p_panel->GetChildren()) {
    if (!c->IsShown() || c->IsTopLevel() || !dynamic_cast<wxControl*>(c) ||
        dynamic_cast<wxStaticText*>(c)) continue;
    const wxRect r = c->GetRect();
    note(c, r.x < 0 || r.GetRight() >= w || r.GetBottom() >= h);
  }
  if (IsShown()) {
    const wxSize inside = GetVirtualSize();
    if (GetRect().GetBottom() >= h) note(this, true);
    for (wxWindow *c : GetChildren()) {
      if (!c->IsShown() || dynamic_cast<wxStaticBox*>(c)) continue;
      const wxRect r(CalcUnscrolledPosition(c->GetPosition()), c->GetSize());
      //  A text box, slider or list may be narrower than its content.
      const bool whole = dynamic_cast<wxButton*>(c) || dynamic_cast<wxCheckBox*>(c) ||
                         dynamic_cast<wxStaticText*>(c) || dynamic_cast<wxChoice*>(c);
      note(c, r.x < 0 || r.GetRight() >= GetClientSize().x || r.GetBottom() >= inside.y ||
              (whole && r.width + 1 < c->GetBestSize().x));
    }
  }
  const wxString sizes = wxString::Format("fold=%d inside=%d plot=%d", IsShown() ? GetSize().y : 0,
      IsShown() ? GetVirtualSize().y : 0, p_plot ? p_plot->GetSize().y : 0);
  refit();
  return sizes + " shown=[" + shown + "] cut=[" + cut + "]";
}
