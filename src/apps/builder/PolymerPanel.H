#ifndef _POLYMERPANEL_H_
#define _POLYMERPANEL_H_

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "wx/panel.h"
#include "tdat/Fragment.H"
#include "wxviz/WxVizTool.H"

class wxChoice;
class wxSpinCtrl;
class wxTextCtrl;

/**
 * Tools > Polymer Crystal: a crystal, or one chain cut out of it, from a
 * repeat unit in fractional coordinates (tdat/PolymerCrystal.H, #694), or
 * from a drawn repeat unit and its torsions (tdat/PolymerChain.H).
 */
class PolymerPanel : public wxPanel, public WxVizTool
{
public:
  // built(true) is called when a structure with a cell was made.
  PolymerPanel(wxWindow *parent, std::function<void(bool)> built);

  // choose NAME | file PATH | text LINE;LINE;... | crystal NA NB NC |
  // oligomer N | torsions T... [density=D] [units=N] [chains=1|2|anti] | info.  Returns the error, empty if none.
  std::string scriptCommand(const std::vector<std::string>& w);

private:
  std::string choose(const wxString& name);
  std::string loadFile(const wxString& path);
  std::string make(bool crystal);
  std::string makeFromTorsions();
  std::string show(const Fragment& made, bool crystal, const std::string& name,
                   const std::string& report);

  std::function<void(bool)> p_built;
  wxString p_dir;
  wxChoice *p_ready;
  wxTextCtrl *p_text;
  wxTextCtrl *p_result;
  wxSpinCtrl *p_cells[3];
  wxSpinCtrl *p_units;
  wxTextCtrl *p_torsions;
  wxTextCtrl *p_density;
  wxChoice *p_chains;
  wxSpinCtrl *p_along;
  std::unique_ptr<Fragment> p_unit;      // the drawing the crystal came from
  std::vector<int> p_ends;
};

#endif
