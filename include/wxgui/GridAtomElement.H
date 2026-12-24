/**
 * @file
 *
 *
 */
#ifndef GRIDATOMELEMENT_HH
#define GRIDATOMELEMENT_HH

#include "util/InvalidException.H"

#include "wxgui/GridElement.H"

class AtomProperty;
class Residue;
class TAtm;

class GridAtomElement : public GridElement 
{
  public:

    GridAtomElement(TAtm *atom, AtomProperty *property)
;
    GridAtomElement(Residue *res, AtomProperty *property)
;

    virtual ~GridAtomElement();

    virtual bool isValidValue();

    virtual wxGridCellAttr *getAttributes();

    virtual int getDefaultWidth();
    virtual bool hasDefaultWidth();

    /// The value as the atom has it now, in place.
    void reread(TAtm *atom) { setValue(getAtomValue(atom)); }

    string getElement();
    int getIndex();

    // The cell of the structure shown: the fractional columns read it.
    // Rows are the vectors a, b, c.
    static void setCell(const double basis[3][3]);
    static void clearCell();

  protected:

    wxString getAtomValue(TAtm *atom);
    wxString getResidueValue(Residue *res);
    bool isValidAtomName();
    bool isValidBehavior();
    bool isValidAtomType();
    bool isValidLinkType();

    string p_element; /**< Atoms atomic symbol */
    int p_index;  /**< Atoms index */

};

#endif

