/**
 * @file
 *
 *
 */
#include <iostream>

#include "wxgui/WxJMSSubscriber.H"
#include "wx/wxprec.h"


#ifndef WX_PRECOMP
#include "wx/wx.h"
#ifdef __WXMSW__
#include "wx/iconbndl.h"
#endif
#endif

#include "wx/confbase.h"

#if defined(__WXGTK__)
extern "C" {
  #include <gtk/gtk.h>
  #include <gdk/gdk.h>
  #ifdef GDK_WINDOWING_X11
    #include <gdk/gdkx.h>
  #endif
}
#endif
#include <cstdlib>
#include <cstdio>

#include "wxgui/ewxBitmap.H"
#include "util/UnitDisplay.H"
#include "util/Preferences.H"
#include "util/PreferenceLabels.H"
#include "util/UnitFactory.H"
#include "util/UnitConverter.H"

#include "dsm/ResourceDescriptor.H"
#include "dsm/ResourceTool.H"

#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ToolTabs.H"
#include "wxgui/ewxScrolledWindow.H"
#include "wx/display.h"
#include "wx/statline.h"
#include "wx/glcanvas.h"
#include "wx/aui/framemanager.h"
#include <set>
#include <vector>
#include <map>
#include <algorithm>
#if defined(__WXGTK__) && defined(__GLIBC__)
#include <execinfo.h>
#endif
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxUnitHelper.H"
#include "wxgui/ewxNumericValidator.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxConfig.H"
#include "wxgui/NumericValidatorBase.H"
#include "wxgui/WxFeedback.H"
#include "wx/toolbar.h"


wxRect ewxToolRect(wxToolBar *bar, int toolId)
{
  if (!bar) return wxRect();
  const int pos = bar->GetToolPos(toolId);
  if (pos == wxNOT_FOUND) return wxRect();
#if defined(__WXGTK__)
  GtkToolbar *tb = bar->GTKGetToolbar();
  GtkToolItem *item = tb ? gtk_toolbar_get_nth_item(tb, pos) : NULL;
  GtkWidget *base = (GtkWidget*)bar->GetHandle();
  int x = 0, y = 0;
  if (item && base && gtk_widget_get_realized(GTK_WIDGET(item)) &&
      gtk_widget_translate_coordinates(GTK_WIDGET(item), base, 0, 0, &x, &y)) {
    GtkAllocation a;
    gtk_widget_get_allocation(GTK_WIDGET(item), &a);
    if (a.width > 1 && a.height > 1) return wxRect(x, y, a.width, a.height);
  }
  return wxRect();
#else
  // Probe the bar along its middle for the tool's extent.
  const bool vertical = bar->IsVertical();
  const int length = vertical ? bar->GetSize().y : bar->GetSize().x;
  const int mid = (vertical ? bar->GetSize().x : bar->GetSize().y) / 2;
  int first = -1, last = -1;
  for (int i = 0; i < length; i++) {
    wxToolBarToolBase *at = vertical ? bar->FindToolForPosition(mid, i)
                                     : bar->FindToolForPosition(i, mid);
    if (at && at->GetId() == toolId) {
      if (first < 0) first = i;
      last = i;
    }
  }
  if (first < 0) return wxRect();
  return vertical ? wxRect(0, first, bar->GetSize().x, last - first + 1)
                  : wxRect(first, 0, last - first + 1, bar->GetSize().y);
#endif
}


namespace {
int s_popupsOpen = 0;

//  An open menu runs events: a message (a job's state, a folder removed in
//  another window) would replace the panel or refill the table whose event
//  handler opened the menu.  Messages wait until that handler has returned.
struct PopupHold {
  PopupHold() { s_popupsOpen++; WxJMSSubscriber::deferAll(true); }
  ~PopupHold() { s_popupsOpen--; WxJMSSubscriber::deferAll(false); }
};
}

namespace {
void shownWx(wxWindow *win, std::vector<std::string>& out)
{
  for (wxWindow *c : win->GetChildren()) {
    if (c->IsTopLevel() || !c->IsShownOnScreen()) continue;
    const wxRect r = c->GetScreenRect();
    char buf[200];
    snprintf(buf, sizeof buf, "wx %s %d,%d %dx%d",
             (const char*)wxString(c->GetClassInfo()->GetClassName()).utf8_str(),
             r.x, r.y, r.width, r.height);
    out.push_back(buf);
    shownWx(c, out);
  }
}

#if defined(__WXGTK__)
void nativeChildren(GdkWindow *win, std::vector<std::string>& out)
{
  GList *kids = gdk_window_get_children(win);
  for (GList *l = kids; l; l = l->next) {
    GdkWindow *c = GDK_WINDOW(l->data);
    if (!gdk_window_is_viewable(c)) continue;
    if (gdk_window_has_native(c)) {
      int x = 0, y = 0;
      gdk_window_get_origin(c, &x, &y);
      char buf[160];
      snprintf(buf, sizeof buf, "native %d,%d %dx%d", x, y,
               gdk_window_get_width(c), gdk_window_get_height(c));
      out.push_back(buf);
    }
    nativeChildren(c, out);
  }
  g_list_free(kids);
}
#endif
}


std::vector<std::string> ewxShownWindows(wxWindow *top)
{
  std::vector<std::string> out;
#if defined(__WXGTK__)
  GList *tops = gtk_window_list_toplevels();
  for (GList *l = tops; l; l = l->next) {
    GtkWidget *w = GTK_WIDGET(l->data);
    GdkWindow *g = gtk_widget_get_mapped(w) ? gtk_widget_get_window(w) : NULL;
    if (!g) continue;
    int x = 0, y = 0;
    gdk_window_get_origin(g, &x, &y);
    const char *title = gtk_window_get_title(GTK_WINDOW(w));
    char buf[300];
    snprintf(buf, sizeof buf, "toplevel %s \"%s\" %d,%d %dx%d",
             G_OBJECT_TYPE_NAME(w), title ? title : "", x, y,
             gdk_window_get_width(g), gdk_window_get_height(g));
    out.push_back(buf);
  }
  g_list_free(tops);
  GtkWidget *tw = top ? (GtkWidget*)top->GetHandle() : NULL;
  if (GdkWindow *g = tw ? gtk_widget_get_window(tw) : NULL) nativeChildren(g, out);
#endif
  if (top) shownWx(top, out);
  return out;
}


#if defined(__WXGTK__)
namespace {
struct PaintWatch {
  wxWindow *top;
  FILE *file;
  std::set<std::string> seen;
};

//  wx keeps a child's place in parent client coordinates; GTK allocates it
//  in the parent's own window, which on a frame includes the tool bar.
void misplacedPaints(wxWindow *win, GtkWidget *topw, std::vector<std::string>& out)
{
  for (wxWindow *c : win->GetChildren()) {
    if (c->IsTopLevel()) continue;
    GtkWidget *cw = (GtkWidget*)c->GetHandle();
    if (!cw || !gtk_widget_is_drawable(cw)) continue;
    GtkAllocation a;
    gtk_widget_get_allocation(cw, &a);
    const wxPoint p = c->GetPosition() + win->GetClientAreaOrigin();
    const wxSize s = c->GetSize();
    const bool hidden = !c->IsShown();
    const bool moved = std::abs(a.x - p.x) > 1 || std::abs(a.y - p.y) > 1 ||
                       std::abs(a.width - s.x) > 1 || std::abs(a.height - s.y) > 1;
    if (hidden || moved) {
      int tx = 0, ty = 0;
      gtk_widget_translate_coordinates(cw, topw, 0, 0, &tx, &ty);
      char buf[400];
      snprintf(buf, sizeof buf, "%s %s \"%s\" in %s gtk %d,%d %dx%d top %d,%d wx %d,%d %dx%d",
               hidden ? "hidden" : "moved",
               (const char*)wxString(c->GetClassInfo()->GetClassName()).utf8_str(),
               (const char*)c->GetName().utf8_str(),
               (const char*)wxString(win->GetClassInfo()->GetClassName()).utf8_str(),
               a.x, a.y, a.width, a.height, tx, ty, p.x, p.y, s.x, s.y);
      out.push_back(buf);
    }
    misplacedPaints(c, topw, out);
  }
}

gboolean onWatchedDraw(GtkWidget *topw, cairo_t *, gpointer data)
{
  PaintWatch *pw = static_cast<PaintWatch*>(data);
  if (pw->top->IsBeingDeleted()) return FALSE;
  std::vector<std::string> found;
  misplacedPaints(pw->top, topw, found);
  for (const std::string& line : found) {
    if (pw->seen.insert(line).second) {
      fprintf(pw->file, "%lld %s\n", (long long)wxGetLocalTimeMillis().GetValue(),
              line.c_str());
    }
  }
  fflush(pw->file);
  return FALSE;
}
}
#endif


