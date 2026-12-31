#ifndef SEEDMENUS_HH
#define SEEDMENUS_HH
// Hides the menu items the seed in use hides (#953, util/Seed.H).
// On GTK an item is hidden, not removed, so code that finds, checks or
// enables it by id keeps working; elsewhere it is removed.

#include "wx/string.h"

class wxMenu;
class wxMenuBar;
class wxMenuItem;

namespace SeedMenus {
  void apply(wxMenuBar* bar);
  void apply(wxMenu* menu);
  // True for an item apply() hid (on GTK; elsewhere it is gone).
  bool isHidden(wxMenuItem* item);
  // Check or enable an item only if it is there: off GTK a hidden item is
  // removed, and wx asserts on an id or label it cannot find.
  void check(wxMenu* menu, int id, bool on);
  void enable(wxMenu* menu, int id, bool on);
  void check(wxMenuBar* bar, const wxString& menu, const wxString& label, bool on);
  void enable(wxMenuBar* bar, const wxString& menu, const wxString& label, bool on);
}

#endif
