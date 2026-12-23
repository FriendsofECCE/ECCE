#ifndef LMPDATACALCULATION_H_
#define LMPDATACALCULATION_H_

#include <string>
  using std::string;

#include "AbstractPropCalculation.H"
#include "CalculationFactory.H"

// A LAMMPS data file opened as a structure of beads (#1202); read only.
class LmpDataCalculation : public AbstractPropCalculation
{
  public:
    LmpDataCalculation();
    LmpDataCalculation(const EcceURL& url);

    virtual bool fragment(Fragment *frag);
    virtual bool getFragment(Fragment &frag);
    virtual EcceURL getURL() const;
    virtual bool isReadOnly() const;

    static bool canOpen(const EcceURL& url);
    static IPropCalculation *open(const EcceURL& url);
    static string inputMasks();

  private:
    EcceURL p_url;

    DECLARE_CALCULATION()
};

#endif
