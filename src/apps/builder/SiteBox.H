#ifndef SITEBOX_H
#define SITEBOX_H

#include <functional>
#include <string>
#include <vector>
#include <wx/panel.h>

class Command;
class SGContainer;
class wxButton;
class wxCheckBox;
class wxChoice;
class wxSpinCtrl;
class wxTextCtrl;

// The "Sites" fold of the Periodic Builder (#699): choose sites by label or
// element and a distance rule, then replace, remove or select them or put a
// group on them; find and fill the voids of the cell.
class SiteBox : public wxPanel
{
public:
  SiteBox(wxWindow *parent, std::function<SGContainer*()> scene,
          std::function<bool(Command*)> execute, std::function<void()> resized);
  // "<action> key=value ...": fills the fields and presses Apply; the reason
  // when that is refused.  The answer is printed after "SITES:".
  std::string scriptCommand(const std::vector<std::string>& w);

private:
  void open(bool on);
  void enableFields();
  bool apply();                 // false: refused, the note says why
  bool refuse(const std::string& why);
  void note(const std::string& text);

  std::function<SGContainer*()> p_scene;
  std::function<bool(Command*)> p_execute;
  std::function<void()> p_resized;
  wxButton *p_toggle;
  wxPanel *p_body;
  wxChoice *p_action;
  wxTextCtrl *p_sites, *p_count, *p_new, *p_near, *p_min, *p_max, *p_radius, *p_note;
  wxCheckBox *p_spread;
  wxSpinCtrl *p_seed;
};

#endif
