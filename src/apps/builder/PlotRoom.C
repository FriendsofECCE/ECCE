/** Finds and measures the plots of a property panel. */

#include <wx/window.h>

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
