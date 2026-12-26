// The wheel over a number field, a choice or a slider in a scrolling panel
// scrolls the panel and leaves the value; outside one a list and a number
// field keep their values too, but for a field marked as a dial.  The events go through GTK, as the
// ones of a mouse do: a wx event would miss the values GTK changes itself.
#include <cstdio>
#include <vector>
#include "wx/wx.h"
#include "wx/scrolwin.h"
#include "wx/spinctrl.h"
#include <gtk/gtk.h>
#include "wxgui/WheelScrolls.H"

static int failures = 0;

static void collect(GtkWidget *w, gpointer all)
{
  static_cast<std::vector<GtkWidget*>*>(all)->push_back(w);
  if (GTK_IS_CONTAINER(w)) gtk_container_forall(GTK_CONTAINER(w), collect, all);
}

// One notch down over the innermost widget that takes the wheel.
static void wheel(wxWindow *field)
{
  GtkWidget *to = (GtkWidget*)field->GetHandle();
  std::vector<GtkWidget*> all;
  collect(to, &all);
  for (GtkWidget *w : all)
    if (GTK_IS_SCALE(w) || GTK_IS_TOGGLE_BUTTON(w) || GTK_IS_SPIN_BUTTON(w)) to = w;
  GdkWindow *win = GTK_IS_BUTTON(to) ? gtk_button_get_event_window(GTK_BUTTON(to))
                                     : gtk_widget_get_window(to);
  gpointer owner = NULL;
  gdk_window_get_user_data(win, &owner);
  gdk_window_set_user_data(win, to);
  GdkEvent *e = gdk_event_new(GDK_SCROLL);
  e->scroll.window = GDK_WINDOW(g_object_ref(win));
  e->scroll.direction = GDK_SCROLL_DOWN;
  e->scroll.x = e->scroll.y = 5;
  gdk_event_set_device(e, gdk_seat_get_pointer(
      gdk_display_get_default_seat(gdk_display_get_default())));
  gtk_main_do_event(e);
  gdk_event_free(e);
  gdk_window_set_user_data(win, owner);
}

class TestApp : public wxApp
{
  wxTimer p_timer;

public:
  bool OnInit() override
  {
    wheelScrollsPanels();
    wxFrame *frame = new wxFrame(NULL, wxID_ANY, "wheel", wxDefaultPosition, wxSize(300, 200));
    wxScrolledWindow *panel = new wxScrolledWindow(frame);
    wxArrayString items;
    for (int i = 0; i < 9; i++) items.Add(wxString::Format("item %d", i));
    wxSpinCtrl *spin = new wxSpinCtrl(panel, wxID_ANY, "5");
    wxSpinCtrlDouble *real = new wxSpinCtrlDouble(panel, wxID_ANY, "5");
    wxChoice *choice = new wxChoice(panel, wxID_ANY, wxDefaultPosition, wxDefaultSize, items);
    choice->SetSelection(4);
    wxComboBox *combo = new wxComboBox(panel, wxID_ANY, "item 4", wxDefaultPosition,
                                       wxDefaultSize, items, wxCB_READONLY);
    wxSlider *slider = new wxSlider(panel, wxID_ANY, 50, 0, 100);
    wxSlider *labels = new wxSlider(panel, wxID_ANY, 50, 0, 100, wxDefaultPosition,
                                    wxDefaultSize, wxSL_LABELS);
    const std::vector<std::pair<const char*, wxWindow*>> fields = {
        {"spin", spin}, {"spin double", real}, {"choice", choice},
        {"read-only combo", combo}, {"slider", slider}, {"slider with labels", labels}};
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    for (const auto& f : fields) sizer->Add(f.second);
    sizer->AddSpacer(900);
    panel->SetSizer(sizer);
    panel->SetScrollRate(5, 5);
    wxPanel *plain = new wxPanel(frame);
    wxChoice *theory = new wxChoice(plain, wxID_ANY, wxDefaultPosition, wxDefaultSize, items);
    theory->SetSelection(4);
    wxComboBox *basis = new wxComboBox(plain, wxID_ANY, "item 4", wxDefaultPosition,
                                       wxDefaultSize, items, wxCB_READONLY);
    wxComboBox *charge = new wxComboBox(plain, wxID_ANY, "item 4", wxDefaultPosition,
                                        wxDefaultSize, items);
    wxSpinCtrl *mult = new wxSpinCtrl(plain, wxID_ANY, "5");
    wxSpinCtrl *dial = new wxSpinCtrl(plain, wxID_ANY, "5");
    wheelTurnsField(dial);
    wxBoxSizer *row = new wxBoxSizer(wxVERTICAL);
    for (wxWindow *w : {(wxWindow*)theory, (wxWindow*)basis, (wxWindow*)charge,
                        (wxWindow*)mult, (wxWindow*)dial}) row->Add(w);
    plain->SetSizer(row);
    wxBoxSizer *both = new wxBoxSizer(wxHORIZONTAL);
    both->Add(panel, 1, wxEXPAND);
    both->Add(plain, 1, wxEXPAND);
    frame->SetSizer(both);
    frame->SetSize(500, 300);
    frame->Show();
    p_timer.SetOwner(this);
    Bind(wxEVT_TIMER, [=](wxTimerEvent&) {
      for (const auto& f : fields) {
        const int before = panel->GetViewStart().y;
        wheel(f.second);
        const bool kept = spin->GetValue() == 5 && real->GetValue() == 5 &&
            choice->GetSelection() == 4 && combo->GetSelection() == 4 &&
            slider->GetValue() == 50 && labels->GetValue() == 50;
        const bool ok = kept && panel->GetViewStart().y > before;
        printf("%s %s: value %s, panel at %d (was %d)\n", ok ? "PASS" : "FAIL",
               f.first, kept ? "kept" : "changed", panel->GetViewStart().y, before);
        if (!ok) failures++;
      }
      for (wxWindow *w : {(wxWindow*)theory, (wxWindow*)basis, (wxWindow*)charge,
                          (wxWindow*)mult}) wheel(w);
      const bool kept = theory->GetSelection() == 4 && basis->GetSelection() == 4 &&
          charge->GetValue() == "item 4" && mult->GetValue() == 5;
      wheel(dial);
      const bool turned = dial->GetValue() != 5;
      printf("%s outside a panel: values %s\n", kept ? "PASS" : "FAIL", kept ? "kept" : "changed");
      printf("%s dial: %s\n", turned ? "PASS" : "FAIL", turned ? "turned" : "kept");
      if (!kept) failures++;
      if (!turned) failures++;
      frame->Destroy();
    });
    p_timer.StartOnce(1500);
    return true;
  }
  int OnRun() override { wxApp::OnRun(); return failures ? 1 : 0; }
};

wxIMPLEMENT_APP(TestApp);
