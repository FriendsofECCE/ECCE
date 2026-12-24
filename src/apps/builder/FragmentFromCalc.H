// Replace Group: the new group is cut from another calculation's last
// geometry (#866).
#ifndef FRAGMENTFROMCALC_H
#define FRAGMENTFROMCALC_H

#include <functional>
#include <string>
#include <vector>

#include <wx/dialog.h>
#include <wx/panel.h>

#include "tdat/FragGraft.H"
#include "util/EcceURL.H"

class wxTextCtrl;
class wxTreeCtrl;
class wxTreeItemId;

namespace FragmentFromCalc {

/// The last geometry of a stored calculation.
struct Source {
  FragGraft::Mol mol;      // atoms numbered as in the calculation, dummies left out
  int charge = 0;          // of the calculation
  bool formal = true;      // the atoms' own charges add up to it
  int multiplicity = 1;
};

/// Reads `url`; the reason if it has no structure, else empty.
std::string read(const EcceURL& url, Source& src);

/// Cuts at the atom named `atom` ("H5" or "5").  `text` gets the fragment as
/// the replace command takes it, `notes` what the user must know: a charge,
/// unpaired electrons, a cut double bond.  The reason on failure, else empty.
std::string cut(const Source& src, const std::string& atom, std::string& text,
                std::string& notes, std::vector<int> *removed = 0, int *join = 0);

/// The molecule as balls and sticks: drag turns it, a click names an atom.
class View : public wxPanel
{
  public:
    View(wxWindow *parent, std::function<void(int)> onPick);
    void setMol(const FragGraft::Mol *mol);
    void mark(const std::vector<int>& removed, int join);
    wxPoint position(int atom) const;
  private:
    void paint(wxPaintEvent&);
    void project(std::vector<double>& xyz, double& scale) const;
    int  atomAt(const wxPoint& p) const;
    void turn(int dx, int dy);
    const FragGraft::Mol *p_mol = 0;
    std::vector<char> p_removed;
    int p_join = -1;
    double p_rot[3][3];
    std::function<void(int)> p_onPick;
    wxPoint p_last, p_down;
};

class Dialog : public wxDialog
{
  public:
    /// `current` is the open calculation ("" for none): its folder is shown.
    Dialog(wxWindow *parent, const std::string& current);
    std::string fragment() const { return p_text; }
    std::string notes() const { return p_notes; }
    void choose(const std::string& url);
    void clickAtom(int atom);   // for scripts: a real mouse event on the picture
    std::string said() const;
  private:
    void fill(const wxTreeItemId& item);
    void update();
    void say(const std::string& text);
    std::string p_current, p_text, p_notes, p_name;
    Source p_src;
    wxTreeCtrl *p_tree;
    View *p_view;
    wxTextCtrl *p_atom, *p_info;
};

}  // namespace FragmentFromCalc

#endif
