// A value handed to a unit field in another family lands in the family the
// field shows: MD Prepare gives its box defaults in Angstrom (CGS) to fields
// whose base family is SI (nm).  Run under a display (xvfb-run) with
// ECCE_HOME at the source tree (data/client/config/*.family).
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "wx/wx.h"

#include "wxgui/ewxTextCtrl.H"
#include "wxgui/ewxUnitHelper.H"

static int failures = 0;

static void expect(const char *what, double got, double want)
{
  bool ok = std::fabs(got - want) <= 1e-6 * std::fmax(1.0, std::fabs(want));
  std::printf("%s %s: got %g, want %g\n", ok ? "ok  " : "FAIL", what, got, want);
  if (!ok) failures++;
}

class App : public wxApp
{
 public:
  bool OnInit() override
  {
    wxFrame *f = new wxFrame(NULL, wxID_ANY, "t");
    ewxTextCtrl *t = new ewxTextCtrl(f);
    ewxUnitHelper *h = new ewxUnitHelper("SI", "Length", NULL);
    t->setUnitHelper(h);

    t->setValueAsDouble(30.0, "CGS");   // a 30 Angstrom box edge, field in nm
    expect("SI field shows 30 A as nm", t->getValueAsDouble(), 3.0);
    expect("SI field base value (nm)", t->getBaseValueAsDouble(), 3.0);

    h->setFamily("CGS");                // field switched to Angstrom
    t->setValueAsDouble(30.0, "CGS");
    expect("CGS field shows 30 A", t->getValueAsDouble(), 30.0);
    expect("CGS field base value (nm)", t->getBaseValueAsDouble(), 3.0);

    h->setFamily("AU");                 // field switched to bohr
    t->setValueAsDouble(1.0, "CGS");
    expect("AU field shows 1 A as bohr", t->getValueAsDouble(), 1.889725989);

    h->setFamily("SI");
    t->setValueAsDouble(2.5, "SI");     // same family: unchanged
    expect("SI value into SI field", t->getValueAsDouble(), 2.5);

    f->Destroy();
    std::printf("%s\n", failures ? "FAILED" : "PASSED");
    std::exit(failures ? 1 : 0);
    return false;
  }
};

wxIMPLEMENT_APP_NO_MAIN(App);

int main(int argc, char **argv)
{
  return wxEntry(argc, argv);
}
