#ifndef CIFCALCULATION_H_
#define CIFCALCULATION_H_

#include <string>
  using std::string;

#include "AbstractPropCalculation.H"
#include "CalculationFactory.H"

class CifCalculation : public AbstractPropCalculation
{
  public:
    CifCalculation();
    CifCalculation(const EcceURL& url);

    // IPropCalculation virtuals
    virtual bool fragment(Fragment *frag);
    virtual bool getFragment(Fragment &frag);
    virtual EcceURL getURL() const;
    virtual bool isReadOnly() const;
    virtual bool canSaveInPlace() const;

    // IPropCalculation framework
    static bool canOpen(const EcceURL& url);
    static IPropCalculation *open(const EcceURL& url);
    static string inputMasks();

  private:
    EcceURL p_url;
    //  A PDBx/mmCIF read through MmcifIO: ECCE has no writer for it, and the
    //  structure has no cell for CifIO to write either (#1415).
    bool p_mmcif = false;

    DECLARE_CALCULATION()
};

#endif // CIFCALCULATION_H_