#if defined(__WXGTK__)
namespace {
struct GtkTrace {
  FILE *file = 0;
  //  Labels, not wxWindow pointers: the trace outlives the save, and a
  //  window destroyed since (property panels are rebuilt after a save)
  //  left a dangling pointer that a new widget at the same address found.
  std::map<GtkWidget*, std::string> wx;
  std::vector<std::pair<guint, gulong>> hooks;
  std::set<std::string> stacks;
};
GtkTrace *s_trace = 0;

void onTracedDestroy(GtkWidget *w, gpointer)
{
  if (s_trace) s_trace->wx.erase(w);
}

void mapWx(wxWindow *w, std::map<GtkWidget*, std::string>& m)
{
  if (GtkWidget *h = (GtkWidget*)w->GetHandle()) {
    m[h] = std::string(wxString(w->GetClassInfo()->GetClassName()).utf8_str()) +
           " \"" + std::string(w->GetName().utf8_str()) + "\"";
    g_signal_connect(h, "destroy", G_CALLBACK(onTracedDestroy), 0);
  }
  for (wxWindow *c : w->GetChildren()) mapWx(c, m);
}

gboolean onTraced(GSignalInvocationHint *hint, guint n, const GValue *params, gpointer)
{
  if (!s_trace || n < 1) return TRUE;
  GObject *obj = (GObject*)g_value_get_object(&params[0]);
  if (!obj || !GTK_IS_WIDGET(obj)) return TRUE;
  GtkWidget *w = GTK_WIDGET(obj);
  GtkAllocation a;
  gtk_widget_get_allocation(w, &a);
  const std::string *owner = 0;
  for (GtkWidget *p = w; p && !owner; p = gtk_widget_get_parent(p)) {
    auto it = s_trace->wx.find(p);
    if (it != s_trace->wx.end()) owner = &it->second;
  }
  int tx = 0, ty = 0;
  if (GtkWidget *top = gtk_widget_get_toplevel(w))
    gtk_widget_translate_coordinates(w, top, 0, 0, &tx, &ty);
  fprintf(s_trace->file, "%lld %s %s wx=%s alloc %d,%d %dx%d top %d,%d\n",
          (long long)wxGetLocalTimeMillis().GetValue(),
          g_signal_name(hint->signal_id), G_OBJECT_TYPE_NAME(w),
          owner ? owner->c_str() : "- \"\"",
          a.x, a.y, a.width, a.height, tx, ty);
#ifdef __GLIBC__
  //  Who asked for it: once per signal and widget type.
  std::string key = std::string(g_signal_name(hint->signal_id)) + G_OBJECT_TYPE_NAME(w);
  if (s_trace->stacks.insert(key).second) {
    void *frames[40];
    const int k = backtrace(frames, 40);
    char **names = backtrace_symbols(frames, k);
    for (int i = 1; names && i < k; i++)
      fprintf(s_trace->file, "    %s\n", names[i]);
    free(names);
  }
#endif
  fflush(s_trace->file);
  return TRUE;
}
}
#endif


void ewxTraceGtk(wxWindow *top, const std::string& path)
{
#if defined(__WXGTK__)
  if (s_trace) {
    for (auto& h : s_trace->hooks) g_signal_remove_emission_hook(h.first, h.second);
    fclose(s_trace->file);
    delete s_trace;
    s_trace = 0;
  }
  if (path.empty() || !top) return;
  FILE *f = fopen(path.c_str(), "a");
  if (!f) return;
  s_trace = new GtkTrace;
  s_trace->file = f;
  mapWx(top, s_trace->wx);
  g_type_class_ref(GTK_TYPE_WIDGET);
  for (const char *sig : {"size-allocate", "map", "unmap", "draw", "show", "hide",
                          "realize"}) {
    const guint id = g_signal_lookup(sig, GTK_TYPE_WIDGET);
    if (id) s_trace->hooks.push_back({id, g_signal_add_emission_hook(id, 0, onTraced, 0, 0)});
  }
#endif
}


ewxDrawHold::ewxDrawHold(wxWindow *top) : p_win(top), p_gdk(0)
{
#if defined(__WXGTK__)
  //  Freezing any GdkWindow holds updates of its whole native window, so
  //  the non-native children are held too.
  GtkWidget *w = top ? (GtkWidget*)top->GetHandle() : 0;
  GdkWindow *g = w ? gtk_widget_get_window(w) : 0;
  if (g) {
    g_object_ref(g);
    gdk_window_freeze_updates(g);
    p_gdk = g;
  }
#else
  if (p_win) p_win->Freeze();
#endif
}


ewxDrawHold::~ewxDrawHold()
{
#if defined(__WXGTK__)
  if (p_gdk) {
    GdkWindow *g = (GdkWindow*)p_gdk;
    gdk_window_thaw_updates(g);
    g_object_unref(g);
  }
#else
  if (p_win) p_win->Thaw();
#endif
}


void ewxTraceGtkMark(const std::string& text)
{
#if defined(__WXGTK__)
  if (s_trace) {
    fprintf(s_trace->file, "%lld == %s\n",
            (long long)wxGetLocalTimeMillis().GetValue(), text.c_str());
    fflush(s_trace->file);
  }
#endif
}


void ewxWatchPaints(wxWindow *top, const std::string& path)
{
#if defined(__WXGTK__)
  GtkWidget *tw = top ? (GtkWidget*)top->GetHandle() : NULL;
  FILE *f = tw ? fopen(path.c_str(), "a") : NULL;
  if (!f) return;
  //  Lives as long as the process: the hook is for one test run.
  PaintWatch *pw = new PaintWatch{top, f, {}};
  g_signal_connect_after(tw, "draw", G_CALLBACK(onWatchedDraw), pw);
#endif
}


bool ewxPopupMenuOpen() { return s_popupsOpen > 0; }


bool ewxMenuBarOpen(wxMenuBar *bar)
{
#ifdef __WXGTK__
  for (size_t i = 0; bar && i < bar->GetMenuCount(); i++) {
    GtkWidget *menu = bar->GetMenu(i)->m_menu;
    if (menu && gtk_widget_get_mapped(menu)) return true;
  }
#endif
  return false;
}


int ewxPopupMenuChoice(wxWindow *win, wxMenu &menu, const wxPoint &at)
{
  // A test reads what a real right-click offered (#1221).
  if (const char *log = getenv("ECCE_TEST_POPUP_LOG")) {
    if (FILE *f = fopen(log, "a")) {
      wxString labels;
      for (size_t i = 0; i < menu.GetMenuItemCount(); i++) {
        wxMenuItem *it = menu.FindItemByPosition(i);
        if (i) labels += ";";
        labels += it->IsSeparator() ? wxString("-") : it->GetItemLabelText();
      }
      fprintf(f, "%s\n", (const char*)labels.utf8_str());
      fclose(f);
    }
  }
  PopupHold hold;
  return win->GetPopupMenuSelectionFromUser(menu, at);
}


void ewxPopupMenu(wxWindow *win, wxMenu &menu, const wxPoint &at)
{
  const int id = ewxPopupMenuChoice(win, menu, at);
  if (id == wxID_NONE) return;
  wxCommandEvent ev(wxEVT_MENU, id);
  ev.SetEventObject(&menu);
  wxMenu *owner = 0;
  wxMenuItem *item = menu.FindItem(id, &owner);
  if (item && item->IsCheckable()) ev.SetInt(item->IsChecked() ? 1 : 0);
  // Items Bind()-ed on the menu (the server root's Connect/Disconnect) are
  // not in the window's tables; GetPopupMenuSelectionFromUser runs neither.
  for (wxMenu *m = owner ? owner : &menu; m; m = m->GetParent())
    if (m->ProcessEventLocally(ev)) return;
  win->GetEventHandler()->ProcessEvent(ev);
}


