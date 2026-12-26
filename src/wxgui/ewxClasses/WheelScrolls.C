#include "wxgui/WheelScrolls.H"
#include <algorithm>
#include <cmath>
#include <set>
#include "wx/wx.h"
#include "wx/combobox.h"
#include "wx/combo.h"
#include "wx/eventfilter.h"
#include "wx/scrolwin.h"
#include "wx/slider.h"
#include "wx/spinctrl.h"
#ifdef __WXMSW__
#include "wx/msw/wrapwin.h"
#endif
#ifdef __WXGTK__
#include <gtk/gtk.h>
#endif

namespace {

std::set<const wxObject*> g_dials;    // see wheelTurnsField

bool isNumber(wxObject *o)
{
  return dynamic_cast<wxSpinCtrl*>(o) || dynamic_cast<wxSpinCtrlDouble*>(o);
}

bool isList(wxObject *o)
{
  return dynamic_cast<wxChoice*>(o) || dynamic_cast<wxComboBox*>(o) ||
         dynamic_cast<wxComboCtrl*>(o);
}

// The number field, list or slider that would take the wheel, or null.  Some
// systems send the event to the text part inside the field.
wxWindow *valueField(wxObject *o)
{
  wxWindow *w = dynamic_cast<wxWindow*>(o);
  if (!w) return nullptr;
  if (isNumber(w) || isList(w) || dynamic_cast<wxSlider*>(w)) return w;
  wxWindow *up = w->IsTopLevel() ? nullptr : w->GetParent();
  return up && (isNumber(up) || isList(up)) ? up : nullptr;
}

bool isDroppedDown(wxWindow *field)
{
  if (wxComboCtrl *c = dynamic_cast<wxComboCtrl*>(field)) return c->IsPopupShown();
#ifdef __WXMSW__
  // Windows sends the wheel of the open list to the field itself.
  return isList(field) &&
         ::SendMessage((HWND)field->GetHWND(), CB_GETDROPPEDSTATE, 0, 0) != 0;
#else
  return false;                      // the open list is a window of its own
#endif
}

class WheelFilter : public wxEventFilter
{
  public:
    int FilterEvent(wxEvent& ev) override
    {
      if (ev.GetEventType() != wxEVT_MOUSEWHEEL) return Event_Skip;
      wxWindow *field = valueField(ev.GetEventObject());
      if (!field || isDroppedDown(field)) return Event_Skip;
      const wxMouseEvent& e = static_cast<wxMouseEvent&>(ev);
      if (e.GetWheelAxis() != wxMOUSE_WHEEL_VERTICAL || e.GetWheelDelta() == 0)
        return Event_Skip;
      // An inner scroller with nothing to scroll passes the wheel on, but
      // the field stays as it is.
      bool inPanel = false;
      for (wxWindow *w = field->GetParent(); w && !w->IsTopLevel(); w = w->GetParent()) {
        wxScrollHelper *sh = dynamic_cast<wxScrollHelper*>(w);
        if (!sh) continue;
        inPanel = true;
        int ux = 0, uy = 0;
        sh->GetScrollPixelsPerUnit(&ux, &uy);
        const int view = w->GetClientSize().y;
        if (uy <= 0 || w->GetVirtualSize().y <= view) continue;
        // The step GTK's own scrolled windows take, in whole scroll units.
        if (field != p_field) p_rest = 0;
        p_field = field;
        p_rest -= std::pow((double)view, 2.0 / 3) * e.GetWheelRotation() /
                  e.GetWheelDelta() / uy;
        const int units = (int)p_rest;
        p_rest -= units;
        sh->Scroll(-1, std::max(0, sh->GetViewStart().y + units));
        break;
      }
      // Outside a panel a slider (a frame, a level) and a dial are turned.
      const bool keeps = isList(field) || (isNumber(field) && !g_dials.count(field));
      return inPanel || keeps ? Event_Processed : Event_Skip;
    }

  private:
    wxWindow *p_field = nullptr;     // compared only, never used
    double p_rest = 0;               // of a unit, from a fine-stepped wheel
};

#ifdef __WXGTK__
// wxGTK sends no wheel event for a slider with labels or a read-only combo
// box: GTK changes their value itself, so these are caught in GTK.
gboolean onScroll(GtkWidget *field, GdkEvent *event, gpointer)
{
  for (GtkWidget *w = gtk_widget_get_parent(field); w; w = gtk_widget_get_parent(w)) {
    if (!GTK_IS_SCROLLED_WINDOW(w)) continue;
    GtkAdjustment *a = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(w));
    if (gtk_adjustment_get_upper(a) - gtk_adjustment_get_lower(a) <=
        gtk_adjustment_get_page_size(a)) continue;
    gboolean done = FALSE;
    g_signal_emit_by_name(w, "scroll-event", event, &done);
    return TRUE;
  }
  return GTK_IS_COMBO_BOX(field);
}

gboolean onMap(GSignalInvocationHint *, guint, const GValue *values, gpointer)
{
  GObject *w = G_OBJECT(g_value_get_object(values));
  if ((GTK_IS_SCALE(w) || GTK_IS_COMBO_BOX(w)) &&
      !g_object_get_data(w, "ecce-wheel")) {
    g_object_set_data(w, "ecce-wheel", w);
    g_signal_connect(w, "scroll-event", G_CALLBACK(onScroll), NULL);
  }
  return TRUE;                       // stay installed
}
#endif

}

void wheelScrollsPanels()
{
  static bool installed = false;
  if (installed) return;
  installed = true;
  wxEvtHandler::AddFilter(new WheelFilter);
#ifdef __WXGTK__
  g_type_class_ref(GTK_TYPE_WIDGET);
  g_signal_add_emission_hook(g_signal_lookup("map", GTK_TYPE_WIDGET), 0, onMap, NULL, NULL);
#endif
}

void wheelTurnsField(wxWindow *field)
{
  g_dials.insert(field);
  field->Bind(wxEVT_DESTROY, [field](wxWindowDestroyEvent& ev) {
    if (ev.GetEventObject() == field) g_dials.erase(field);
    ev.Skip();
  });
}
