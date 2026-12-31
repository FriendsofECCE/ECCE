#ifndef SEEDMENUS_HH
#define SEEDMENUS_HH
// Hides the menu items the seed in use hides (#953, util/Seed.H).
// On GTK an item is hidden, not removed, so code that finds, checks or
// enables it by id keeps working; elsewhere it is removed.

class wxMenu;
class wxMenuBar;
class wxMenuItem;

namespace SeedMenus {
  void apply(wxMenuBar* bar);
  void apply(wxMenu* menu);
  // True for an item apply() hid (on GTK; elsewhere it is gone).
  bool isHidden(wxMenuItem* item);
}

#endif