void ewxRaiseWindow(wxWindow *win)
{
  if (win == NULL) return;
  //  A hidden window has nothing to raise, and gtk_window_present (also
  //  wxGTK's Raise) would map it: a tool frame kept hidden while its windows
  //  are in a tab (#983) covered the main window as an empty frame.
  wxTopLevelWindow *tlw = wxDynamicCast(win, wxTopLevelWindow);
  if (ToolTabs::enabled() && tlw && !tlw->IsShown()) return;
  const char *how = "wxWindow::Raise";
#if defined(__WXGTK__)
  GtkWidget *gw = (GtkWidget*)win->GetHandle();
  GdkWindow *gdkw = gw ? gtk_widget_get_window(gw) : NULL;
  if (gdkw != NULL && GTK_IS_WINDOW(gw)) {
#ifdef GDK_WINDOWING_X11
    if (GDK_IS_X11_DISPLAY(gdk_window_get_display(gdkw))) {
      gtk_window_present_with_time(GTK_WINDOW(gw),
                                   gdk_x11_get_server_time(gdkw));
      how = "gtk_window_present_with_time";
    } else
#endif
    {
      gtk_window_present(GTK_WINDOW(gw));
      how = "gtk_window_present";
    }
  } else {
    win->Raise();
  }
#elif defined(__WXMSW__)
  // wxMSW's Raise() is BringWindowToTop(): the window comes up but is not
  // activated, so a tool the user just asked for stayed behind its caller.
  // The caller grants the right with AllowSetForegroundWindow (see
  // JMSPublisher::publish); without it Windows only flashes the taskbar.
  wxTopLevelWindow *top = wxDynamicCast(win, wxTopLevelWindow);
  if (top) top->Iconize(false);
  win->Raise();
  how = "SetForegroundWindow";
  if (!::SetForegroundWindow((HWND)win->GetHWND())) {
    how = "SetForegroundWindow denied";
    if (top) top->RequestUserAttention();
  }
#else
  win->Raise();
#endif
  if (getenv("ECCE_DEBUG_RAISE"))
    fprintf(stderr, "ewxRaiseWindow: %s\n", how);
}


/**
 * For window win, save the position and optionally the size of the
 * window in the config file.
 * No checking is done to ensure that the window is a shell.
 */
bool ewxWindowUtils::setToolIcon(wxTopLevelWindow *win,
                                 const std::string& toolName)
{
  if (win == (wxTopLevelWindow*)0) return false;

  ResourceDescriptor& descriptor =
      ResourceDescriptor::getResourceDescriptor();
  ResourceTool *tool = descriptor.getTool(toolName);
  if (tool == (ResourceTool*)0) return false;

  std::string icon = tool->getIcon();
  if (icon.empty()) return false;

#ifdef __WXMSW__
  // The taskbar and Alt-Tab show this icon; the tool's pixmap is a small
  // legacy picture, the executable's own resource carries every size.
  //  Loaded size by size from the resource: wx/msw/private.h, needed for
  //  wxGetInstance(), breaks the ANSI/Unicode API selection in this file.
  wxIconBundle bundle;
  static const int sizes[] = { 16, 24, 32, 48, 64, 256 };
  for (int s : sizes) {
    wxIcon ico(wxT("aaaa"), wxBITMAP_TYPE_ICO_RESOURCE, s, s);
    if (ico.IsOk()) bundle.AddIcon(ico);
  }
  if (!bundle.IsEmpty())
    win->SetIcons(bundle);
  else
    win->SetIcon(ewxBitmap::icon(icon));
#else
  win->SetIcon(ewxBitmap::icon(icon));
#endif
  return true;
}


void ewxWindowUtils::saveWindowSettings(wxWindow *win,
                                        ewxConfig * config,
                                        bool saveSize)
{
  int x=0, y=0;
  win->GetPosition(&x, &y);

  config->Write("/Window/X", x);
  config->Write("/Window/Y", y);

  if (saveSize) {
    int width=0, height=0;
    win->GetSize(&width, &height);
    //  Stored at 96 dpi so a size saved at one scale restores at another.
    config->Write("/Window/Height", (int)(height / ewxBitmap::dpiScale() + 0.5));
    config->Write("/Window/Width", (int)(width / ewxBitmap::dpiScale() + 0.5));
  }
  config->Flush();
}


/**
 * For window win, restore the position and optionally the size of the
 * window in the config file.
 * No checking is done to ensure that the window is a shell.
 */
void ewxWindowUtils::restoreWindowSettings(wxWindow *win,
                                           ewxConfig *config,
                                           bool restoreSize)
{
  int x, y;

  config->Read("/Window/X", &x, wxDefaultCoord);
  config->Read("/Window/Y", &y, wxDefaultCoord);

  if (restoreSize) {
    int width=wxDefaultCoord;
    int height=wxDefaultCoord;
    config->Read("/Window/Height", &height, wxDefaultCoord);
    config->Read("/Window/Width", &width, wxDefaultCoord);
    if (height > 0) height = ewxBitmap::scaled(height);
    if (width > 0) width = ewxBitmap::scaled(width);
    win->SetSize(x, y, width, height, wxSIZE_AUTO);
  } else {
    // GitHub #67: passing -1/wxDefaultCoord for width/height here does
    // NOT mean "leave the size alone" under the default wxSIZE_AUTO
    // flag -- it means "recompute via best-size", which re-triggers
    // Layout() on whatever sizer the caller just built in its own
    // constructor (e.g. Gateway::CreateControls()'s toolbar sizer).
    // On at least one real dual-monitor GTK3 setup that reentrant
    // Layout()/DoSetSize pass computes an invalid (<=0) height and GTK
    // asserts ("gtk_window_resize: assertion 'height > 0' failed"),
    // leaving the window's real height clobbered even though the
    // caller had already set a correct one. When we're not restoring
    // size, don't touch it at all -- just reposition.
    win->Move(x, y);
  }
}


/**
 * @deprecated Should use the ewxConfig version from now on
 * For window win, save the position and optionally the size of the
 * window in the preference file.
 * No checking is done to ensure that the window is a shell.
 */
void ewxWindowUtils::saveWindowSettings(wxWindow *win, 
                                         const string& prefix, 
                                         Preferences & prefs, 
                                         bool saveSize)
{
  int x=0, y=0;
  win->GetPosition(& x, & y);

  prefs.setInt(prefix+".X", x);
  prefs.setInt(prefix+".Y", y);

  if (saveSize) {
    int width=0, height=0;
    win->GetSize(& width, & height);
    //  Stored at 96 dpi so a size saved at one scale restores at another.
    prefs.setInt(prefix+".Height",(int)(height / ewxBitmap::dpiScale() + 0.5));
    prefs.setInt(prefix+".Width",(int)(width / ewxBitmap::dpiScale() + 0.5));
  }
  prefs.saveFile();
}


/**
 * @deprecated Should use the ewxConfig version from now on
 * For window win, restore the position and optionally the size of the
 * window in the preference file.
 * No checking is done to ensure that the window is a shell.
 */
bool ewxWindowUtils::restoreWindowSettings(wxWindow *win,
                                      const string& prefix, 
                                      Preferences & prefs, 
                                      bool restoreSize)
{
   bool ret = true;

   int x=-1 ,y=-1;

   prefs.getInt(prefix+".X",x);
   prefs.getInt(prefix+".Y",y);
   if (x < 0)
      x = -1;
   if (y < 0)
      y = -1;

   if (restoreSize) {
      int width=-1 ,height=-1;
      prefs.getInt(prefix+".Height",height);
      prefs.getInt(prefix+".Width",width);
      if (height < 0)
         height = -1;
      if (width < 0)
         width = -1;
      if (height > 0) height = ewxBitmap::scaled(height);
      if (width > 0) width = ewxBitmap::scaled(width);
      win->SetSize(x, y, width, height);
   } else {
      // GitHub #67: see the ewxConfig overload above for the full
      // explanation -- SetSize(x, y, -1, -1) is not a no-op for size
      // under wx3.2/GTK3's default wxSIZE_AUTO, it recomputes and can
      // clobber the caller's already-correct size via a reentrant
      // Layout() pass. Reposition only.
      win->Move(x, y);
   }
   return ret;
}


/**
 * Finds the top window for 'win'
 */
wxWindow *ewxWindowUtils::getTopWindow(wxWindow *win)
{
   wxWindow *ret = 0;
   wxWindow *parent = win->GetParent();
   if (win->IsTopLevel() || parent == 0) {
     ret = win;
   } else {
     ret = ewxWindowUtils::getTopWindow(parent);
   }
   return ret;
}


/**
 * Recursively find all text controls that have ewxUnitHelper objects assigned
 * and change the unit family.
 */
