// The Thermodynamics panel's integration error and drift limits are stored
// in the model's own units (kJ/mol, kJ/mol/ps) whatever unit family the
// field shows: 1 kcal/mol typed in the CGS family is 4.184 kJ/mol. Run under
// a display (xvfb-run) with ECCE_HOME at the source tree
// (data/client/config/*.family).
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "wx/wx.h"

#include "tdat/ThermodynamicsModel.H"
#include "wxgui/MDPanelHelper.H"
#include "wxgui/ThermodynamicsPanel.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/ewxUnitHelper.H"

static int failures = 0;

static void expect(const char *what, double got, double want)
{
  bool ok = std::fabs(got - want) <= 1e-3 * std::fmax(1.0, std::fabs(want));
  std::printf("%s %s: got %g, want %g\n", ok ? "ok  " : "FAIL", what, got, want);
  if (!ok) failures++;
}

class Helper : public MDPanelHelper
{
 public:
  void setSaveState(bool) override {}
  void setRunState(ResourceDescriptor::RUNSTATE) override {}
  bool isUnsavedState() override { return false; }
  WxFeedback& getFeedback() override { std::abort(); }
  void notifyChange() override {}
};

static double enter(ThermodynamicsPanel *panel, wxWindowID id,
                    const char *family, const char *text, bool drift,
                    ThermodynamicsModel& model)
{
  ewxTextCtrl *t = (ewxTextCtrl*)panel->FindWindow(id);
  t->getUnitHelper()->setFamily(family);
  t->SetValue(text);
  wxCommandEvent ev(wxEVT_TEXT_ENTER, id);
  if (drift)
    panel->OnTextctrlThermIntegDriftEnter(ev);
  else
    panel->OnTextctrlThermIntegErrorEnter(ev);
  return drift ? model.getDriftMax() : model.getErrorMax();
}

class App : public wxApp
{
 public:
  bool OnInit() override
  {
    wxFrame *f = new wxFrame(NULL, wxID_ANY, "t");
    Helper helper;
    ThermodynamicsModel model;
    ThermodynamicsPanel *panel = new ThermodynamicsPanel(&helper, f);
    panel->setThermodynamicsModel(&model);
    panel->initializeGUI();

    const wxWindowID err = ThermodynamicsPanelGUI::ID_TEXTCTRL_THERM_INTEG_ERROR;
    const wxWindowID drf = ThermodynamicsPanelGUI::ID_TEXTCTRL_THERM_INTEG_DRIFT;
    expect("SI: 2 kJ/mol stored as 2 kJ/mol",
           enter(panel, err, "SI", "2.0", false, model), 2.0);
    expect("CGS: 1 kcal/mol stored as 4.184 kJ/mol",
           enter(panel, err, "CGS", "1.0", false, model), 4.184);
    expect("AU: 0.002 Eh stored as 5.251 kJ/mol",
           enter(panel, err, "AU", "0.002", false, model), 5.25100);
    expect("CGS: 1 kcal/mol/ps drift stored as 4.184 kJ/mol/ps",
           enter(panel, drf, "CGS", "1.0", true, model), 4.184);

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
