#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#if defined(__WXGTK__)
extern "C" {
  #include <gtk/gtk.h>
}
#endif

#include "util/Seed.H"
#include "wxgui/SeedMenus.H"

#include <vector>

namespace SeedMenus {

static void setShown(wxMenuItem* item, bool shown)
{
#if defined(__WXGTK__)
  if (GtkWidget* w = item->GetMenuItem()) gtk_widget_set_visible(w, shown);
#else
  (void)item; (void)shown;
#endif
}

bool isHidden(wxMenuItem* item)
{
#if defined(__WXGTK__)
  GtkWidget* w = item ? item->GetMenuItem() : NULL;
  return w && !gtk_widget_get_visible(w);
#else
  return false;
#endif
}

// Without a seed, menus are left alone until one has been used.
static bool g_used = false;

void apply(wxMenu* menu)
{
  if (!menu || (!g_used && Seed::current().empty())) return;
  g_used = true;
  std::vector<wxMenuItem*> items;   // a copy: removal below
  for (wxMenuItemList::compatibility_iterator n = menu->GetMenuItems().GetFirst();
       n; n = n->GetNext())
    items.push_back(n->GetData());
  for (wxMenuItem* item : items) {
    if (item->IsSeparator()) continue;
    const bool hide = Seed::hidesMenu(item->GetItemLabel().ToStdString());
    if (item->IsSubMenu()) apply(item->GetSubMenu());
#if defined(__WXGTK__)
    setShown(item, !hide);
#else
    if (hide) delete menu->Remove(item);
#endif
  }
#if defined(__WXGTK__)
  // A separator with nothing shown before it (or after it, at the end) goes.
  bool before = false;
  wxMenuItem* pending = NULL;
  for (wxMenuItem* item : items) {
    if (item->IsSeparator()) {
      setShown(item, false);
      if (before && !pending) pending = item;
    } else if (!isHidden(item)) {
      if (pending) setShown(pending, true);
      pending = NULL;
      before = true;
    }
  }
#endif
}

void apply(wxMenuBar* bar)
{
  if (!bar) return;
  for (size_t i = 0; i < bar->GetMenuCount(); i++) apply(bar->GetMenu(i));
}

void check(wxMenu* menu, int id, bool on)
{
  if (menu && menu->FindItem(id)) menu->Check(id, on);
}

void enable(wxMenu* menu, int id, bool on)
{
  if (menu && menu->FindItem(id)) menu->Enable(id, on);
}

void check(wxMenuBar* bar, const wxString& menu, const wxString& label, bool on)
{
  const int id = bar ? bar->FindMenuItem(menu, label) : wxNOT_FOUND;
  if (id != wxNOT_FOUND) bar->Check(id, on);
}

void enable(wxMenuBar* bar, const wxString& menu, const wxString& label, bool on)
{
  const int id = bar ? bar->FindMenuItem(menu, label) : wxNOT_FOUND;
  if (id != wxNOT_FOUND) bar->Enable(id, on);
}

}  // namespace SeedMenus