void ewxWindowUtils::setUnitFamily(wxWindow *top, const string& family)
{
   wxWindowList children = top->GetChildren();
   wxWindowList::compatibility_iterator node = children.GetFirst();
   UnitFactory& uf = UnitFactory::getInstance();

   while (node) {
      wxWindow *child = (wxWindow*)node->GetData();
      ewxTextCtrl *text = dynamic_cast<ewxTextCtrl*>(child);
      if (text) {
         ewxUnitHelper *helper = text->getUnitHelper();
         NumericValidatorBase *validator =
                dynamic_cast<NumericValidatorBase*>(text->GetValidator());
         if (helper) {
            // Get UnitFamily for our new family
            if (family != helper->getFamily()) {
               UnitFamily& newFamily = uf.getUnitFamily(family);
               UnitFamily& curFamily = uf.getUnitFamily(helper->getFamily());
               string to = newFamily.get(helper->getUnitClass());
               string from = curFamily.get(helper->getUnitClass());

               // Get converter & convert
               UnitConverter& uconv = uf.getUnitConverter(helper->getUnitClass());
               uconv.setBaseUnits(from);
               string value = uconv.convertTo(text->GetValue().ToStdString(), to);
               text->SetValue(value.c_str());

               // Now do range limits
               wxValidator *v = text->GetValidator();
               if (v) {
                  ewxNumericValidator *nv = 
                       dynamic_cast<ewxNumericValidator*>(v);
                  if (nv) {
                     double min, max;
                     if (nv->isUsingHardRange()) {
                        nv->getHardRange(min,max);
                        min = uconv.convertTo(min, to);
                        max = uconv.convertTo(max, to);
                        if (nv->isIntRange()) {
                           nv->setHardRange(static_cast<int>(min),
                                            static_cast<int>(max));
                        } else {
                           nv->setHardRange(min, max);
                        }
                     }
                     if (nv->isUsingSoftRange()) {
                        nv->getSoftRange(min,max);
                        min = uconv.convertTo(min, to);
                        max = uconv.convertTo(max, to);
                        if (nv->isIntRange()) {
                           nv->setSoftRange(static_cast<int>(min),
                                            static_cast<int>(max));
                        } else {
                           nv->setSoftRange(min, max);
                        }
                     }
                  }
               }
               // set labe if any
               ewxStaticText *label = helper->getLabel();
               if (label) {
                  label->SetLabel(wxString::FromUTF8(unitLabel(to)));
               }

               // Finally update to the new family
               helper->setFamily(family);
            }
         } else if (validator) {
           validator->SetFamily(family);
         }
      } else {
         // Recursive call to handle children
         // TODO only for selective widgets
         setUnitFamily(child, family);
      }
      // Calling layout on EVERY child is the only way I could get the
      // sizing to work right.  I tried to call it just on the unit label and
      // the text field.
      child->Layout();

      node = node->GetNext();
   }


}



/**
 * Load global preferences and update accordingly.
 * This method will
 *   <li>find ID_FEEDBACK  and set beep preferences</li>
 *   <li>call setUnitFamily for TaskApp implementations.  This works only
 *   if the top frame can be cast to a TaskApp</li>
 */
void ewxWindowUtils::processGlobalPreferenceChange(wxWindow *top)
{
   string unitFamily = DEFAULT_UNIT_FAMILY;

   Preferences * eccePref = Preferences::getGlobalPref(true);
   eccePref->getString(PrefLabels::UNITFAMILY, unitFamily);
   ewxWindowUtils::setUnitFamily(top, unitFamily);
}


/**
 *  Displays a wxMessageDialog to confirm that the user would like to exit
 *  an application or tool.  Returns true if confirmed; false otherwise.
 *
 *  K.Swanson  2005 October 11
 */
bool ewxWindowUtils::confirmExit(wxWindow *owner)
{
    ewxMessageDialog *dlg;
    string prompt, title;
    long style;
    int result;

    prompt = "Do you really want to exit?";
    title = "Confirm Exit";
    style = wxYES_NO | wxICON_QUESTION | wxYES_DEFAULT;

    dlg = new ewxMessageDialog(owner, prompt, title, style);
    result = dlg->ShowModal();

    delete dlg;

    return (result == wxID_YES);
}


void ewxWindowUtils::setCustomDisabledStyle(wxWindow *win, bool enabled)
{
   // Don't process feedback windows - never disable
   // This may be a bad way to do this since a simple ewx class
   // has to know about WxFeedback
   WxFeedback *feedback = dynamic_cast<WxFeedback*>(win);
   if (feedback) {
      return;
   }

   ewxStyledWindow *swin = dynamic_cast<ewxStyledWindow*>(win);
   if (swin) {
      swin->setCustomDisabledStyle(enabled);
   } 

   wxWindowList children = win->GetChildren();
   wxWindowList::compatibility_iterator node = children.GetFirst();

   while (node) {
      wxWindow *child = (wxWindow*)node->GetData();

      // Recursive call to handle children
      ewxWindowUtils::setCustomDisabledStyle(child, enabled);

      node = node->GetNext();
   }


}




//  ---- small screens (#189) ------------------------------------------------

namespace {

//  What a window manager adds above the client area and a panel may take
//  below it.  The decoration cannot be told from the menu bar in
//  GetSize() - GetClientSize(), nor measured before the window is mapped, so
//  this is always reserved on top of what is measured.
#define TITLE_RESERVE (ewxBitmap::scaled(36))

wxRect displayArea(wxWindow *win)
{
  int idx = wxDisplay::GetFromWindow(win);
  return wxDisplay((unsigned)(idx == wxNOT_FOUND ? 0 : idx)).GetClientArea();
}


void collectWindows(wxSizer *sizer, std::vector<wxWindow*>& out)
{
  for (wxSizerItemList::compatibility_iterator n =
         sizer->GetChildren().GetFirst(); n; n = n->GetNext()) {
    wxSizerItem *item = n->GetData();
    if (item->IsWindow()) {
      out.push_back(item->GetWindow());
    } else if (item->IsSizer()) {
      wxSizer *child = item->GetSizer();
      wxStaticBoxSizer *box = dynamic_cast<wxStaticBoxSizer*>(child);
      if (box != NULL)
        out.push_back(box->GetStaticBox());
      collectWindows(child, out);
    }
  }
}


bool isButtonRow(wxSizerItem *item)
{
  std::vector<wxWindow*> windows;
  if (item->IsWindow())
    windows.push_back(item->GetWindow());
  else if (item->IsSizer())
    collectWindows(item->GetSizer(), windows);

  bool buttons = false;
  for (size_t i = 0; i < windows.size(); i++) {
    if (dynamic_cast<wxAnyButton*>(windows[i]) != NULL)
      buttons = true;
    else if (dynamic_cast<wxStaticLine*>(windows[i]) == NULL &&
             dynamic_cast<wxStaticText*>(windows[i]) == NULL)
      return false;
  }
  return buttons;
}


//  A vertical sizer's closing row of buttons, with the few things the app
//  puts under it (a rule, a status line), as a sizer of their own.  NULL
//  when there is no such row; the content is then scrolled whole.
wxSizer *detachButtonTail(wxSizer *sizer)
{
  wxBoxSizer *box = dynamic_cast<wxBoxSizer*>(sizer);
  if (box == NULL || box->GetOrientation() != wxVERTICAL)
    return NULL;

  std::vector<wxSizerItem*> items;
  for (wxSizerItemList::compatibility_iterator n =
         box->GetChildren().GetFirst(); n; n = n->GetNext())
    items.push_back(n->GetData());

  const size_t TAIL = 4;
  size_t first = items.size();
  for (size_t i = items.size(); i-- > 0 && items.size() - i <= TAIL; ) {
    if (isButtonRow(items[i])) {
      first = i;
      break;
    }
  }
  //  Never the whole content: something has to scroll.
  if (first >= items.size() || first == 0)
    return NULL;

  wxBoxSizer *tail = new wxBoxSizer(wxVERTICAL);
  for (size_t i = first; i < items.size(); i++) {
    wxSizerItem *it = items[i];
    if (it->IsWindow()) {
      wxWindow *w = it->GetWindow();
      int prop = it->GetProportion(), flag = it->GetFlag(), border = it->GetBorder();
      box->Detach(w);
      tail->Add(w, prop, flag, border);
    } else if (it->IsSizer()) {
      wxSizer *c = it->GetSizer();
      int prop = it->GetProportion(), flag = it->GetFlag(), border = it->GetBorder();
      box->Detach(c);
      tail->Add(c, prop, flag, border);
    } else {
      wxSize sz = it->GetSize();
      box->Detach((int)first);
      tail->Add(sz.x, sz.y);
    }
  }
  return tail;
}


//  Scrolls the window's content.  Its natural size is read from the content
//  sizer (a scrolled window's own best size is the size it was created
//  with) and clamped to what is left of the display above the fixed row.
class FitScroller : public ewxScrolledWindow
{
public:
  FitScroller(wxTopLevelWindow *top)
    : ewxScrolledWindow(top, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                        wxHSCROLL|wxVSCROLL|wxNO_BORDER|wxTAB_TRAVERSAL),
      p_top(top), p_row(NULL)
  {
    SetScrollRate(10, 10);
  }

