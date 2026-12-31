#ifndef UNITCELLPANEL_H_
#define UNITCELLPANEL_H_

#include <string>

#include "tdat/CellCompare.H"

#include "PropertyPanel.H"

class ewxChoice;
class ewxTextCtrl;
class ewxButton;
class wxSpinCtrl;
class wxSpinCtrlDouble;

// The cell of a periodic result against a reference the user picks, values per
// formula unit, and the stress of each step (#702).
class Fragment;

class UnitCellPanel : public PropertyPanel
{
  DECLARE_DYNAMIC_CLASS(UnitCellPanel)

  public:
    UnitCellPanel() = default;

    static bool hasCell(IPropCalculation *calc);
    // The same answer from the structure already read: the file is not read
    // again, here nor by the next hasCell(calc) (isRelevant() when the panel
    // is made). A 50,000-atom .gro takes about a second each.
    static bool hasCell(IPropCalculation *calc, const Fragment& loaded);
    virtual bool isRelevant(IPropCalculation *calc) const { return hasCell(calc); }
    virtual void refresh();

    // One word of a scene script: step=N, cif=FILE, calc=URL, cell=NUMBERS,
    // zref=N or z=N.
    bool set(const std::string& what);
    std::string text() const;

  protected:
    virtual void initialize();

  private:
    enum Kind { STEP, CIF, CALCULATION, TYPED };

    bool readCif(const std::string& path);
    bool readCalculation(const std::string& url);
    void choose();
    void showControls();
    void show();

    ewxChoice *p_kind = 0;
    wxSpinCtrl *p_step = 0;
    ewxButton *p_choose = 0;
    ewxTextCtrl *p_typed = 0;
    wxWindow *p_stepNote = 0, *p_zrefLabel = 0;
    wxSpinCtrlDouble *p_z = 0, *p_zref = 0;
    ewxTextCtrl *p_text = 0;

    CellCompare::Side p_now, p_cif, p_other;
    std::string p_problem;         // why the chosen reference could not be read
    bool p_zByUser = false;        // the user's number stays when results arrive
};

#endif // UNITCELLPANEL_H_
