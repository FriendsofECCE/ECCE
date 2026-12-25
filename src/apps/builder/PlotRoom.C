/** Finds and measures the plots of a property panel. */

#include <algorithm>

#include <wx/scrolwin.h>
#include <wx/sizer.h>

#include "wxgui/PlotWindow.H"

#include "PlotRoom.H"

std::vector<wxWindow*> PlotRoom::plots(wxWindow *panel)
{
  std::vector<wxWindow*> found;
  if (!panel) return found;
  for (wxWindow *child : panel->GetChildren()) {
    if (child->IsTopLevel() || !child->IsShown()) continue;
    if (dynamic_cast<PlotWindow*>(child)) {
      found.push_back(child);
    } else {
      const std::vector<wxWindow*> inner = plots(child);
      found.insert(found.end(), inner.begin(), inner.end());
    }
  }
  return found;
}

int PlotRoom::seen(wxWindow *plot, wxWindow *panel)
{
  wxRect r(plot->GetScreenPosition(), plot->GetSize());
  for (wxWindow *w = plot->GetParent(); w; w = w->GetParent()) {
    r.Intersect(wxRect(w->ClientToScreen(wxPoint(0, 0)), w->GetClientSize()));
    if (w == panel) break;
  }
  return r.IsEmpty() ? 0 : r.height;
}

void PlotRoom::raiseFloors(const std::vector<wxWindow*>& plots, wxWindow *panel)
{
  for (size_t i = 0; i < plots.size(); i++) {
    const wxSize least = plots[i]->GetMinSize();
    const int floor = i == 0 ? LEAST : LOW;
    if (least.y < floor) plots[i]->SetMinSize(wxSize(least.x, floor));
    //  A height set on a window around the plot hides the plot's floor from
    //  the panel's sizer; it takes the height of its content instead.
    for (wxWindow *w = plots[i]->GetParent(); w && w != panel; w = w->GetParent()) {
      if (dynamic_cast<wxScrolledWindow*>(w)) break;
      if (!w->GetSizer()) continue;
      const int set = w->GetMinHeight();
      if (set >= 0 && set < w->GetSizer()->GetMinSize().y)
        w->SetMinSize(wxSize(w->GetMinWidth(), -1));
    }
  }
}

//  True when <w> is in <item>, in a sizer of it or inside a window of it.
static bool holds(wxSizerItem *item, wxWindow *w)
{
  if (item->IsWindow()) {
    for (; w; w = w->GetParent()) {
      if (w == item->GetWindow()) return true;
      if (w->IsTopLevel()) break;
    }
    return false;
  }
  if (item->IsSizer())
    for (wxSizerItem *inner : item->GetSizer()->GetChildren())
      if (holds(inner, w)) return true;
  return false;
}

void PlotRoom::Order::restore()
{
  if (p_item && p_host && p_host->GetSizer()) {
    wxSizerItemList& items = p_host->GetSizer()->GetChildren();
    //  Only while the panel has not put its content together anew.
    if (items.GetCount() > p_from && items.GetFirst()->GetData() == p_item) {
      items.Erase(items.GetFirst());
      if (p_from < items.GetCount()) items.Insert(p_from, p_item);
      else items.Append(p_item);
    }
  }
  p_item = nullptr;
}

int PlotRoom::Order::arrange(wxWindow *panel, wxWindow *plot, const wxSize& client)
{
  restore();
  p_host = panel;
  for (wxWindow *w = plot->GetParent(); w && w != panel; w = w->GetParent())
    if (dynamic_cast<wxScrolledWindow*>(w) && w->GetSizer()) {
      p_host = w;
      break;
    }
  if (p_host != panel && p_host->GetMinSize().y < LEAST + 4)
    p_host->SetMinSize(wxSize(p_host->GetMinSize().x, LEAST + 4));
  //  Rows know how they wrap once they have been laid out at this width.
  panel->GetSizer()->SetDimension(wxPoint(0, 0), client);
  int height = client.y, around = 0;
  if (p_host != panel) {
    height = p_host->GetClientSize().y;
    around = std::max(0, client.y - height);
  }
  wxBoxSizer *box = dynamic_cast<wxBoxSizer*>(p_host->GetSizer());
  if (!box || box->GetOrientation() != wxVERTICAL) return around + LEAST;
  box->GetMinSize();
  int bottom = 0;
  size_t index = 0;
  for (wxSizerItem *item : box->GetChildren()) {
    if (item->IsShown()) bottom += item->GetMinSizeWithBorder().y;
    if (holds(item, plot)) {
      if (index > 0 && bottom > height) {
        p_item = item;
        p_from = index;
      }
      break;
    }
    index++;
  }
  if (p_item) {
    wxSizerItemList& items = box->GetChildren();
    items.Erase(items.Item(p_from));
    items.Insert(p_item);
    if (p_host != panel) p_host->Layout();
  }
  return around + bottom;
}