  void setRow(wxSizer *row) { p_row = row; }

protected:
  virtual wxSize DoGetBestSize() const
  {
    wxSize want = GetSizer() ? GetSizer()->GetMinSize() : wxSize(0, 0);
    wxSize cap = ewxWindowUtils::clientCapForDisplay(p_top);
    cap.y -= p_row ? p_row->GetMinSize().y : 0;

    const int bar = wxSystemSettings::GetMetric(wxSYS_VSCROLL_X);
    wxSize best = want;
    if (want.y > cap.y) {
      best.y = cap.y;
      best.x += bar;
    }
    if (best.x > cap.x) {
      best.x = cap.x;
      if (want.y <= cap.y)
        best.y = wxMin(want.y + bar, cap.y);
    }
    return best;
  }

private:
  wxTopLevelWindow *p_top;
  wxSizer *p_row;
};


FitScroller *findScroller(wxWindow *win)
{
  wxWindowList& kids = win->GetChildren();
  for (wxWindowList::compatibility_iterator n = kids.GetFirst(); n;
       n = n->GetNext()) {
    FitScroller *s = dynamic_cast<FitScroller*>(n->GetData());
    if (s != NULL)
      return s;
  }
  return NULL;
}


bool holdsGLCanvas(wxWindow *win)
{
  if (dynamic_cast<wxGLCanvas*>(win) != NULL)
    return true;
  wxWindowList& kids = win->GetChildren();
  for (wxWindowList::compatibility_iterator n = kids.GetFirst(); n;
       n = n->GetNext()) {
    if (!n->GetData()->IsTopLevel() && holdsGLCanvas(n->GetData()))
      return true;
  }
  return false;
}


//  A GL canvas must not be scrolled: macOS aborts when a GL surface lies
//  outside what the window allows, and a scroller sizes its content to its
//  virtual size.  An AUI frame's sizer is AUI's own, rebuilt on every
//  Update(), and its minimum size is no natural size.  Such a window is
//  only capped, and its sizer shrinks the canvas.
bool mustNotScroll(wxTopLevelWindow *win)
{
  return wxAuiManager::GetManager(win) != NULL || holdsGLCanvas(win);
}


//  Move the window's content, and the windows its sizer manages, into a
//  scroller; the fixed row's windows stay in the window.
FitScroller *wrapContent(wxTopLevelWindow *win, wxSizer *content,
                         wxSizer *fixedRow)
{
  std::vector<wxWindow*> keep;
  if (fixedRow != NULL)
    collectWindows(fixedRow, keep);

  std::vector<wxWindow*> move;
  collectWindows(content, move);

  FitScroller *scroller = new FitScroller(win);
  scroller->setRow(fixedRow);
  win->SetSizer(NULL, false);

  for (size_t i = 0; i < move.size(); i++) {
    if (move[i]->GetParent() == win &&
        std::find(keep.begin(), keep.end(), move[i]) == keep.end())
      move[i]->Reparent(scroller);
  }
  scroller->SetSizer(content);

  wxBoxSizer *outer = new wxBoxSizer(wxVERTICAL);
  //  Proportion 1 for the part that may shrink: a proportion-0 item would
  //  keep its whole natural height whatever the window offers (#187).
  outer->Add(scroller, 1, wxEXPAND);
  if (fixedRow != NULL)
    outer->Add(fixedRow, 0, wxEXPAND);
  win->SetSizer(outer);
  return scroller;
}


//  A window can leave the display after it is shown: its content is loaded,
//  the toolkit places it, a preference restores a size.  Every size change
//  is checked, once the event is over, and put right.
struct Watch
{
  bool pending;
  int tries;
  wxSize refused;   // a size the window manager put back after a fit
  Watch() : pending(false), tries(0), refused(-1, -1) {}
};


//  A window the window manager has tiled (dragged to a screen edge) fills
//  the work area's height, which the title-bar reserve reads as too tall.
bool isTiled(wxTopLevelWindow *win)
{
#if defined(__WXGTK__)
  GtkWidget *w = (GtkWidget *) win->GetHandle();
  GdkWindow *gw = w ? gtk_widget_get_window(w) : NULL;
  if (gw && (gdk_window_get_state(gw) & GDK_WINDOW_STATE_TILED))
    return true;
#endif
  return false;
}

//  Its place is the window manager's, not ours.  A minimized window counts:
//  Windows reports it at -32000,-32000.
bool placedByDesktop(wxTopLevelWindow *win)
{
  return win->IsMaximized() || win->IsFullScreen() || win->IsIconized() ||
         isTiled(win);
}


std::map<wxTopLevelWindow*, Watch> g_watched;

bool outsideDisplay(wxTopLevelWindow *win)
{
  if (!win->IsShown() || placedByDesktop(win))
    return false;

  wxSize cap = ewxWindowUtils::clientCapForDisplay(win);
  wxSize client = win->GetClientSize();
  if (client.x > cap.x || client.y > cap.y)
    return true;

  wxRect area = displayArea(win);
  wxPoint pos = win->GetPosition();
  wxSize size = win->GetSize();
  return pos.x < area.x || pos.y < area.y ||
         pos.x + size.x > area.x + area.width ||
         pos.y + size.y + TITLE_RESERVE > area.y + area.height;
}


void watch(wxTopLevelWindow *win)
{
  if (g_watched.find(win) != g_watched.end())
    return;
  g_watched[win] = Watch();

  win->Bind(wxEVT_DESTROY, [win](wxWindowDestroyEvent& e) {
    if (e.GetEventObject() == win)
      g_watched.erase(win);
    e.Skip();
  });
  win->Bind(wxEVT_SIZE, [win](wxSizeEvent& e) {
    e.Skip();
    std::map<wxTopLevelWindow*, Watch>::iterator it = g_watched.find(win);
    if (it == g_watched.end() || it->second.pending)
      return;
    if (!outsideDisplay(win)) {
      it->second.tries = 0;
      return;
    }
    //  The window manager put back the size the last fit changed: it
    //  insists on it, and fitting again would make the window hop (#275).
    if (win->GetClientSize() == it->second.refused)
      return;
    //  A window that will not obey (a minimum size larger than the display)
    //  must not be chased for ever.
    if (it->second.tries >= 3)
      return;
    it->second.pending = true;
    it->second.tries++;
    it->second.refused = win->GetClientSize();
    win->CallAfter([win]() {
      std::map<wxTopLevelWindow*, Watch>::iterator w = g_watched.find(win);
      if (w == g_watched.end())
        return;
      w->second.pending = false;
      ewxWindowUtils::fitToDisplay(win);
    });
  });
}


//  Only a window that grew is moved: one that kept its size was clamped
//  before the map, and stands where the user or the app has put it since.
void clampIfGrown(wxTopLevelWindow *win, const wxSize& before)
{
  win->CallAfter([win, before]() {
    if (!win->IsShown())
      return;
    //  The client size: the frame's grows by the title bar at every map.
    wxSize now = win->GetClientSize();
    if (now.x > before.x || now.y > before.y)
      ewxWindowUtils::keepOnDisplay(win);
  });
}


#if defined(__WXGTK__)
struct MapWait
{
  wxTopLevelWindow *win;
  wxSize before;
  gulong handler;
};

gboolean onFirstMap(GtkWidget *w, GdkEvent *, gpointer data)
{
  MapWait *wait = (MapWait *) data;
  clampIfGrown(wait->win, wait->before);
  g_signal_handler_disconnect(w, wait->handler);   // frees wait
  return FALSE;
}

void freeMapWait(gpointer data, GClosure *)
{
  delete (MapWait *) data;
}
#endif

} // namespace


wxSize ewxWindowUtils::clientCapForDisplay(wxTopLevelWindow *win)
{
  wxRect area = displayArea(win);
  wxSize frame = win->GetSize() - win->GetClientSize();
  wxSize cap(area.width - frame.x,
             area.height - frame.y - TITLE_RESERVE);
  if (cap.x <= 0)
    cap.x = area.width;
  if (cap.y <= 0)
    cap.y = area.height;
  return cap;
}


void ewxWindowUtils::keepOnDisplay(wxTopLevelWindow *win)
{
  if (placedByDesktop(win))
    return;

  wxRect area = displayArea(win);
  wxPoint pos = win->GetPosition();
  wxSize size = win->GetSize();
  size.y += TITLE_RESERVE;

  int x = wxMax(area.x, wxMin(pos.x, area.x + area.width - size.x));
  int y = wxMax(area.y, wxMin(pos.y, area.y + area.height - size.y));
  if (x != pos.x || y != pos.y)
    win->Move(x, y);
}


void ewxWindowUtils::keepOnDisplayOnceMapped(wxTopLevelWindow *win)
{
  const wxSize before = win->GetClientSize();
#if defined(__WXGTK__)
  //  wx maps the window later than Show() when it first asks the window
  //  manager for the frame's extents, so a CallAfter() from Show() can come
  //  before the growth.
  GtkWidget *w = win->GetHandle();
  if (!w)
    return;
#ifdef GDK_WINDOWING_X11
  //  A Wayland client neither knows nor sets its position.
  if (!GDK_IS_X11_DISPLAY(gtk_widget_get_display(w)))
    return;
#endif
  MapWait *wait = new MapWait;
  wait->win = win;
  wait->before = before;
  wait->handler = g_signal_connect_data(w, "map-event",
                                        G_CALLBACK(onFirstMap), wait,
                                        freeMapWait, (GConnectFlags) 0);
#else
  clampIfGrown(win, before);
#endif
}


void ewxWindowUtils::detachFromParent(wxTopLevelWindow *win)
{
#if defined(__WXGTK__)
  GtkWidget *w = win ? win->GetHandle() : 0;
  if (w && GTK_IS_WINDOW(w)) {
    gtk_window_set_transient_for(GTK_WINDOW(w), NULL);
    if (!gtk_widget_get_mapped(w))
      gtk_window_set_type_hint(GTK_WINDOW(w), GDK_WINDOW_TYPE_HINT_NORMAL);
  }
#else
  (void)win;
#endif
}


void ewxWindowUtils::fitToDisplay(wxTopLevelWindow *win, wxSizer *fixedRow)
{
  if (win == NULL)
    return;

  watch(win);
  wxSize cap = clientCapForDisplay(win);
  FitScroller *scroller = findScroller(win);
  wxSizer *sizer = win->GetSizer();

  //  A minimum size the app set for a roomier screen is the content's
  //  natural size, and would keep the window off the display whatever is
  //  asked of it.
  wxSize least = win->GetMinClientSize();

  if (scroller == NULL && sizer != NULL && !mustNotScroll(win)) {
    wxSize natural = sizer->GetMinSize();
    natural.x = wxMax(natural.x, least.x);
    natural.y = wxMax(natural.y, least.y);
    if (natural.x > cap.x || natural.y > cap.y) {
      //  The content sizer is detached from the window here, so what it
      //  holds is split before it is wrapped.
      if (fixedRow == NULL)
        fixedRow = detachButtonTail(sizer);
      else
        sizer->Detach(fixedRow);
      sizer->SetMinSize(wxSize(
        least.x, wxMax(0, least.y - (fixedRow ? fixedRow->GetMinSize().y : 0))));
      scroller = wrapContent(win, sizer, fixedRow);
    }
  }

  if (least.x > cap.x || least.y > cap.y)
    win->SetMinClientSize(wxSize(least.x > cap.x ? cap.x : least.x,
                                 least.y > cap.y ? cap.y : least.y));

  wxSize client = win->GetClientSize();
  wxSize target(wxMin(client.x, cap.x), wxMin(client.y, cap.y));
  if (scroller != NULL) {
    scroller->InvalidateBestSize();
    win->GetSizer()->Layout();
    //  The scroller's virtual size must follow the content's minimum, or a
    //  sizer is given less than it needs and rows draw over each other.
    if (scroller->GetSizer()) {
      scroller->GetSizer()->Layout();
      scroller->SetVirtualSize(scroller->GetSizer()->GetMinSize());
    }
    wxSize fit = win->GetSizer()->GetMinSize();
    win->SetMinClientSize(fit);
    target = wxSize(wxMin(wxMax(client.x, fit.x), cap.x),
                    wxMin(wxMax(client.y, fit.y), cap.y));
  }
  if (target != client)
    win->SetClientSize(target);

  win->Layout();
  //  The outer layout does not re-lay the scroller's own content when only
  //  the content's natural size changed (a section shown or resized after
  //  the wrap), which left it at its old height with no scrollbar.
  if (scroller != NULL) {
    scroller->Layout();
    scroller->FitInside();
  }
  keepOnDisplay(win);
}


void ewxWindowUtils::revealInScroller(wxWindow *child)
{
  wxScrolledWindow *sw = NULL;
  for (wxWindow *w = child ? child->GetParent() : NULL; w && !sw;
       w = w->GetParent())
    sw = dynamic_cast<wxScrolledWindow*>(w);
  if (!sw)
    return;
  int ux, uy;
  sw->GetScrollPixelsPerUnit(&ux, &uy);
  if (uy <= 0)
    return;
  const wxPoint pos = sw->CalcUnscrolledPosition(
      sw->ScreenToClient(child->GetScreenPosition()));
  const int top = pos.y, bottom = pos.y + child->GetSize().y;
  const int viewTop = sw->GetViewStart().y * uy;
  const int viewH = sw->GetClientSize().y;
  if (top >= viewTop && bottom <= viewTop + viewH)
    return;
  const int want = wxMax(0, wxMin(top, bottom - viewH));
  sw->Scroll(-1, want / uy);
}


//  ---- clipping audit -------------------------------------------------

#include "wx/tglbtn.h"
#include "wx/spinctrl.h"
#include "wx/combobox.h"
#include "wx/combo.h"
#include "wx/choice.h"
#include "wx/radiobox.h"
#include "wx/statbox.h"
#include "wx/scrolwin.h"
#include "wx/textctrl.h"
#include "wx/button.h"
#include "wx/weakref.h"
#include "wx/timer.h"
#include "wx/image.h"
#include "wx/dcscreen.h"
#include "wx/dcmemory.h"
#include <set>

namespace {

//  Windows whose children are laid out by the window itself, or that
//  scroll: what lies outside them is not a clipped control.
bool scrollsOrIsCustom(wxWindow *w)
{
  //  (wxCLASSINFO(wxScrolledWindow) is wxPanel's: the template has none.)
  return dynamic_cast<wxScrollHelper*>(w) != NULL ||
         w->IsKindOf(wxCLASSINFO(wxGLCanvas)) ||
         (w->GetClassInfo()->GetClassName() == wxString("wxGrid") ||
          w->GetClassInfo()->GetClassName() == wxString("wxListCtrl") ||
          w->GetClassInfo()->GetClassName() == wxString("wxTreeCtrl") ||
          w->GetClassInfo()->GetClassName() == wxString("wxHtmlWindow") ||
          w->GetClassInfo()->GetClassName() == wxString("wxGenericTreeCtrl") ||
          w->GetClassInfo()->GetClassName() == wxString("wxDataViewCtrl"));
}

//  Windows whose insides are drawn by the window itself: their children
//  (if any) are not controls to audit.
bool isOpaque(wxWindow *w)
{
  return w->IsKindOf(wxCLASSINFO(wxGLCanvas)) ||
         (dynamic_cast<wxScrollHelper*>(w) != NULL &&
          dynamic_cast<wxPanel*>(w) == NULL) ||
         w->GetClassInfo()->GetClassName() == wxString("wxGrid") ||
         w->GetClassInfo()->GetClassName() == wxString("wxListCtrl") ||
         w->GetClassInfo()->GetClassName() == wxString("wxTreeCtrl") ||
         w->GetClassInfo()->GetClassName() == wxString("wxHtmlWindow") ||
         w->GetClassInfo()->GetClassName() == wxString("wxGenericTreeCtrl") ||
         w->GetClassInfo()->GetClassName() == wxString("wxDataViewCtrl");
}

wxRect screenRect(wxWindow *w)
{
  return wxRect(w->GetScreenPosition(), w->GetSize());
}

wxRect clientScreenRect(wxWindow *w)
{
  return wxRect(w->ClientToScreen(wxPoint(0, 0)), w->GetClientSize());
}

std::string describeWindow(wxWindow *w)
{
  wxString text = w->GetLabel();
  if (text.empty()) {
    wxTextCtrl *t = wxDynamicCast(w, wxTextCtrl);
    if (t) text = t->GetValue();
  }
  if (text.empty()) text = w->GetToolTipText();
  if (text.length() > 40) text = text.Left(40) + "...";
  text.Replace("\t", " ");
  text.Replace("\n", " ");
  wxString out = w->GetClassInfo()->GetClassName();
  if (!text.empty()) out << " \"" << text << "\"";
  wxWindow *p = w->GetParent();
  //  The nearest ancestor with something to call it by.
  for (int up = 0; p && up < 4; ++up, p = p->GetParent()) {
    wxString name = p->GetLabel();
    if (name.empty()) name = p->GetName();
    if (!name.empty() && name != "panel" && name != "frame" &&
        name != "dialog") {
      if (name.length() > 30) name = name.Left(30);
      name.Replace("\t", " ");
      name.Replace("\n", " ");
      out << " in " << p->GetClassInfo()->GetClassName() << " \"" << name
          << "\"";
      break;
    }
  }
  return out.ToStdString();
}

//  True if the bitmap draws something: any pixel with alpha, or, without
//  an alpha channel, any pixel unlike the corner.
bool bitmapShowsAnything(const wxBitmap& bmp)
{
  if (!bmp.IsOk()) return false;
  wxImage img = bmp.ConvertToImage();
  if (!img.IsOk()) return false;
  const int w = img.GetWidth(), h = img.GetHeight();
  const unsigned char *rgb = img.GetData();
  if (img.HasAlpha()) {
    const unsigned char *a = img.GetAlpha();
    for (int i = 0; i < w*h; ++i) if (a[i] > 32) return true;
    return false;
  }
  for (int i = 1; i < w*h; ++i) {
    if (abs(rgb[3*i] - rgb[0]) + abs(rgb[3*i+1] - rgb[1]) +
        abs(rgb[3*i+2] - rgb[2]) > 40) return true;
  }
  return false;
}

//  What is being looked at, written before it is touched, so a crash in
//  the walk names its window.
void traceWindow(wxWindow *w, const char *stage = "")
{
  static FILE *trace = NULL;
  static bool tried = false;
  if (!tried) {
    tried = true;
    const char *dir = getenv("ECCE_CLIP_SHOTS");
    if (dir) trace = fopen((std::string(dir) + "/trace.txt").c_str(), "a");
  }
  if (!trace) return;
  fprintf(trace, "%s %p %s %d,%d\n", stage, (void*)w,
          (const char*) wxString(w->GetClassInfo()->GetClassName()).utf8_str(),
          w->GetSize().x, w->GetSize().y);
  fflush(trace);
}

void auditWindow(wxWindow *w, wxWindow *top, std::vector<std::string>& out)
{
  traceWindow(w);
  auto add = [&](const char *kind, const std::string& detail) {
    wxRect r = screenRect(w);
    out.push_back(std::string(kind) + "\t" + describeWindow(w) + "\t" +
                  detail + "\t" +
                  wxString::Format("%d,%d,%d,%d", r.x, r.y, r.width,
                                   r.height).ToStdString());
  };

  const wxSize size = w->GetSize();
  traceWindow(w, " outside");
  if (w != top && size.x > 0 && size.y > 0) {
    //  A control that sticks out of any ancestor's client area is cut.
    wxRect me = screenRect(w);
    for (wxWindow *a = w->GetParent(); a; a = a->GetParent()) {
      if (scrollsOrIsCustom(a)) break;
      //  A frame's status bar and toolbars lie outside its client area.
      wxRect area = a->IsKindOf(wxCLASSINFO(wxTopLevelWindow))
                    ? screenRect(a) : clientScreenRect(a);
      //  A panel that is the virtual area of a scroller: its screen origin
      //  moves with the scroll position (wxGTK reports it 20 px off the
      //  boxes in it), so compare in the panel's own coordinates.
      if (a->GetParent() && dynamic_cast<wxScrollHelper*>(a->GetParent()) &&
          a->IsKindOf(wxCLASSINFO(wxPanel)) && !a->IsKindOf(wxCLASSINFO(wxControl))) {
        //  Only through plain panels and boxes: a notebook page's position
        //  is not relative to the notebook's client area.
        wxPoint p(0, 0);
        bool plain = true;
        for (wxWindow *c = w; c != a; c = c->GetParent()) {
          p += c->GetPosition();
          if (c != w && c->IsKindOf(wxCLASSINFO(wxControl))) plain = false;
          if (c != w && c->GetParent() != a && !c->IsKindOf(wxCLASSINFO(wxPanel)))
            plain = false;
        }
        if (plain) me = wxRect(p + area.GetTopLeft(), size);
      }
      if (me.x < area.x - 1 || me.y < area.y - 1 ||
          me.GetRight() > area.GetRight() + 1 ||
          me.GetBottom() > area.GetBottom() + 1) {
        const int over = wxMax(wxMax(area.x - me.x, me.GetRight() - area.GetRight()),
                               wxMax(area.y - me.y, me.GetBottom() - area.GetBottom()));
        add("outside-parent",
            wxString::Format("%dx%d, %d px outside %s's %dx%d client area",
                             size.x, size.y, over,
                             (const char*) wxString(a->GetClassInfo()->GetClassName()).utf8_str(),
                             area.width, area.height).ToStdString());
        break;
      }
      if (a == top) break;
    }
  }

  traceWindow(w, " best");
  //  Controls whose best size is the size of what they show.  Choices,
  //  combo boxes and spin controls are sized by the app on purpose; what
  //  they hold is checked below.
  const bool fixedContent =
      w->IsKindOf(wxCLASSINFO(wxStaticText)) ||
      w->IsKindOf(wxCLASSINFO(wxButton)) ||
      w->IsKindOf(wxCLASSINFO(wxToggleButton)) ||
      w->IsKindOf(wxCLASSINFO(wxCheckBox)) ||
      w->IsKindOf(wxCLASSINFO(wxRadioButton)) ||
      w->IsKindOf(wxCLASSINFO(wxRadioBox));
  wxStaticText *st = wxDynamicCast(w, wxStaticText);
  const bool ellipsized = st && (st->GetWindowStyleFlag() & wxST_ELLIPSIZE_MASK);
  if (fixedContent && !ellipsized && size.x > 0 && size.y > 0) {
    wxSize best = w->GetBestSize();
    //  Buttons are as high as their row makes them and a button without a
    //  label is an icon of the app's own size: only the width of a labelled
    //  button can truncate it.
    const bool isButton = w->IsKindOf(wxCLASSINFO(wxButton)) ||
                          w->IsKindOf(wxCLASSINFO(wxToggleButton));
    if (isButton) {
      best.y = size.y;
      if (w->GetLabel().empty()) best.x = size.x;
    }
    if (size.x + 2 < best.x || size.y + 2 < best.y) {
      //  A wrapped label's best size is what it needs at the width it has,
      //  so a short one is cut, not wrapped.
      add("smaller-than-best",
          wxString::Format("is %dx%d, needs %dx%d", size.x, size.y, best.x,
                           best.y).ToStdString());
    }
  }

  traceWindow(w, " button");
  wxButton *btn = wxDynamicCast(w, wxButton);
  if (btn) {
    wxBitmap bmp = btn->GetBitmap();
    const bool hasLabel = !btn->GetLabel().empty();
    const bool hasBitmap = bmp.IsOk();
    //  An empty button that is a colour swatch has its own background.
    const bool swatch = !hasLabel && !hasBitmap && w->GetParent() &&
        w->GetBackgroundColour() != w->GetParent()->GetBackgroundColour();
    if (!hasLabel && !hasBitmap && !swatch) {
      add("empty-button", "no label and no bitmap");
    } else if (!hasLabel && hasBitmap && !bitmapShowsAnything(bmp)) {
      add("blank-bitmap",
          wxString::Format("bitmap %dx%d draws nothing", bmp.GetWidth(),
                           bmp.GetHeight()).ToStdString());
    }
  }

  traceWindow(w, " text");
  //  A single-line field narrower than what it holds.
  wxString value;
  int pad = 0;
  wxTextCtrl *tc = wxDynamicCast(w, wxTextCtrl);
  if (tc && !tc->IsMultiLine() && !(tc->GetWindowStyleFlag() & wxTE_PASSWORD)) {
    value = tc->GetValue();
    if (!value.empty()) {
      wxSize need = tc->GetSizeFromTextSize(
          tc->GetTextExtent(value).x);
      //  GTK's entry keeps more room for its frame and padding than
      //  GetSizeFromTextSize reports: "20" in a 30 px field showed "2(".
      pad = wxMax(need.x - tc->GetTextExtent(value).x, 24);
    }
  }
  wxComboBox *cb = wxDynamicCast(w, wxComboBox);
  if (cb) { value = cb->GetValue(); pad = 36; }
  wxComboCtrl *cc = wxDynamicCast(w, wxComboCtrl);
  if (cc) { value = cc->GetValue(); pad = 36; }
  wxChoice *ch = wxDynamicCast(w, wxChoice);
  if (ch && ch->GetSelection() != wxNOT_FOUND) {
    value = ch->GetStringSelection(); pad = 36;
  }
  wxSpinCtrl *sp = wxDynamicCast(w, wxSpinCtrl);
  if (sp) { value = wxString::Format("%d", sp->GetValue()); pad = 36; }
  if (!value.empty()) {
    const int need = w->GetTextExtent(value).x + pad;
    if (size.x < need) {
      std::string v = value.ToStdString();
      if (v.size() > 30) v = v.substr(0, 30) + "...";
      add("text-wider-than-field",
          wxString::Format("field is %d px wide, value \"%s\" needs %d",
                           size.x, v.c_str(), need).ToStdString());
    }
  }
}

void walk(wxWindow *w, wxWindow *top, std::vector<std::string>& out)
{
  if (!w->IsShown()) return;
  if (w->IsKindOf(wxCLASSINFO(wxTopLevelWindow)) && w != top) return;
  if (w->IsShownOnScreen()) auditWindow(w, top, out);
  traceWindow(w, " kids");
  if (isOpaque(w)) return;
  //  A combo box's or spin control's inner text field is not a control of
  //  ours.
  if (w->IsKindOf(wxCLASSINFO(wxComboBox)) ||
      w->IsKindOf(wxCLASSINFO(wxComboCtrl)) ||
      w->IsKindOf(wxCLASSINFO(wxSpinCtrl)) ||
      w->IsKindOf(wxCLASSINFO(wxSpinCtrlDouble)) ||
      w->IsKindOf(wxCLASSINFO(wxRadioBox))) return;
  const wxWindowList& kids = w->GetChildren();
  for (wxWindowList::compatibility_iterator n = kids.GetFirst(); n;
       n = n->GetNext())
    walk(n->GetData(), top, out);
}

void collectButtons(wxWindow *w, wxWindow *top, std::vector<wxButton*>& out,
                    bool all = false)
{
  if (!w->IsShown()) return;
  if (w->IsKindOf(wxCLASSINFO(wxTopLevelWindow)) && w != top) return;
  wxButton *b = wxDynamicCast(w, wxButton);
  if (b && b->IsShownOnScreen() && (all || !b->GetLabel().empty()))
    out.push_back(b);
  if (isOpaque(w)) return;
  const wxWindowList& kids = w->GetChildren();
  for (wxWindowList::compatibility_iterator n = kids.GetFirst(); n;
       n = n->GetNext())
    collectButtons(n->GetData(), top, out, all);
}

//  Labelled buttons: none shorter than the standard button, and those side
//  by side in one parent are as tall as each other.
void buttonRows(wxWindow *top, std::vector<std::string>& out)
{
  std::vector<wxButton*> buttons;
  collectButtons(top, top, buttons);
  for (size_t i = 0; i < buttons.size(); ++i) {
    wxButton *a = buttons[i];
    const wxSize standard = wxButton::GetDefaultSize(a);
    wxRect ra = screenRect(a);
    if (ra.height + 2 < standard.y && ra.height > 0) {
      out.push_back(std::string("button-height\t") + describeWindow(a) +
          "\t" + wxString::Format("is %d px high, a standard button is %d",
                                   ra.height, standard.y).ToStdString() +
          "\t" + wxString::Format("%d,%d,%d,%d", ra.x, ra.y, ra.width,
                                   ra.height).ToStdString());
    }
    for (size_t j = i + 1; j < buttons.size(); ++j) {
      wxButton *b = buttons[j];
      if (a->GetParent() != b->GetParent()) continue;
      wxRect rb = screenRect(b);
      const int overlap = wxMin(ra.GetBottom(), rb.GetBottom()) -
                          wxMax(ra.y, rb.y);
      if (overlap * 2 < wxMin(ra.height, rb.height)) continue;
      if (abs(ra.height - rb.height) > 2) {
        out.push_back(std::string("row-height-differs\t") + describeWindow(a) +
            "\t" + wxString::Format("%d px high beside %d px: ",
                                     ra.height, rb.height).ToStdString() +
            describeWindow(b) + "\t" +
            wxString::Format("%d,%d,%d,%d", ra.x, ra.y, ra.width,
                             ra.height).ToStdString());
      }
    }
  }
}

}  // namespace


std::vector<std::string> ewxWindowUtils::clipFindings(wxWindow *top)
{
  std::vector<std::string> out;
  if (top) {
    walk(top, top, out);
    buttonRows(top, out);
  }
  return out;
}


wxRect ewxWindowUtils::drawnRect(wxWindow *win)
{
#if defined(__WXGTK__)
  GtkWidget *w = win ? (GtkWidget*)win->GetHandle() : NULL;
  GtkWidget *parent = win && win->GetParent() ?
                      (GtkWidget*)win->GetParent()->GetHandle() : NULL;
  if (w && parent && gtk_widget_get_realized(w) && gtk_widget_get_visible(w)) {
    GtkAllocation a;
    gtk_widget_get_allocation(w, &a);
    //  The allocation is relative to the parent's GdkWindow; the parent's
    //  own (0,0) is where its first child sits when nothing is scrolled.
    int x = 0, y = 0;
    if (gtk_widget_translate_coordinates(w, parent, 0, 0, &x, &y)) {
      const wxPoint origin = win->GetParent()->GetClientAreaOrigin();
      return wxRect(x - origin.x, y - origin.y, a.width, a.height);
    }
    return wxRect(a.x, a.y, a.width, a.height);
  }
#endif
  return win ? win->GetRect() : wxRect();
}

int ewxWindowUtils::applyChildRects(wxWindow *win)
{
  int stale = 0;
#if defined(__WXGTK__)
  if (!win || !win->IsShownOnScreen()) return 0;
  bool here = false;
  for (wxWindow *k : win->GetChildren()) {
    if (!k->IsShown() || k->IsTopLevel()) continue;
    if (k->GetRect() != drawnRect(k)) here = true;
    stale += applyChildRects(k);
  }
  //  wxPizza stores a moved child's place and relies on a queued resize to
  //  allocate it; a resize queued while GTK is allocating is dropped, and
  //  the child stays where it was until the pizza is allocated again.
  //  Re-allocating the pizza at its own size applies the stored places.
  GtkWidget *pizza = win->m_wxwindow ? win->m_wxwindow : win->m_widget;
  if (here && pizza && gtk_widget_get_realized(pizza)) {
    GtkAllocation a;
    gtk_widget_get_allocation(pizza, &a);
#if GTK_CHECK_VERSION(3, 20, 0)
    gtk_widget_queue_allocate(pizza);
#endif
    gtk_widget_size_allocate(pizza, &a);
    stale++;
  }
#endif
  return stale;
}

void ewxWindowUtils::clipAuditReport(wxWindow *top, const std::string& tag)
{
  const char *path = getenv("ECCE_CLIP_AUDIT");
  if (!path || !top) return;
  std::vector<std::string> found = clipFindings(top);
  wxRect r = screenRect(top);
  std::string shot;
  const char *dir = getenv("ECCE_CLIP_SHOTS");
  if (dir) {
    std::string safe = tag;
    for (size_t i = 0; i < safe.size(); ++i)
      if (!isalnum((unsigned char)safe[i]) && safe[i] != '.' && safe[i] != '-')
        safe[i] = '_';
    shot = std::string(dir) + "/" + safe + ".png";
    //  The test harness grabs the screen from outside (a grab from inside
    //  returned a stale root window): ask by creating <shot>.req, give the
    //  window a moment to paint, and wait for <shot>.ack.
    const std::string req = shot + ".req", ack = shot + ".ack";
    if (FILE *r = fopen(req.c_str(), "w")) fclose(r);
    bool got = false;
    for (int i = 0; i < 200 && !got; ++i) {
      wxTheApp->Yield(true);
      wxMilliSleep(50);
      if (FILE *a = fopen(ack.c_str(), "r")) { fclose(a); got = true; }
    }
    if (!got) shot.clear();
  }
  FILE *f = fopen(path, "a");
  if (!f) return;
  fprintf(f, "WINDOW\t%s\t%d,%d,%d,%d\t%s\t%s\n", tag.c_str(), r.x, r.y,
          r.width, r.height, (const char*) wxString(top->GetClassInfo()->GetClassName()).utf8_str(),
          shot.c_str());
  for (size_t i = 0; i < found.size(); ++i)
    fprintf(f, "FINDING\t%s\t%s\n", tag.c_str(), found[i].c_str());
  //  Every button, for the harness to check against the pixels.
  std::vector<wxButton*> buttons;
  collectButtons(top, top, buttons, true);
  for (size_t i = 0; i < buttons.size(); ++i) {
    wxRect b = screenRect(buttons[i]);
    fprintf(f, "BUTTON\t%s\t%s\t%d,%d,%d,%d\n", tag.c_str(),
            describeWindow(buttons[i]).c_str(), b.x, b.y, b.width, b.height);
  }
  fclose(f);
}


void ewxWindowUtils::scheduleClipAudit(wxTopLevelWindow *win)
{
  if (!getenv("ECCE_CLIP_AUDIT") || !win) return;
  static std::set<wxWindow*> seen;
  if (!seen.insert(win).second) return;
  wxWeakRef<wxTopLevelWindow> ref(win);
  wxTimer *timer = new wxTimer();   // lives until the process exits
  timer->Bind(wxEVT_TIMER, [ref](wxTimerEvent&) {
    if (!ref) return;
    wxString title = ref->GetTitle();
    if (title.empty()) title = ref->GetClassInfo()->GetClassName();
    ewxWindowUtils::clipAuditReport(
        ref.get(), (wxTheApp->GetAppName() + ":" + title).ToStdString());
  });
  timer->StartOnce(5000);
}


wxTimer *ewxWindowTimer(wxWindow *win)
{
  wxTimer *timer = new wxTimer();
  win->Bind(wxEVT_DESTROY, [win, timer](wxWindowDestroyEvent& ev) {
    if (ev.GetEventObject() == win) delete timer;
    ev.Skip();
  });
  return timer;
}
