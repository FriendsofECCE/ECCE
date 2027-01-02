#include "util/Spawn.H"
#include "util/VizThumbnail.H"
#include "util/LiveCount.H"
#ifdef _WIN32
#include <algorithm>
#include <windows.h>
#endif
#include <cmath>
#include <cstdint>
#include <fstream>
#include <sstream>
#include <memory>
  using std::flush;
  using std::ofstream;
#include <signal.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#include <wx/combo.h>
#include <wx/tokenzr.h>
#include <wx/statline.h>

#include <wx/wupdlock.h>
#include "util/Ecce.H"
#include "util/BrowserHelp.H"
#include "wxgui/WxHelpViewer.H"
#include "wxgui/StableFrame.H"
#include "util/ErrMsg.H"
#include "util/STLUtil.H"
#include "util/InvalidException.H"
#include "util/ResourceUtils.H"
#include "util/StringConverter.H"
#include "util/TempStorage.H"
#include "util/TypedFile.H"
#include "util/EditEvent.H"

#include "tdat/DockSetup.H"
#include "tdat/Fragment.H"
#include "tdat/LigandSelect.H"
#include "dock/ResidueContacts.H"
#include "tdat/TAtm.H"
#include "tdat/GeomConstraintModel.H"
#include "tdat/GeomConstraintRules.H"
#include "tdat/GeomConstraintPick.H"
#include "tdat/GeomConstraint.H"
#include "tdat/GUIValues.H"

#include "dsm/DeckWriter.H"
#include "dsm/InputMark.H"
#include "dsm/GBSRules.H"
#include "dsm/TGBSConfig.H"
#include "dsm/TGBSGroup.H"
#include "dsm/TGaussianBasisSet.H"
#include "dsm/GBSAssign.H"
#include "dsm/BasisSteps.H"
#include <set>
#include "dsm/EDSIFactory.H"
#include "dsm/TaskJob.H"
#include "dsm/EDSIGaussianBasisSetLibrary.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/ICalculation.H"
#include "dsm/ICalcUtils.H"
#include "dsm/JCode.H"
#include "dsm/OrbitalGuess.H"
#include "dsm/OrcaRIFitting.H"
#include "dsm/ResourceTool.H"
#include "dsm/SolventCarry.H"
#include "dsm/ResourceType.H"
#include "dsm/SummaryIterator.H"
#include "dsm/CodeFactory.H"
#include "dsm/CodeChoice.H"
#include "wxgui/GlobalPrefs.H"

#include "wxgui/ewxThemeColours.H"
#include "wxgui/ThingToggle.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/EcceTool.H"
#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxBoolClientData.H"
#include "wxgui/ewxCheckBox.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxConfig.H"
#include "BasisPanel.H"
#include "wxgui/ewxComboBox.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxNonBoldLabel.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/WxEditSessionMgr.H"
#include <wx/timer.h>
#include "wxgui/WxFeedback.H"
#include "wxgui/WxState.H"

#include "tdat/QmSolventWarning.H"
#include "CalcEdMessages.H"
#include "wxgui/InProcessTools.H"
#include "wxgui/ToolTabs.H"
#include "DetailsPanel.h"
#include "CalcEd.H"
#include "dsm/QstStructures.H"
#include "VerifyReportDialog.H"
#include "PartialCharge.H"
#include "wxgui/ewxProgressDialog.H"
#include "SetupArea.H"
#include "wx/display.h"

static const wxWindowID ID_BUTTON_CALCED_VIEWER = wxNewId();
static const wxWindowID ID_BUTTON_CALCED_TERMINATE = wxNewId();
static const wxWindowID ID_BUTTON_CALCED_DUPLICATE = wxNewId();
static const wxWindowID ID_BUTTON_CALCED_RERUN = wxNewId();

//#define DEBUG

namespace {

//  The stored theory settings (dispersion, grid, convergence, RI, functional)
//  do not depend on the atoms or the deck; only run type values and the
//  orbital guess file refer to the old structure.
GUIValues *storedTheoryValues(ICalculation *calc)
{
  GUIValues *kept = new GUIValues();
  GUIValues *stored = calc->guiparams();
  if (stored) {
    for (GUIValues::const_iterator it = stored->begin();
         it != stored->end(); ++it) {
      if (it->first.compare(0, 10, "ES.Theory.") != 0 ||
          it->first == "ES.Theory.UseSymmetry" ||
          it->first.find("OrbitalGuess") != string::npos) continue;
      kept->set(it->first, new GUIValue(*it->second));
    }
    delete stored;
  }
  return kept;
}

//  The GUIValues key a code's runtype dialog keeps its Raman tick under, ""
//  for a code without one.  The dialogs were written separately and do not
//  agree on the name.
string ramanKey(const string& code)
{
  if (code == "ORCA" || code == "ECCE-QM")
    return "ES.Runtype.Vibration.UseRaman";
  if (code == "Gaussian-16")
    return "ES.Runtype.Vibration.ComputeRaman";
  return "";
}

//  ai.<code>'s own diagnostic is worth showing; the shell session it
//  ran in is not.  RCommand::execout() can leak its prompt/status
//  bookkeeping into the captured output (most reliably on a non-zero
//  exit code it doesn't specifically recognise -- see RCommand.C's
//  CMDSTAT matching), and ESInputController.C appends the reproduction
//  command after it.  Strip all of that before anything reaches a
//  user-visible message.
string cleanGeneratorMessage(const string& raw)
{
  string out;
  size_t pos = 0;
  while (pos <= raw.size()) {
    size_t eol = raw.find('\n', pos);
    string line = raw.substr(pos, eol == string::npos ? string::npos
                                                       : eol - pos);
    pos = (eol == string::npos) ? raw.size() + 1 : eol + 1;

    size_t start = line.find_first_not_of(" \t\r");
    if (start == string::npos) continue;
    line = line.substr(start, line.find_last_not_of(" \t\r") - start + 1);

    if (line == "Input files could not be generated." ||
        line.rfind("CMDSTAT=", 0) == 0 ||
        line.rfind("+go+", 0) == 0 ||
        line.rfind("(command:", 0) == 0)
      continue;

    if (!out.empty()) out += "  ";
    out += line;
  }
  return out;
}

//  The status area has room for one line, not a generator's whole
//  explanation -- take the first sentence (or the first line, if that
//  comes first) and point at Verify for the rest.
string firstSentence(const string& text)
{
  size_t cut = text.find(". ");
  if (cut != string::npos) return text.substr(0, cut + 1);
  return text;
}

}  // namespace


IMPLEMENT_CLASS( CalcEd, CalcEdGUI )

BEGIN_EVENT_TABLE(CalcEd, CalcEdGUI)
  EVT_SOCKET(wxID_THEORY_CHANGE, CalcEd::OnTheoryIPC)
  EVT_SOCKET(wxID_RUNTYPE_CHANGE, CalcEd::OnRuntypeIPC)
END_EVENT_TABLE()

/** Basis set quick pick list.  */
const char* CalcEd::p_BASIS_QUICK_PICKS[] = {
  "6-31G", "6-31++G", "6-31G*", "6-31+G*", "6-31++G**", "-", // len(6)
  "cc-pVDZ", "cc-pVTZ", "aug-cc-pVDZ", "aug-cc-pVTZ", "-", // len(5)
  "def2-svp", "def2-svpd", "def2-tzvp","-", // len(4)
  "DZVP (DFT Orbital)", "DZVP2 (DFT Orbital)", "TZVP (DFT Orbital)" // len(3)
}; // len(18)

// Both the menu and its event range follow the list, so an entry added to it
// can't be left out of one of them (TZVP was, with a hardcoded 17).
#define BASIS_QUICK_COUNT \
    ((int)(sizeof(p_BASIS_QUICK_PICKS) / sizeof(p_BASIS_QUICK_PICKS[0])))


CalcEd::CalcEd( )
  : CalcEdGUI(),
    WxDavAuth(),
    JMSPublisher(CALCED),
    FeedbackSaveHandler(),
    EditListener(),
    p_feedback(NULL),
    p_builderTool(NULL),
    p_basisSetTool(NULL),
    p_codeName(""),
    p_code(NULL),
    p_GUIValues(NULL),
    p_iCalc(NULL),
    p_frag(NULL),
    p_fullFrag(NULL),
    p_basis(NULL),
    p_lastTheory(),
    p_lastRuntype(),
    p_constraintCount(0),
    p_partialCharge(NULL),
    p_ESPCnstrnt(NULL),
    p_context(""),
    p_startUp(false),
    p_handEdited(false),
    p_inputGenFailed(false),
    p_inputGenError(""),
    p_hasInputFile(false),
    p_theoryPid(0),
    p_theoryInFilePath(""),
    p_theoryOutFile(NULL),
    p_theoryInSocket(NULL),
    p_theoryInPort(0),
    p_theoryInFlag(false),
    p_theoryHoldFlag(false),
    p_theoryInitFlag(false),
    p_runtypePid(0),
    p_runtypeInFilePath(""),
    p_runtypeOutFile(NULL),
    p_runtypeInSocket(NULL),
    p_runtypeInPort(0),
    p_runtypeInFlag(false),
    p_runtypeHoldFlag(false),
    p_runtypeInitFlag(false)
{
  LiveCount::add("CalcEd", 1);

}


CalcEd::CalcEd( wxWindow* parent, wxWindowID id, const wxString& caption,
                const wxPoint& pos, const wxSize& size, long style)
  : CalcEdGUI(),
    WxDavAuth(),
    JMSPublisher(CALCED),
    FeedbackSaveHandler(),
    EditListener(),
    p_feedback(NULL),
    p_builderTool(NULL),
    p_basisSetTool(NULL),
    p_codeName(""),
    p_code(NULL),
    p_GUIValues(NULL),
    p_iCalc(NULL),
    p_frag(NULL),
    p_fullFrag(NULL),
    p_basis(NULL),
    p_lastTheory(),
    p_lastRuntype(),
    p_constraintCount(0),
    p_partialCharge(NULL),
    p_ESPCnstrnt(NULL),
    p_context(""),
    p_startUp(false),
    p_handEdited(false),
    p_inputGenFailed(false),
    p_inputGenError(""),
    p_hasInputFile(false),
    p_theoryPid(0),
    p_theoryInFilePath(""),
    p_theoryOutFile(NULL),
    p_theoryInSocket(NULL),
    p_theoryInPort(0),
    p_theoryInFlag(false),
    p_theoryHoldFlag(false),
    p_theoryInitFlag(false),
    p_runtypePid(0),
    p_runtypeInFilePath(""),
    p_runtypeOutFile(NULL),
    p_runtypeInSocket(NULL),
    p_runtypeInPort(0),
    p_runtypeInFlag(false),
    p_runtypeHoldFlag(false),
    p_runtypeInitFlag(false)
{
  LiveCount::add("CalcEd", 1);
  Create(parent, id, caption, pos, size, style);

  restoreSettings();

  //  ECCE_TEST_CALCED=<file>: lines appended to <file> are run as commands
  //  (runTestCommand), each answered on stderr as
  //  "ECCE_TEST_CALCED: <command>: <outcome>".  Inert unless set; for
  //  tests/apps/session_end.py, which drives an editor with no clicks.
  if (const char *cmdPath = getenv("ECCE_TEST_CALCED")) {
    string path = cmdPath;
    auto done = std::make_shared<size_t>(0);
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    timer->Bind(wxEVT_TIMER, [this, path, done](wxTimerEvent&) {
      std::ifstream in(path.c_str());
      string line;
      size_t n = 0;
      while (std::getline(in, line)) {
        if (n++ < *done) continue;
        *done = n;
        if (!line.empty() && line.back() == '\r')   // written on Windows
          line.pop_back();
        runTestCommand(line);
      }
    });
    timer->Start(500);
  }
}


/**
 * One command of the ECCE_TEST_CALCED hook:
 *   state             the stored ES.Theory.UseSymmetry, the box, the theory
 *   guess             the initial-guess line; guessdefault clicks its button
 *   theory <label>    choose a theory as the Theory menu does
 *   box 0|1           untick/tick "Use symmetry" as a click does
 *   opentheory        Theory Details..., closetheory closes it
 *   save              Save, keeping the generator's files (as Shift+Save)
 *   quit              exit without asking
 *   builder           the Builder button (startApp of the Builder)
 *   launcher          the Launch... button's tool request
 *   runtype <label>   choose a run type as the Runtype menu does
 *   detail <key> <v>  set one run type/theory detail, as its dialog sends it
 *   details <prefix>  the details whose key starts with <prefix>
 *   thumbinfo         what the Chemical System box draws (#1421)
 */
void CalcEd::runTestCommand(const string& line)
{
  string outcome;
  if (line.compare(0, 9, "codeshown") == 0) {
    // "codeshown NAME on|off": tick a code as Preferences > Codes does, then
    // rebuild the code bar.
    std::istringstream in(line.substr(9));
    string name, state;
    in >> name >> state;
    CodeChoice::show(name, state == "on");
    createCodeButtons();
    outcome = "ok";
  } else if (line == "codebar") {
    // The code bar: tooltip of each code button, then the hidden button.
    outcome = "ok";
    wxSizerItemList items = p_codeSizer->GetChildren();
    for (wxSizerItemList::compatibility_iterator n = items.GetFirst(); n;
         n = n->GetNext()) {
      wxWindow *w = n->GetData()->GetWindow();
      if (!w) continue;
      if (w->GetName() == "more_codes")
        outcome += " more=" + string(w->GetLabel().ToUTF8());
      else if (wxDynamicCast(w, wxCustomButton))
        outcome += " code=" + string(w->GetToolTipText().ToUTF8());
    }
  } else if (line == "state") {
    GUIValue *v = p_GUIValues ? p_GUIValues->get("ES.Theory.UseSymmetry") : 0;
    wxWindow *box = FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY);
    outcome = "stored=" + (v ? v->getValueAsString() : string("absent")) +
        " box=" + (box && ((ewxCheckBox*)box)->IsChecked() ? "1" : "0") +
        " theory=" + getTheoryCategory().ToStdString() + "/" +
        getTheoryName().ToStdString() +
        " keys=" + StringConverter::toString(
                       p_GUIValues ? (int)p_GUIValues->size() : -1);
  } else if (line.compare(0, 7, "theory ") == 0) {
    ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_CALCED_THEORY);
    if (!choice->SetStringSelection(line.substr(7))) {
      outcome = "no such theory";
    } else {
      wxCommandEvent event(wxEVT_COMMAND_CHOICE_SELECTED,
                           ID_CHOICE_CALCED_THEORY);
      OnChoiceCalcedTheorySelected(event);
      outcome = "ok";
    }
  } else if (line == "box 0" || line == "box 1") {
    ((ewxCheckBox*)FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY))
        ->SetValue(line == "box 1");
    wxCommandEvent event(wxEVT_COMMAND_CHECKBOX_CLICKED,
                         ID_CHECKBOX_CALCED_USE_SYMMETRY);
    OnCheckboxCalcedUseSymmetryClick(event);
    outcome = "ok";
  } else if (line == "guess") {
    TaskJob *job = dynamic_cast<TaskJob*>(p_iCalc);
    outcome = string("shown=") +
        (p_guessColumn->IsShown(p_guessRow) ? "1" : "0") +
        " has=" + (job != 0 && job->hasOrbitalGuess() ? "1" : "0") +
        " text=" + p_guessText->GetLabel().ToStdString();
  } else if (line == "guessdefault") {
    wxCommandEvent event(wxEVT_COMMAND_BUTTON_CLICKED,
                         ID_BUTTON_CALCED_GUESS_DEFAULT);
    OnButtonCalcedGuessDefaultClick(event);
    outcome = "ok";
  } else if (line == "opentheory") {
    startTheoryApp(false);
    outcome = "ok";
  } else if (line == "closetheory") {
    closeTheoryApp(true);
    outcome = "ok";
  } else if (line == "save") {
    p_keptGeneratorDir = "";
    p_testKeepParams = true;
    enableSave();
    doSave();
    p_testKeepParams = false;
    outcome = p_keptGeneratorDir.empty() ? "no input generated"
                                         : "kept " + p_keptGeneratorDir;
  } else if (line == "verify") {
    //  What the Verify button reports: "LEVEL|CHECK|MESSAGE" per finding.
    vector<VerifyFinding> found;
    outcome = verifyInput(&found) ? "" : "not checked";
    for (size_t i = 0; i < found.size(); i++)
      outcome += (i ? " ; " : "") +
          string(found[i].level == VerifyFinding::BAD ? "BAD" :
                 found[i].level == VerifyFinding::UNSURE ? "UNSURE" : "GOOD") +
          "|" + found[i].check + "|" + found[i].message;
  } else if (line == "builder") {
    startApp("Builder", 0, p_context);
    outcome = "requested";
  } else if (line == "launcher") {
    ResourceTool *tool =
        ResourceDescriptor::getResourceDescriptor().getTool(LAUNCHER);
    if (tool) startApp(tool->getName(), 0, p_context);
    outcome = tool ? "requested" : "no Launcher tool";
  } else if (line.compare(0, 7, "detail ") == 0) {
    std::istringstream in(line.substr(7));
    string key, val;
    in >> key >> val;
    GUIValue *v = p_GUIValues ? p_GUIValues->get(key) : 0;
    if (key.empty() || !p_GUIValues) {
      outcome = "no key";
    } else {
      if (!v) {
        GUIValue nv;
        nv.m_key = key;
        nv.m_type = "unknown";
        nv.m_sensitive = true;
        nv.m_write = true;
        p_GUIValues->set(key, v = new GUIValue(nv));
      }
      // A key the dialog wrote while its field was disabled keeps that state,
      // and the deck is generated from the sensitive keys only, so a detail
      // set here would be held and then dropped (#1367).
      v->m_sensitive = true;
      v->m_write = true;
      v->m_pinned = true;
      v->setValue(val);
      if (key.compare(0, 16, "ES.Runtype.Vina.") == 0 ||
          key == "ES.Runtype.Docking.LigandAtoms")
        publishVinaBox();
      if (key.compare(0, 9, "ES.Theory") == 0) theoryMethodChanged();
      enableSave();
      outcome = "ok";
    }
  } else if (line.compare(0, 8, "details ") == 0) {
    const string prefix = line.substr(8);
    if (p_GUIValues)
      for (const auto& kv : *p_GUIValues)
        if (kv.first.compare(0, prefix.size(), prefix) == 0)
          outcome += kv.first + "=" + kv.second->getValueAsString() + " ";
  } else if (line.compare(0, 8, "runtype ") == 0) {
    ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_CALCED_RUNTYPE);
    if (!choice->SetStringSelection(line.substr(8))) {
      outcome = "no such run type";
    } else {
      wxCommandEvent event(wxEVT_COMMAND_CHOICE_SELECTED,
                           ID_CHOICE_CALCED_RUNTYPE);
      OnChoiceCalcedRuntypeSelected(event);
      outcome = "ok";
    }
  } else if (line.compare(0, 6, "setup ") == 0) {
    outcome = std::string(setupCommand(wxString::FromUTF8(line.substr(6).c_str())).utf8_str());
  } else if (line == "watch" || line.compare(0, 6, "watch ") == 0) {
    outcome = watchCommand(line.size() > 6 ? line.substr(6) : "");
  } else if (line == "thumbinfo") {
    outcome = chemSysThumbInfo();
  } else if (line == "quit") {
    cerr << "ECCE_TEST_CALCED: quit: ok" << endl;
    closeTheoryApp(true);
    closeRuntypeApp(true);
    _exit(0);
  } else {
    outcome = "unknown command";
  }
  cerr << "ECCE_TEST_CALCED: " << line << ": " << outcome << endl;
}


CalcEd::~CalcEd( )
{
  LiveCount::add("CalcEd", -1);
  ToolTabs::release(this, false);
  delete p_ESPCnstrnt;
  // In one process a closed tab must free its context (#1136); freeContext
  // also resets the controls, which are going.
  delete p_frag;
  delete p_fullFrag;
  delete p_GUIValues;
  delete p_basis;
  closeTheoryApp(true);
  closeRuntypeApp(true);
  // Other windows of the process (#983) may still use their configs.
  ewxConfig::flushConfigs();
  ewxConfig::closeConfig("wxcalced.ini");
  delete p_msgs;
}


bool CalcEd::Show(bool show)
{
  if (ToolTabs::hosts(this)) {
    if (show) ToolTabs::select(this);
    return true;
  }
  return CalcEdGUI::Show(show);
}


void CalcEd::Raise()
{
  if (ToolTabs::hosts(this)) ToolTabs::select(this);
  else CalcEdGUI::Raise();
}


void CalcEd::SetTitle(const wxString& title)
{
  CalcEdGUI::SetTitle(title);
  ToolTabs::setTitle(this, title);
}


bool CalcEd::Destroy()
{
  ToolTabs::release(this, false);
  return CalcEdGUI::Destroy();
}


// The frame has no sizer while its windows are in a tab's page.
bool CalcEd::Layout()
{
  return ToolTabs::layout(this) || CalcEdGUI::Layout();
}


wxMenuBar *CalcEd::GetMenuBar() const
{
  return ToolTabs::menuBar(this, wxFrame::GetMenuBar());
}


wxWindow *CalcEd::FindWindow(long id) const
{
  wxWindow *page = ToolTabs::client(this);
  return page ? page->FindWindow(id) : wxFrame::FindWindow(id);
}


wxWindow *CalcEd::clientParent()
{
  wxWindow *client = ToolTabs::client(this);
  return client ? client : this;
}


wxSizer *CalcEd::mainSizer() const
{
  return ToolTabs::sizer(this, GetSizer());
}


bool CalcEd::Create( wxWindow* parent, wxWindowID id, const wxString& caption,
                     const wxPoint& pos, const wxSize& size, long style)
{
  if (!CalcEdGUI::Create(parent, id, caption, pos, size, style)) {
    wxFAIL_MSG( wxT("CalcEd creation failed") );
    return false;
  }

  CreateControls();

  //  A charge outside the list (+3 for [Co(NH3)6]3+) is typed, and was
  //  only ever applied by the Enter event -- which the box never sent,
  //  lacking wxTE_PROCESS_ENTER, so the spin choices stayed those of the
  //  neutral molecule.  Enter now works; leaving the box applies it too.
  wxWindow *chargeBox = FindWindow(ID_COMBOBOX_CALCED_CHARGE);
  if (chargeBox) {
    chargeBox->Bind(wxEVT_KILL_FOCUS, [this, chargeBox](wxFocusEvent& ev) {
      int typed;
      const string text = ((wxComboBox*)chargeBox)->GetValue().ToStdString();
      if (p_frag && StringConverter::toInt(text, typed) &&
          typed != p_frag->charge()) {       // only a real change marks it dirty
        wxCommandEvent apply(wxEVT_TEXT_ENTER, ID_COMBOBOX_CALCED_CHARGE);
        apply.SetString(text);
        OnComboboxCalcedChargeSelected(apply);
      }
      ev.Skip();
    });
  }
  //GetSizer()->SetSizeHints(this);
  //GetSizer()->SetMinSize(SYMBOL_CALCEDGUI_SIZE);
  Centre();

  // set desktop icon
  ewxWindowUtils::setToolIcon(this, CALCED);
  EDSIFactory::addAuthEventListener(this);

  return true;
}


void CalcEd::createCodeButtons()
{
  // create bitmap buttons for electronic structure codes
  bool rxnFlag = false;
  if (p_iCalc != (ICalculation*)0) {
    Resource *parent = EDSIFactory::getResource(p_iCalc->getURL().getParent());
    rxnFlag = parent->getApplicationType() ==
                         ResourceDescriptor::AT_REACTION_STUDY;
  }

  // remove any existing code buttons since this is called each time
  // the context is changed
  wxSizerItemList codeChildren = p_codeSizer->GetChildren();
  wxSizerItemList::compatibility_iterator codeNode = codeChildren.GetFirst();
  wxWindow *codeChild;

  while (codeNode) {
    codeChild = codeNode->GetData()->GetWindow();
    p_codeSizer->Detach(codeChild);
    p_codeSizer->Layout();
    (void)codeChild->Destroy();
    codeNode = codeNode->GetNext();
  }

  ResourceDescriptor rd = ResourceDescriptor::getResourceDescriptor();
  ResourceType *rt;
  vector<string> codes = CodeFactory::getFullySupportedCodes();
  wxCustomButton *codeButton;
  wxSize margins(5,5);

  // Code bar groups, each named, separated by a rule; group and order are
  // those of the code's <ListPlace>.
  typedef std::pair<ListPlace, wxCustomButton*> Placed;
  std::vector<Placed> placed;

  for (size_t it = 0; it < codes.size(); it++) {
    // A hidden code gets no button, except the one this calculation is in.
    if (!CodeChoice::shown(codes[it]) && codes[it] != p_codeName) continue;
    rt = rd.getResourceType("virtual_document", "ecceCalculation", codes[it]);
    // Nor does a retired code, which has no "New ..." entry.
    if (rt!=(ResourceType*)0 && rt->getMenuItem().empty() && codes[it] != p_codeName)
      continue;
    if (rt!=(ResourceType*)0 && rt->getFactoryCategory()=="EsCalculation") {
      // add the index into the list of supported codes as a way of
      // retrieving which code button was hit in the callback
      codeButton = new wxCustomButton(clientParent(), ID_BUTTON_CALCED_CODE,
                               ewxBitmap(rt->getIcon(), wxBITMAP_TYPE_XPM),
                               wxDefaultPosition, wxDefaultSize,
                               wxCUSTBUT_BUT_DCLICK_TOG);
      codeButton->SetClientData((void*)it);
      codeButton->SetMargins(margins);
      codeButton->SetToolTip(CodeFactory::displayName(codes[it]));
      placed.push_back(Placed(rt->getListPlace("editor"), codeButton));
    }
  }

  ListPlace::sort(placed, [](const Placed& p) { return p.first; });
  for (size_t k = 0; k < placed.size(); k++) {
    const int group = placed[k].first.rank();
    if (k == 0 || group != placed[k - 1].first.rank()) {
      if (k > 0)
        p_codeSizer->Add(new wxStaticLine(clientParent(), wxID_ANY, wxDefaultPosition,
                         wxSize(-1, 24), wxLI_VERTICAL), 0,
                         wxALIGN_CENTER_VERTICAL|wxLEFT|wxRIGHT, 6);
      const string heading = group < 0 ? "" : ListPlace::groups()[group].second;
      wxStaticText *name = new wxStaticText(clientParent(), wxID_ANY, heading);
      name->SetFont(name->GetFont().Smaller());
      name->SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
      p_codeSizer->Add(name, 0, wxALIGN_CENTER_VERTICAL|wxLEFT|wxRIGHT, 3);
    }
    p_codeSizer->Add(placed[k].second, 0, wxALIGN_CENTER_VERTICAL|wxALL, 3);
  }

  // Hidden codes stay visible as a count that opens Preferences > Codes.
  const int hidden = CodeChoice::hiddenCount();
  if (hidden > 0) {
    wxButton *more = new wxButton(clientParent(), wxID_ANY,
        wxString::FromUTF8(CodeChoice::barLabel(hidden).c_str()));
    more->SetName("more_codes");
    more->SetToolTip(wxString::FromUTF8(CodeChoice::moreTip(hidden).c_str()));
    more->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
      static GlobalPrefs *prefs = 0;
      if (!prefs) prefs = new GlobalPrefs(this);
      prefs->showCodesPage(true);
      prefs->Show(true);
      prefs->Raise();
    });
    p_codeSizer->Add(more, 0, wxALIGN_CENTER_VERTICAL|wxALL, 3);
  }
}

void CalcEd::OnButtonCalcedCodeClick(wxCommandEvent &event)
{
  wxCustomButton *eventButton = (wxCustomButton*)event.GetEventObject();
  unsigned long icode = (uintptr_t)eventButton->GetClientData();

  wxSizerItemList children = p_codeSizer->GetChildren();
  wxSizerItemList::compatibility_iterator node = children.GetFirst();

  wxSizerItem *child;
  wxCustomButton *codeButton;

  // enforce radio button behavior
  //  The code bar also holds the group rules: only buttons take a state.
  while (node) {
    child = node->GetData();
    codeButton = wxDynamicCast(child->GetWindow(), wxCustomButton);
    if (!codeButton) {
      node = node->GetNext();
      continue;
    }
    if (codeButton != eventButton) {
      codeButton->SetValue(false);
    } else {
      codeButton->SetValue(true);
    }
    node = node->GetNext();
  }

  vector<string> codes = CodeFactory::getFullySupportedCodes();
  if (codes[icode] != p_codeName) {
    wxWindowUpdateLocker freeze(clientParent());
    p_startUp = true;
    doSetContext(codes[icode]);
    p_startUp = false;
    refit();
  }
}


void CalcEd::setCurrentCodeButton(const string& currentCode)
{
  vector<string> codes = CodeFactory::getFullySupportedCodes();
  unsigned long icode;
  for (icode=0; icode<codes.size() && codes[icode]!=currentCode; icode++);
  if (icode < codes.size()) {
    wxSizerItemList children = p_codeSizer->GetChildren();
    wxSizerItemList::compatibility_iterator node = children.GetFirst();
    wxSizerItem *child;
    wxCustomButton *codeButton;
    while (node) {
      child = node->GetData();
      codeButton = wxDynamicCast(child->GetWindow(), wxCustomButton);
      if (!codeButton) {
        node = node->GetNext();
        continue;
      }
      if ((uintptr_t)codeButton->GetClientData() == icode) {
        codeButton->SetValue(true);
      } else {
        codeButton->SetValue(false);
      }
      node = node->GetNext();
    }
  }
}

void CalcEd::setContext(const string& url, const string& codeName)
{
  p_revealSettings = true;
  // Make sure it is raised/uniconified for popup dialogs.  Not while it is
  // still hidden: Raise() is gtk_window_present() on GTK, which maps the
  // window at its empty size before the fields are filled.
  if (IsShown() || ToolTabs::hosts(this)) Raise();

  // A calculation with unsaved changes?
  if (p_iCalc && url != p_context && hasUnsavedEdits()) {
    ewxMessageDialog *dialog = new ewxMessageDialog(this,
            "The current calculation has unsaved changes!  Do you "
            "want to save changes before changing context?",
            "Ecce Change Context?", wxYES_NO|wxICON_QUESTION);
    wxWindowID answer = dialog->ShowModal();
    if (answer == wxID_YES) {
      doSave();
    }
  } else if (p_iCalc && url==p_context &&
             (codeName=="" || p_codeName==codeName)) {

    // bail because it's the same calculation
    return;
  }

  // decided to set context...
  // first let's make sure all is ok with the object we were handed
  bool doit = false;
  ICalculation *givenCalc =
          dynamic_cast<ICalculation*>(EDSIFactory::getResource(url));
  try {
    if (givenCalc) {
      doit = givenCalc->isValid();
    } else {
      p_feedback->setMessage("Could not retrieve calculation at "
              + url  + ".", WxFeedback::ERROR);
    }
  } catch (CancelException& ex) {
    p_feedback->setMessage("Cancelled validation during context switch.",
            WxFeedback::INFO);
  } catch (RetryException& ex) {
    ewxMessageDialog *dialog = new ewxMessageDialog(this,
            "The maximum number of authentication attempts has been "
            "exceeded.  Contact your ECCE administrator if you have "
            "forgotten your password.", "Authentication Failure");
    dialog->ShowModal();
  }

  if (doit) {
    // Filling the fields relays the window out several times; show only
    // the result.
    wxWindowUpdateLocker freeze(clientParent());
    freeContext();
    bool msgFlag = p_iCalc != (ICalculation*)0;
    p_iCalc = givenCalc;
    p_startUp = true;
    doSetContext(codeName);
    p_startUp = false;
    refit();

    //  Check whatever input file this calculation already has, so the
    //  lamp means something on a calculation that is merely opened
    //  and not re-saved (#148).  Once per open, not per edit.  It sets
    //  the lamp blank, not green, when there is no input file yet.
    //  It also refreshes p_hasInputFile, so re-run enableLaunch() to
    //  put the Launch button in step with whatever that turned out to
    //  be -- doSetContext() above already ran it once, against
    //  whatever the previous calculation (or nothing) had left there.
    loadInputGenWarnings();
    updateNotes();
    verifyInput();
    enableLaunch();
    //  A code asked for that is not the stored one is the user's choice.
    const JCode *stored = p_iCalc->application();
    p_markedOnOpen =
        p_feedback->getEditStatus() == WxFeedback::MODIFIED &&
        (codeName == "" || (stored && stored->name() == codeName));
    if (msgFlag) {
      p_feedback->setMessage("Calculation context set to " + p_iCalc->getName()
                             + ".", WxFeedback::INFO);
    }
  } else if (p_iCalc != (ICalculation*)0) {
    p_feedback->setMessage("Calculation context was not changed.",
                           WxFeedback::INFO);
  }
}


void CalcEd::doSetContext(const string& codeName)
{
  // make sure detail dialogs are closed
  closeTheoryApp(true);
  closeRuntypeApp(true);

  p_context = p_iCalc->getURL().toString();

  // initialize the feedback area
  p_feedback->clearMessage();
  p_feedback->setContextURL(p_context);
  // The resource is shared with the Builder, whose look for a structure not
  // saved yet leaves a message that is no fault of the calculation.
  if (!p_iCalc->messages().empty() && p_iCalc->hasFragment()) {
    // if the calculation contains messages, something is wrong
    p_feedback->setContextLabel("");
    p_feedback->setMessage(p_iCalc->messages(), WxFeedback::ERROR);
    setEditStatus(WxFeedback::READONLY);
    return;
  }
  p_feedback->setContextLabel(EDSIServerCentral().mapURLtoName(p_context));
  // Its code's pack is not installed (#475): the stand-in .edml has no
  // theories or input generator, so there is nothing to edit.
  if (const JCode *app = p_iCalc->application()) {
    if (!app->missingPack().empty()) {
      p_feedback->setRunState(p_iCalc->getState());
      p_feedback->setMessage(app->missingPackMessage(), WxFeedback::WARNING);
      setEditStatus(WxFeedback::READONLY);
      cerr << "CALCED: read-only, missing pack " << app->missingPack() << endl;
      return;
    }
  }
  p_feedback->setRunState(p_iCalc->getState());
  if (p_feedback->getRunState() > ResourceDescriptor::STATE_READY) {
    setEditStatus(WxFeedback::READONLY);
  }
  enableSave(false);

  // check if they are switching codes
  const JCode* currApp = p_iCalc->application();
  string tmpCode;

  if (codeName=="" ||
      p_feedback->getRunState()>ResourceDescriptor::STATE_READY) {
    tmpCode = currApp->name();
  } else {
    if (currApp != (JCode*)0) {
      if (p_codeName == "") {
        p_codeName = currApp->name();
      }

      if (p_codeName!=codeName && p_iCalc->theory()!=(TTheory*)0) {
        long buttonFlags = wxYES_NO | wxYES_DEFAULT | wxICON_QUESTION;
        ewxMessageDialog dialog(this,
                "This calculation was set up for " + p_codeName +
                ".  Change it to " + codeName + "?",
                "Electronic Structure Editor Code Change", buttonFlags);
        // The callers freeze the editor while it is rebuilt; frozen, the
        // areas the question uncovers are never repainted (black boxes).
        // Release the hold for the question and take it again afterwards.
        int frozen = 0;
        wxWindow *held = clientParent();
        for (; held->IsFrozen(); frozen++) held->Thaw();
        if (frozen) Update();
        wxWindowID answer = dialog.ShowModal();
        while (frozen-- > 0) held->Freeze();
        if (answer == wxID_YES) {
          tmpCode = codeName;
        } else {
          tmpCode = p_codeName;
        }
      } else {
        tmpCode = codeName;
      }
    } else {
      tmpCode = codeName;
    }
  }

  // initialize application code and its visible presence on the frame
  p_code = CodeFactory::lookup(tmpCode.c_str());
  if (!isValidCode(p_code)) {
    return;
  }

  fixBuilderButtonId();

  SetTitle("ECCE " + CodeFactory::displayName(p_code->name()) + " Editor");
  p_detailsBox->SetLabel(CodeFactory::displayName(p_code->name()) + " Settings");

  createCodeButtons();
  setCurrentCodeButton(p_code->name());
  loadTsKeys();

  p_frag = p_iCalc->fragment();
  if (p_frag) {
    p_ESPCnstrnt = new ESPConstraintModel(*p_frag);
    p_fullFrag = new Fragment(*p_frag);
    if (p_frag->needsExpansion()) {
      expandFragment();
    }

    // initialize spin multiplicities list and selection
    populateSpinMultiplicities();
    setSpinMult(p_iCalc->spinMultiplicity(), false);

    // initialize theory/runtype
    setContextTheoryRuntype();
  }

  // initialize basis set
  p_basis = p_iCalc->gbsConfig();

  // initialize GUIValues
  // depends on fragment, basis, code, and runstate

  if (currApp!=(JCode*)0 && p_codeName!="" && p_codeName!=p_code->name()) {
    if (p_iCalc->theory() != (TTheory*)0) {
      string msg = "Overriding code from ";
      msg += p_codeName;
      msg += " to ";
      msg += p_code->name();
      msg += ".  This will reset values on theory and runtype dialogs to "
             "defaults.";
      p_feedback->setMessage(msg, WxFeedback::WARNING);
    }

    //  A code change resets the details dialogs, but a Raman tick is the
    //  user's choice of what to compute, not a code setting: carry it over.
    bool raman = false;
    const string from = ramanKey(currApp->name());
    const string to = ramanKey(p_code->name());
    GUIValues *old = (!from.empty() && !to.empty()) ? p_iCalc->guiparams() : 0;
    if (old != NULL) {
      GUIValue *tick = old->get(from);
      raman = tick != NULL && tick->getValueAsString() == "1";
      delete old;
    }

    p_GUIValues = new GUIValues();
    // The solvent is the user's choice of the system, as in New Calculation
    // in Another Code.
    if (const std::unique_ptr<GUIValues> had{p_iCalc->guiparams()}) {
      const string said = SolventCarry::carry(currApp->name(), *had,
                                              p_code->name(), *p_GUIValues);
      if (!said.empty()) p_feedback->setMessage(said, WxFeedback::INFO);
    }
    if (raman) {
      GUIValue *entry = new GUIValue();
      entry->m_key = to;
      entry->m_type = "toggle_input";
      entry->m_sensitive = true;
      entry->m_write = true;
      p_GUIValues->set(to, entry);
      entry->setValue(1);
    }
    enableSave();
  } else if (!currApp) {
    p_GUIValues = new GUIValues();
    enableSave();
  } else if (isReady() && p_iCalc->isFragmentNew()) {
    // A new calculation has no saved details that could be reset.
    const std::unique_ptr<GUIValues> saved(p_iCalc->guiparams());
    if (saved && saved->containsKeyPrefix("ES.Runtype"))
      p_feedback->setMessage("The structure has changed since the input file "
              "was written.  The runtype details, which can number atoms (scan "
              "coordinates, frozen atoms), are back at their defaults; the "
              "theory details are kept.  Check the geometry constraints and "
              "fragment definitions in the Builder: they number atoms too.",
              WxFeedback::WARNING);
    p_GUIValues = storedTheoryValues(p_iCalc);
    enableSave();
  } else if (isReady() && !p_iCalc->isInputFileNew()) {
    // this can be either a new basis set or the input file was deleted
    // check for which case before issuing message
    if (p_iCalc->getDataFileNames(JCode::INPUT).size() > 0) {
      p_feedback->setMessage("Basis set has changed since the "
              "Electronic Structure Editor was last up.", WxFeedback::WARNING);
    } else if (p_iCalc->getState() > ResourceDescriptor::STATE_CREATED) {
      // Not for a new calculation: one of a code without a basis set
      // (MOPAC) is ready before any input was made, nothing is missing.
      p_feedback->setMessage("Input file does not exist.  Hit save to "
              "generate input file.", WxFeedback::WARNING);
    }
    p_GUIValues = p_iCalc->guiparams();
    enableSave();

    // uncomment the next line to actually generate the input file 
    // also remove the feedback message above about hitting save
    //doSave();
  } else if (isReady() &&
             p_iCalc->getState()==ResourceDescriptor::STATE_CREATED) {
    // this covers the case of "duplicate setup with last geometry" and a
    // copy made from a scan point (#1457): the theory is the user's choice.
    p_feedback->setMessage("Existing input file is inconsistent.  Hit save to "
            "generate new input file.", WxFeedback::WARNING);
    p_GUIValues = storedTheoryValues(p_iCalc);
    enableSave();
  } else {
    p_GUIValues = p_iCalc->guiparams();
  }

  //  Docking Box Around Selection stores the box with the calculation and
  //  puts the job back to CREATED, so opening the editor to save it took one
  //  of the branches above that start from empty or theory-only values: the
  //  box the user had just placed was back at its defaults before it could be
  //  written (#1410).  The box and the ligand describe the structure, not the
  //  deck, so they are carried over whichever branch ran -- and they replace
  //  what that branch holds, which is the run's old deck or a default: the
  //  stored box is the later of the two, placed after the run (#1471).
  if (p_code != NULL && p_code->name() == "Vina" && p_GUIValues != NULL) {
    GUIValues *stored = p_iCalc->guiparams();
    if (stored != NULL) {
      for (GUIValues::const_iterator it = stored->begin();
           it != stored->end(); ++it)
        if (it->first.compare(0, 19, "ES.Runtype.Vina.Box") == 0 ||
            it->first == "ES.Runtype.Docking.LigandAtoms")
          p_GUIValues->set(it->first, new GUIValue(*it->second));
      delete stored;
    }
  }

  // The stored deck may have been generated from the unconverted number,
  // and Launch reuses a deck unless the calc is modified -- so mark it.
  if (p_GUIValues->convertedLegacyUnits() &&
      p_feedback->getEditStatus() != WxFeedback::READONLY) {
    p_feedback->setMessage("The memory setting was saved in an older unit "
            "and has been converted to gigabytes.  Check it in Theory "
            "Details, then save to regenerate the input file.",
            WxFeedback::WARNING);
    enableSave();
  }

  p_codeName = p_code->name();

  updateAllFields();

  // Initialize each dialog separately: a saved calc may hold theory values
  // but no run type values (or vice versa), so one dialog's defaults can
  // still be missing while the other has data.
  //  A dialog not started because its values are already saved counts as
  //  initialized; otherwise the script's "ready" waits for it forever.
  if (isDetailsReady()) {
    if (!hasDetailsValues("ES.Theory")) startTheoryApp(true);
    else p_theoryInitFlag = true;
    if (!hasDetailsValues("ES.Runtype")) startRuntypeApp(true);
    else p_runtypeInitFlag = true;
  }

  // GDB 2/19/13  Fix for dialog states getting cleared between app invocations
  // Always restore the underlying model regardless of whether dialog is invoked
  refreshConstraintCount();
  p_noSymKnown = false;   // the constraints are only known from here
  applyNoSymmetryRule();
  showGeomEditor();

  updateESPModel();
  p_partialCharge = new PartialCharge(this);

  static bool scriptStarted = false;
  if (!scriptStarted && getenv("ECCE_CALCED_SCRIPT")) {
    scriptStarted = true;
    runCalcEdScript(getenv("ECCE_CALCED_SCRIPT"));
  }
}


/**
 * Set the main window runtype/theory choices to the current calculation
 * values.
 */
void CalcEd::setContextTheoryRuntype()
{
  // initialize theories list and selection
  restrictTheoriesBySpin();
  TTheory *theory(p_iCalc->theory());
  if (!setTheory(theory, false)) {
    enableSave();
  }
  delete theory;
  // initialize runtypes list and selection
  populateRuntypes();           
  if (!setRuntype(p_iCalc->runtype())) {
    enableSave();
  }

  makeRuntypeNoSphericalConsistent();
}


void CalcEd::freeContext()
{
  p_inputGenFailed = false;
  p_inputGenError = "";
  p_inputGenWarnings.clear();
  p_inputFacts.clear();
  p_inputHints.clear();

  if (p_frag) {
    delete p_frag;
    p_frag = 0;
  }

  if (p_fullFrag) {
    delete p_fullFrag;
    p_fullFrag = 0;
  }
  p_lostGroupTold = false;

  if (p_GUIValues) {
    delete p_GUIValues;
    p_GUIValues = 0;
  }

  if (p_basis) {
    delete p_basis;
    p_basis = 0;
  }

  if (p_ESPCnstrnt) {
    delete p_ESPCnstrnt;
    p_ESPCnstrnt = 0;
  }


  if (p_partialCharge) {
    delete p_partialCharge;
    p_partialCharge = 0;
  } 

  p_code = 0;
  p_context = "";
  p_iCalc = 0;
 
  // clear the feedback area
  p_feedback->clearMessage();
  p_feedback->setContextURL("");
  p_feedback->setContextLabel("");
  p_feedback->setRunState(ResourceDescriptor::STATE_CREATED);
  setEditStatus(WxFeedback::EDIT);
  enableSave(false);

  populateSpinMultiplicities();
  populateTheories();
  populateRuntypes();

  updateAllFields();
}


string CalcEd::getContext() const
{
  return p_context;
}


void CalcEd::setEditStatus(WxFeedback::EditStatus status)
{
  p_markedOnOpen = false;
  p_feedback->setEditStatus(status);
  if (p_setupArea) p_setupArea->statusChanged();
}


//  MODIFIED also means "the input file has to be made (again)", which the
//  opening of a new or duplicated calculation sets by itself so that Save
//  and Launch write it.  Closing loses nothing then: the next opening marks
//  it again, so there is nothing to ask about (#1291).
bool CalcEd::hasUnsavedEdits() const
{
  return p_feedback->getEditStatus() == WxFeedback::MODIFIED &&
         !p_markedOnOpen;
}


//  The details' default values arrive after the opening: Save is enabled for
//  them, but they are no edit unless the user made one before.
void CalcEd::enableSaveForDefaults()
{
  const bool edited = hasUnsavedEdits();
  enableSave();
  p_markedOnOpen = !edited;
}


void CalcEd::makeSetupArea(wxWindow *area)
{
  SetupArea *sa = new SetupArea(area, this);
  area->GetSizer()->Add(sa, 1, wxEXPAND);
  area->Layout();
  p_setupArea = sa;
  // Editor beside a usable area needs about 1100 px: widen a narrower
  // window, within the display's work area.
  CallAfter([this, area]() {
    if (!p_setupArea) return;
    wxTopLevelWindow *top = wxDynamicCast(wxGetTopLevelParent(area),
                                          wxTopLevelWindow);
    if (!top || top->IsMaximized()) return;
    int d = wxDisplay::GetFromWindow(top);
    wxRect work = wxDisplay(d == wxNOT_FOUND ? 0 : d).GetClientArea();
    wxRect r = top->GetRect();
    if (r.width >= 1100) return;
    r.width = std::min(1100, work.width);
    r.x = std::max(work.x, std::min(r.x, work.GetRight() + 1 - r.width));
    top->SetSize(r);
  });
  sa->Bind(wxEVT_DESTROY, [this, sa](wxWindowDestroyEvent& ev) {
    if (ev.GetEventObject() == sa && p_setupArea == sa) p_setupArea = 0;
    ev.Skip();
  });
}


bool CalcEd::previewDeck(string& deck, string& error)
{
  if (!p_iCalc || !isReady()) return false;
  // DeckWriter runs the stored code's generator; until Save stores a new
  // code it would be fed the new code's theory and fail.
  const JCode *stored = p_iCalc->application();
  if (p_code && (!stored || stored->name() != p_code->name())) {
    error = "the code becomes " + p_code->name() + " when Save writes "
            "the input";
    return false;
  }
  DeckWriter::Options opt;
  opt.useExpCoeff = getUseExpCoeff();
  opt.openShells = getOpenShells();
  opt.dryRun = true;
  opt.gui = p_GUIValues;
  opt.category = getTheoryCategory().ToStdString();
  opt.theory = getTheoryName().ToStdString();
  opt.runtype = getRuntypeName().ToStdString();
  opt.spin = (int)getSpinMult();
  // A new calculation shows a basis set that Save has yet to store.
  std::unique_ptr<TGBSConfig> basis(p_basis ? new TGBSConfig(*p_basis) : 0);
  if (basis) GBSRules::enforceCodeCoordSys(basis.get(), p_code);
  opt.basis = basis.get();
  DeckWriter::Result r = DeckWriter::generate(p_iCalc, opt);
  deck = r.deck;
  error = r.ok ? "" : cleanGeneratorMessage(r.message);
  return r.ok;
}


void CalcEd::detailsInput(bool theory, const char *line)
{
  if (theory) processTheoryInput(line);
  else processRuntypeInput(line);
}


namespace {
string fnvOf(const string& text)
{
  uint64_t h = 1469598103934665603ULL;
  for (unsigned char c : text) { h ^= c; h *= 1099511628211ULL; }
  char buf[48];
  snprintf(buf, sizeof buf, "%zu:%016llx", text.size(), (unsigned long long)h);
  return buf;
}
}


//  Leaf controls of the editor's column that are shown and overlap another
//  ("overlaps=N" plus the first pair's classes and labels).  Static boxes are
//  siblings of what they frame and so are left out.
static wxString columnOverlaps(wxWindow *root)
{
  std::vector<wxWindow*> leaves, todo{root};
  while (!todo.empty()) {
    wxWindow *w = todo.back();
    todo.pop_back();
    for (wxWindow *c : w->GetChildren()) {
      if (!c->IsShown()) continue;
      if (c->GetChildren().empty() && !wxDynamicCast(c, wxStaticBox) &&
          !wxDynamicCast(c, wxStaticLine) && !wxDynamicCast(c, wxStatusBar))
        leaves.push_back(c);
      else todo.push_back(c);
    }
  }
  int n = 0;
  wxString first;
  for (size_t i = 0; i < leaves.size(); i++)
    for (size_t j = i + 1; j < leaves.size(); j++) {
      wxRect a(leaves[i]->GetScreenPosition(), leaves[i]->GetSize());
      wxRect b(leaves[j]->GetScreenPosition(), leaves[j]->GetSize());
      if (a.width < 2 || a.height < 2 || b.width < 2 || b.height < 2) continue;
      if (!a.Intersects(b)) continue;
      if (!n++)
        first = wxString::Format(" overlap_first=\"%s|%s\"",
            wxString(leaves[i]->GetLabel()).Left(30),
            wxString(leaves[j]->GetLabel()).Left(30));
    }
  // The code bar's "+N hidden" button: absent when no code is hidden.
  wxString more = "none";
  for (wxWindow *w : leaves)
    if (w->GetName() == "more_codes") more = w->GetLabel();
  return wxString::Format(" overlaps=%d", n) + first + " more=\"" + more + "\"";
}


std::string CalcEd::watchCommand(const std::string& arg)
{
  const struct { const char *name; wxWindowID id; } ctl[] = {
    {"theory", ID_CHOICE_CALCED_THEORY},
    {"runtype", ID_CHOICE_CALCED_RUNTYPE},
    {"theory-details", ID_BUTTON_CALCED_THEORY},
    {"runtype-details", ID_BUTTON_CALCED_RUNTYPE}};
  if (arg == "start") {
    p_watchLast.clear();
    p_watchOff.clear();
    p_watchOn.clear();
    p_watchNotes.clear();
    if (!p_watchTimer) {
      p_watchTimer = ewxWindowTimer(this);
      p_watchTimer->Bind(wxEVT_TIMER, [this, ctl](wxTimerEvent&) {
        for (auto& c : ctl) {
          wxWindow *x = FindWindow(c.id);
          int on = x && x->IsEnabled();
          auto it = p_watchLast.find(c.name);
          if (it == p_watchLast.end()) p_watchLast[c.name] = on;
          else if (it->second != on) {
            (on ? p_watchOn : p_watchOff)[c.name]++;
            it->second = on;
          }
        }
        std::string n = p_setupArea ?
            std::string(p_setupArea->note().utf8_str()) : "";
        if (p_watchNotes.empty() || p_watchNotes.back() != n)
          p_watchNotes.push_back(n);
      });
    }
    p_watchTimer->Start(10);
    return "ok";
  }
  std::string outcome = "ok";
  for (auto& c : ctl)
    outcome += std::string(" ") + c.name + "=off" +
        std::to_string(p_watchOff[c.name]) + "/on" +
        std::to_string(p_watchOn[c.name]);
  outcome += " notes=" + std::to_string(p_watchNotes.size());
  for (const std::string& n : p_watchNotes)
    outcome += " |" + n.substr(0, 70);
  for (char& c : outcome) if (c == '\n') c = ' ';
  return outcome;
}


//  setup [info] | text | theory | runtype | basis [filter T|pick N|all|assign N [@ E,E]|ecp [N] [@ E,E]|fit N [@ E,E]] | input | fold | unfold | save | preview
wxString CalcEd::setupCommand(const wxString& arg)
{
  if (!p_setupArea && (arg == "basis" || arg.StartsWith("basis ")))
    return basisFrameCommand(arg.Mid(5).Trim(false));
  if (!p_setupArea) return "no set-up area";
  if (arg == "theory" || arg == "runtype") {
    wxWindow *b = FindWindow(arg == "theory" ? ID_BUTTON_CALCED_THEORY
                                             : ID_BUTTON_CALCED_RUNTYPE);
    if (!b || !b->IsEnabled()) return "button off";
    wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
    ev.SetEventObject(b);
    b->GetEventHandler()->ProcessEvent(ev);
  } else if (arg.StartsWith("set ")) {
    wxString rest = arg.Mid(4), value = rest.AfterFirst(' ');
    if (!p_setupArea->setValue(string(rest.BeforeFirst(' ').utf8_str()),
                               string(value.utf8_str())))
      return "no such field";
  } else if (arg == "fits") {
    return wxString::FromUTF8(p_setupArea->clippedControls().c_str());
  } else if (arg.StartsWith("find ")) {
    return wxString::Format("found=%d", (int)(p_setupArea->previewShown()
        .find(string(arg.Mid(5).utf8_str())) != string::npos));
  } else if (arg == "basis" || arg.StartsWith("basis ")) {
    p_setupArea->showBasis();
    const wxString answer = basisCommand(p_setupArea->basisPanel(),
                                         arg.Mid(5).Trim(false));
    if (!answer.empty()) return answer;
  } else if (arg.StartsWith("launch get ")) {
    return wxString::FromUTF8(
        p_setupArea->launchGet(string(arg.Mid(11).utf8_str())).c_str());
  } else if (arg == "launch notify machreg" ||
             arg.StartsWith("launch notify state ")) {
    // Broker notices the embedded Launcher panel must follow, sent as if
    // another tool had published them.
    JMSMessage *msg = newMessage();
    if (arg.EndsWith("machreg")) {
      publish("ecce_machreg_changed", *msg);
    } else {
      msg->addProperty("url", p_iCalc->getURL().toString());
      msg->addProperty("state", string(arg.Mid(20).utf8_str()));
      publish("ecce_url_state", *msg);
    }
    delete msg;
    return "sent";
  } else if (arg == "launch button") {
    // The editor's own Launch button, as a click would run it.
    wxCommandEvent click(wxEVT_BUTTON, 0);
    OnButtonCalcedLaunchClick(click);
  } else if (arg == "launch" || arg == "launch info" || arg == "launch go") {
    if (arg != "launch info" && p_iCalc &&
        p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED)
      return "already launched";
    if (arg == "launch") doSave();
    if (!p_setupArea->showLaunch()) return "no Launcher panel";
    if (arg == "launch go" && !p_setupArea->launchGo())
      return "Launch is off";
  } else if (arg.StartsWith("width ")) {
    long width = 0;
    arg.Mid(6).ToLong(&width);
    wxWindow *top = wxGetTopLevelParent(p_setupArea);
    if (width > 200 && top) {
      top->SetMinSize(wxSize(200, 200));
      top->SetSize(wxSize(width, top->GetSize().y));
      top->Layout();
    }
  } else if (arg == "results" || arg == "results viewer" ||
             arg == "results output") {
    // The Results box and the editor's own Launch... button.
    const bool shown = p_resultsRow && p_guessColumn->IsShown(p_resultsRow);
    wxWindow *launch = FindWindow(ID_BUTTON_CALCED_LAUNCH);
    wxString out = wxString("results=") + (shown ? "shown" : "hidden");
    if (p_iCalc)
      out += wxString(" state=") + WxState::getName(p_iCalc->getState());
    out += wxString(" editlaunch=") +
        (launch && launch->IsEnabled() ? "enabled" : "disabled");
    if (shown)
      out += p_terminateBtn->IsShown() ? " actions=terminate"
                                       : " actions=duplicate,rerun";
    if (shown && arg == "results viewer") {
      wxWindow *b = FindWindow(ID_BUTTON_CALCED_VIEWER);
      wxCommandEvent ev(wxEVT_BUTTON, b->GetId());
      ev.SetEventObject(b);
      b->GetEventHandler()->ProcessEvent(ev);
      out += " pressed";
    }
    if (arg == "results output") {
      p_setupArea->showOutput();
      out += " output";
    }
    return out;
  } else if (arg == "output" || arg == "output editor") {
    if (!p_setupArea) return "no Set-up area";
    if (arg == "output") p_setupArea->showOutput();
    else p_setupArea->openInEditor();
    return arg == "output" ? "output" : "opened";
  } else if (arg == "duplicate" || arg == "duplicate geometry" ||
             arg == "duplicate orbitals") {
    return resultsAction(arg == "duplicate" ? "duplicate"
                         : arg == "duplicate geometry" ? "duplicate-last"
                                                       : "duplicate-orbitals", "yes");
  } else if (arg == "rerun" || arg == "rerun yes" || arg == "rerun cancel") {
    return resultsAction("rerun", arg == "rerun cancel" ? "cancel" : "yes");
  } else if (arg == "terminate" || arg == "terminate yes" ||
             arg == "terminate cancel") {
    return resultsAction("terminate", arg == "terminate cancel" ? "cancel" : "yes");
  } else if (arg == "input") {
    p_setupArea->showInput();
  } else if (arg == "fold" || arg == "unfold") {
    p_setupArea->fold(arg == "fold");
  } else if (arg == "save") {
    enableSave();
    doSave();
  } else if (arg == "regenerate") {
    // Regenerate Input File past its confirmation
    return regenerateConfirmed() ? wxString("generated")
        : "failed: " + wxString::FromUTF8(p_inputGenError.c_str());
  } else if (arg == "preview") {
    if (p_setupArea->current() != SetupArea::INPUT) return "not the input";
    return "shown=" + wxString(fnvOf(p_setupArea->previewShown())) +
           " file=" + wxString(fnvOf(p_setupArea->previewText()));
  } else if (arg == "text") {
    // the note and the preview as shown, on one line
    wxString t = p_setupArea->note() + " || " +
                 wxString::FromUTF8(p_setupArea->previewShown().c_str());
    t.Replace("\n", "|");
    return t;
  } else if (!arg.empty() && arg != "info") {
    return "unknown: " + arg;
  }
  wxWindow *col = ToolTabs::client(this);
  wxWindow *charge = FindWindow(ID_COMBOBOX_CALCED_CHARGE);
  wxString chargeSpin = wxString(" chargespin=") +
      (charge && charge->IsShown() ? "shown" : "hidden");
  wxWindow *sym = FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY);
  chargeSpin += wxString(" symmetry=") + (sym && sym->IsShown() ? "shown" : "hidden");
  return p_setupArea->describe() + chargeSpin +
         (col ? columnOverlaps(col) : wxString());
}


Fragment *CalcEd::getFrag() const
{
  return p_frag;
}


WxFeedback *CalcEd::getFeedback()
{
  return p_feedback;
}


ESPConstraintModel *CalcEd::getESPConstraintModel()
{
  return p_ESPCnstrnt;
}


void CalcEd::processSave()
{
  doSave();
}


void CalcEd::processEditCompletion(const EditEvent& ee)
{
  ifstream ifs(ee.filename.c_str());

  string infile;
  TypedFile tinfile;
  p_iCalc->getDataFile(JCode::PRIMARY_INPUT, tinfile);
  infile = tinfile.name();
    
  if (!p_iCalc->putInputFile(infile, &ifs))
    p_feedback->setMessage("Input file could not be copied back to DAV",
                           WxFeedback::ERROR);
  else {
    // The file on disk is now a hand edit, not something generateInput()
    // wrote -- regenerateIfStructureChanged() must ask before replacing
    // it, rather than silently regenerating over it.
    p_handEdited = true;

    // A hand edit is the user's call: it replaces whatever the last
    // generateInput() attempt did or didn't produce, so a stale
    // "generator refused these settings" no longer describes the file
    // that is now on disk.
    p_inputGenFailed = false;
    p_inputGenWarnings.clear();
    p_inputFacts.clear();
    p_inputHints.clear();
    storeInputGenWarnings();
  }
  ifs.close();

  //  A hand edit is the ONE case where the deck can become broken
  //  without ECCE having written it, so it is the case the checker
  //  most needs to see -- and it was the one case that never reached
  //  it (#148, reported live 2026-09-25: "I corrupted a file and it
  //  doesn't trigger the check").  Nothing here regenerates the
  //  input, so the user's own edit is what gets checked.
  vector<VerifyFinding> findings;
  if (verifyInput(&findings) &&
      InputVerifier::worst(findings) == VerifyFinding::BAD) {
    //  Say so here rather than only colouring the lamp.  The user has
    //  just typed into this file and is still looking at the editor;
    //  a silent lamp two panels away is not where their attention is.
    p_feedback->setMessage("Your edit leaves a problem in the input "
                           "file: " + VerifyReportDialog::summary(findings) +
                           ". Click Verify to see where.",
                           WxFeedback::WARNING);
  }
}


/**
 * The user clicked on one of the EcceTools (Builder, Basis, Launcher).
 */
void CalcEd::OnToolClick(wxCommandEvent &event)
{
  // The basis button shows the basis panel in the Set-up tab.
  ResourceTool *basis =
      ResourceDescriptor::getResourceDescriptor().getTool(BASISTOOL);
  if (basis && event.GetId() == basis->getId()) {
    showBasisPanel();
    return;
  }
  // ... and the Launch... button shows the Launcher's panel.
  ResourceTool *launcher =
      ResourceDescriptor::getResourceDescriptor().getTool(LAUNCHER);
  if (p_setupArea && launcher && event.GetId() == launcher->getId()) {
    doSave();
    if (p_setupArea->showLaunch())
      return;
  }
  doSave();
  startApp(event.GetId(), 0, p_context);
}


void CalcEd::showLaunchPanel()
{
  if (p_iCalc && p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED)
    return;   // the Launch panel is offered once
  doSave();
  if (p_setupArea && p_setupArea->showLaunch()) return;
  ResourceTool *launcher =
      ResourceDescriptor::getResourceDescriptor().getTool(LAUNCHER);
  if (launcher) startApp(launcher->getId(), 0, p_context);
}


bool CalcEd::showBasisPanel()
{
  if (!p_setupArea) return showBasisFrame();
  p_setupArea->showBasis();
  return true;
}


bool CalcEd::showBasisFrame()
{
  if (!p_iCalc) return false;
  if (!p_basisFrame) {
    p_basisFrame = new StableFrame(this, wxID_ANY, wxString::FromUTF8(
        ("Basis Set: " + p_iCalc->getName()).c_str()), wxDefaultPosition,
        wxSize(560, 640));
    p_basisFramePanel = new BasisPanel(p_basisFrame, this);
    wxBoxSizer *sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(p_basisFramePanel, 1, wxEXPAND);
    p_basisFrame->SetSizer(sizer);
    ewxConfig *config = ewxConfig::getConfig("wxcalcedbasis.ini");
    ewxWindowUtils::restoreWindowSettings(p_basisFrame, config, true);
    // Closing hides it: the panel keeps its filter and picks, and goes
    // with the editor.
    p_basisFrame->Bind(wxEVT_CLOSE_WINDOW, [this](wxCloseEvent& e) {
      ewxConfig *c = ewxConfig::getConfig("wxcalcedbasis.ini");
      ewxWindowUtils::saveWindowSettings(p_basisFrame, c, true);
      c->Flush();
      if (e.CanVeto()) { p_basisFrame->Hide(); e.Veto(); }
      else { p_basisFrame = nullptr; p_basisFramePanel = nullptr; e.Skip(); }
    });
  }
  p_basisFrame->Show();
  p_basisFrame->Raise();
  return true;
}


// The test hooks of "setup basis ..."; an empty answer means done.
wxString CalcEd::basisCommand(BasisPanel *bp, const wxString& rest)
{
  if (!bp) return "no basis panel";
  string val(rest.AfterFirst(' ').utf8_str());
  if (rest.StartsWith("filter")) bp->setFilter(val);
  else if (rest.StartsWith("pick")) {
    if (!bp->pick(val)) return "no such basis set";
  } else if (rest == "all") {
    if (!bp->useForAll()) return "not possible";
  } else if (rest.StartsWith("atoms")) {
    // basis atoms H1,H2: the next assignment goes to these atoms
    bp->setAtoms(val);
  } else if (rest.StartsWith("tight") || rest.StartsWith("diffuse")) {
    // basis tight|diffuse EL SHELL COUNT
    wxStringTokenizer tok(rest.AfterFirst(' '), " ");
    string el = tok.HasMoreTokens() ? string(tok.GetNextToken().utf8_str()) : "";
    long shell = -1, count = -1;
    if (tok.HasMoreTokens()) tok.GetNextToken().ToLong(&shell);
    if (tok.HasMoreTokens()) tok.GetNextToken().ToLong(&count);
    if (el.empty() || shell < 0 || count < 0)
      return "usage: basis tight|diffuse EL SHELL COUNT";
    if (!bp->appendFunctions(rest.StartsWith("tight"), el, shell, count))
      return "not possible";
  } else if (rest.StartsWith("contractions")) {
    // basis contractions EL [ROW uncontract|delete|keep]
    static const char *usage =
        "usage: basis contractions EL [ROW uncontract|delete|keep]";
    wxStringTokenizer tok(rest.AfterFirst(' '), " ");
    string el = tok.HasMoreTokens() ? string(tok.GetNextToken().utf8_str()) : "";
    long row = -1;
    string action;
    if (tok.HasMoreTokens() && !tok.GetNextToken().ToLong(&row)) return usage;
    if (tok.HasMoreTokens()) action = string(tok.GetNextToken().utf8_str());
    if (el.empty() || (row >= 0) != !action.empty()) return usage;
    string out;
    bp->setContraction(el, row, action, out);
    return wxString::FromUTF8(out.c_str());
  } else if (rest == "clear") {
    if (!bp->clearAll()) return "nothing to clear";
  } else if (rest.StartsWith("remove")) {
    // basis remove ecp|fit|aug [T,T]; T is an element or an atom name
    wxStringTokenizer tok(rest.AfterFirst(' '), " ");
    wxString k = tok.HasMoreTokens() ? tok.GetNextToken() : wxString();
    int kind = k == "ecp" ? 1 : k == "fit" ? 2 : k == "aug" ? 3 : 0;
    if (!kind) return "usage: basis remove ecp|fit|aug [T,T]";
    vector<string> list;
    wxStringTokenizer names(tok.HasMoreTokens() ? tok.GetNextToken()
                                                : wxString(), ",");
    while (names.HasMoreTokens())
      list.push_back(string(names.GetNextToken().utf8_str()));
    if (!bp->removeKind((BasisPanel::Kind)kind, list)) return "nothing to remove";
  } else if (rest == "about") {
    // One line: the text's line ends are shown as '|'.
    string text = bp->aboutText();
    if (text.empty()) return "no description";
    for (char& c : text) if (c == '\n') c = '|';
    return "about=" + wxString::FromUTF8(text.c_str());
  } else if (rest.StartsWith("plot ")) {
    // basis plot EL SET [; SET2] [; s|p|d|...] [; R] [; together]
    wxString args = rest.AfterFirst(' ').Trim(false);
    const string el(args.BeforeFirst(' ').utf8_str());
    vector<string> sets, options;
    wxStringTokenizer parts(args.AfterFirst(' '), ";");
    while (parts.HasMoreTokens()) {
      const wxString one = parts.GetNextToken().Trim().Trim(false);
      const bool option = one == "R" || one == "together" ||
          (one.length() == 1 && wxString("spdfghik").Contains(one));
      if (!one.empty()) (option ? options : sets).push_back(string(one.utf8_str()));
    }
    if (el.empty() || sets.empty() || sets.size() > 2)
      return "usage: basis plot EL SET [; SET2] [; s|p|d|f] [; R] [; together]; SET can be current";
    const string text = bp->plotFunctions(el, sets[0],
        sets.size() > 1 ? sets[1] : string(), options);
    return wxString::FromUTF8(
        ((text.compare(0, 3, "no ") == 0 ? "" : "plot=") + text).c_str());
  } else if (rest == "coefficients") {
    // One line: the text's line ends are shown as '|'.
    string text = bp->coefficients();
    if (text.empty()) return "no basis set";
    for (char& c : text) if (c == '\n') c = '|';
    return "coefficients=" + wxString::FromUTF8(text.c_str());
  } else if (rest.StartsWith("assign") || rest.StartsWith("ecp") ||
             rest.StartsWith("fit") || rest.StartsWith("aug")) {
    // basis assign|ecp|fit|aug NAME [@ T,T] [; NAME [@ T,T]]...; T is an
    // element or an atom name; "ecp" alone adds the offer.  All the
    // steps are applied together.
    int kind = rest.StartsWith("assign") ? 0 : rest.StartsWith("ecp") ? 1
             : rest.StartsWith("fit") ? 2 : 3;
    wxString all = rest.AfterFirst(' ').Trim().Trim(false);
    vector<std::pair<string, vector<string> > > steps;
    wxStringTokenizer parts(all, ";", wxTOKEN_RET_EMPTY_ALL);
    while (parts.HasMoreTokens()) {
      wxString names = parts.GetNextToken().Trim().Trim(false);
      wxString els;
      int at = names.Find(" @ ");
      if (at != wxNOT_FOUND) {
        els = names.Mid(at + 3);
        names = names.Left(at);
      } else if (names.StartsWith("@ ")) {
        els = names.Mid(2);
        names.clear();
      }
      vector<string> list;
      wxStringTokenizer tok(els, ", ");
      while (tok.HasMoreTokens())
        list.push_back(string(tok.GetNextToken().utf8_str()));
      steps.push_back(make_pair(string(names.Trim().utf8_str()), list));
    }
    // The tokenizer gives no token at all for an empty string ("ecp"
    // alone), so steps[0] below would read past the end.
    if (steps.empty()) steps.push_back(make_pair(string(), vector<string>()));
    if (steps.size() > 1) {
      if (!bp->assignMany((BasisPanel::Kind)kind, steps)) return "no such basis set";
    } else {
      const string& name = steps[0].first;
      if (name.empty() && kind == BasisPanel::ECP) {
        if (!bp->acceptEcp()) return "no ECP offered";
      } else if (!bp->assignNamed(name, (BasisPanel::Kind)kind,
                                  steps[0].second)) {
        return "no such basis set";
      }
    }
  } else if (!rest.empty()) {
    return "no such basis command: " + rest;
  }
  return "";
}


// The same for an editor without a Set-up tab.
wxString CalcEd::basisFrameCommand(const wxString& rest)
{
  if (!showBasisFrame()) return "no calculation";
  const wxString answer = basisCommand(p_basisFramePanel, rest);
  if (!answer.empty()) return answer;
  return wxString::Format("area=basis frame=%s title=\"%s\" %s",
      p_basisFrame->IsShown() ? "shown" : "hidden", p_basisFrame->GetTitle(),
      wxString::FromUTF8(p_basisFramePanel->describe().c_str()));
}


// The panel is in the Set-up tab or in the editor's own basis window.
void CalcEd::basisChanged()
{
  if (p_setupArea) p_setupArea->basisChanged();
  if (p_basisFramePanel) p_basisFramePanel->refresh();
}


vector<string> CalcEd::systemElements() const
{
  return BasisSteps::systemElements(p_frag);
}


vector<string> CalcEd::basisAssignmentLines() const
{
  // element -> the orbital sets (and ECP) it has
  vector<pair<string, string> > per;
  if (p_basis) {
    for (TGBSConfig::iterator it = p_basis->begin(); it != p_basis->end(); ++it) {
      const TGBSGroup *group = it->second;
      if (!group) continue;
      string what;
      vector<const TGaussianBasisSet*> *sets = group->getOrbitalGBSList();
      if (sets) {
        for (size_t j = 0; j < sets->size(); j++)
          what += (what.empty() ? "" : " + ") + (*sets)[j]->p_name;
        delete sets;
      }
      if (group->ecp()) what += " + ECP " + group->ecp()->p_name;
      if (vector<GBSKey> *aux = group->getAuxGBSIdentifiers()) {
        for (const GBSKey& k : *aux) {
          if (k.type == TGaussianBasisSet::charge)
            what += " + charge fit " + k.name;
          else if (k.type == TGaussianBasisSet::exchange)
            what += " + exchange fit " + k.name;
          else if (k.type == TGaussianBasisSet::polarization ||
                   k.type == TGaussianBasisSet::diffuse ||
                   k.type == TGaussianBasisSet::rydberg)
            what += " + augmenting " + k.name;
        }
        delete aux;
      }
      std::istringstream names(it->first);
      string name;
      while (names >> name) per.push_back(make_pair(name, what));
    }
  }
  vector<string> lines;
  bool same = true;
  for (size_t i = 1; i < per.size(); i++) same = same && per[i].second == per[0].second;
  if (per.empty()) return lines;
  if (same) {
    lines.push_back("All atoms: " + per[0].second);
  } else {
    for (size_t i = 0; i < per.size(); i++)
      lines.push_back(per[i].first + ": " + per[i].second);
  }
  return lines;
}


bool CalcEd::useBasisForAll(const string& name, TGaussianBasisSet::GBSType type,
                            string& message)
{
  return assignBasis(name, type, vector<string>(), message);
}




bool CalcEd::assignBasis(const string& name, TGaussianBasisSet::GBSType type,
                         const vector<string>& elements, string& message)
{
  vector<BasisStep> one(1);
  one[0].name = name;
  one[0].type = type;
  one[0].targets = elements;
  return assignBasisSteps(one, message);
}


vector<string> CalcEd::atomNames() const
{
  return BasisSteps::atomNames(p_frag);
}



bool CalcEd::assignBasisSteps(const vector<BasisStep>& steps, string& message)
{
  message.clear();
  if (!p_frag || !p_code || !p_iCalc || steps.empty()) {
    message = "You must have a chemical system defined before you can set up "
              "a basis set.";
    return false;
  }
  TGBSConfig *config = BasisSteps::apply(p_frag, p_code, p_basis, p_allSetName,
                                         p_allSetType, steps, message);
  return config && commitBasis(config);
}

bool CalcEd::removeBasisKind(int kind, const vector<string>& targets,
                             string& message)
{
  message.clear();
  if (!p_basis || p_basis->isEmpty()) {
    message = "There is no basis set to remove anything from.";
    return false;
  }
  vector<TGaussianBasisSet::GBSType> types;
  if (kind == 1) {
    types.push_back(TGaussianBasisSet::ecp);
  } else if (kind == 2) {
    types.push_back(TGaussianBasisSet::charge);
    types.push_back(TGaussianBasisSet::exchange);
  } else {
    types.push_back(TGaussianBasisSet::polarization);
    types.push_back(TGaussianBasisSet::diffuse);
    types.push_back(TGaussianBasisSet::rydberg);
  }
  TGBSConfig *config = BasisSteps::remove(p_frag, p_basis, types, targets);
  if (!config) {
    message = string("None of the chosen elements or atoms has a ") +
              (kind == 1 ? "core potential" : kind == 2 ? "fitting set"
                                                        : "augmenting set") +
              " to remove.";
    return false;
  }
  return commitBasis(config);
}


bool CalcEd::clearBasis(string& message)
{
  message.clear();
  if (!p_basis || p_basis->isEmpty()) {
    message = "There is no basis set to clear.";
    return false;
  }
  p_allSetName.clear();
  return commitBasis(new TGBSConfig);
}


string CalcEd::basisCodeName() const
{
  return p_code ? p_code->name() : string();
}


// Contraction edits change p_basis in place, so there is no new config to
// commit; the rest is what commitBasis does.
void CalcEd::basisEdited()
{
  updateBasisSetFields();
  enableLaunch();
  enableSave();
  doSave();
  basisChanged();
}


bool CalcEd::commitBasis(TGBSConfig *config)
{
  delete p_basis;
  p_basis = config;
  TTheory theory = getTheory();
  GBSRules::autoOptimize(p_basis, p_code, &theory);
  makeRuntypeNoSphericalConsistent();
  updateBasisSetFields();
  enableLaunch();
  enableSave();
  doSave();
  basisChanged();
  return true;
}


bool CalcEd::appendFunctions(bool tight, const string& element, int shell,
                             int count, string& message)
{
  message.clear();
  vector<string> system = systemElements();
  if (!p_basis || p_basis->isEmpty() ||
      std::find(system.begin(), system.end(), element) == system.end()) {
    message = "Choose an orbital basis set for " + element + " first.";
    return false;
  }
  TGBSConfig *config = new TGBSConfig(*p_basis);
  TGBSGroup *group = config->findGroup(element);
  bool ok = group && shell >= 0 && count >= 0 &&
      (tight ? group->addTight(element, shell, count)
             : group->addDiffuse(element, shell, count));
  if (!ok) {
    delete config;
    message = string("Cannot add ") + (tight ? "tight" : "diffuse") +
              " functions to shell " + StringConverter::toString(shell) +
              " of " + element + ".";
    return false;
  }
  return commitBasis(config);
}


bool CalcEd::fittingUsed(string& reason)
{
  reason.clear();
  if (!p_code) {
    reason = "No code is chosen.";
    return false;
  }
  bool fit = false;
  p_code->get_bool("DFTFitting", fit);
  TTheory theory = getTheory();
  if (fit) {
    if (theory.category() == "DFT") return true;
    reason = "Fitting sets are used by DFT only.";
    return false;
  }
  if (p_code->name() == "ORCA") {
    GUIValue *v = p_GUIValues ? p_GUIValues->get("ES.Theory.SCF.RIMode") : 0;
    string mode = v ? v->getValueAsString() : "";
    if (!mode.empty() && mode != "None") return true;
    reason = "ORCA uses a fitting set only with an RI approximation "
             "(Theory details, RI approximation).";
    return false;
  }
  reason = CodeFactory::displayName(p_code->name()) +
           " does not use charge or exchange fitting sets.";
  return false;
}


string CalcEd::matchingEcp(const string& basis, const vector<string>& elements,
                           vector<string>& covered)
{
  covered.clear();
  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary library(central.getDefaultBasisSetLibrary());
  string ecp = library.matchingECP(basis);
  if (ecp.empty()) return "";
  vector<string> want = elements.empty() ? systemElements() : elements;
  for (const string& el : want)
    if (BasisSteps::ecpHasCore(library, ecp, el)) covered.push_back(el);
  return covered.empty() ? "" : ecp;
}


void CalcEd::OnCloseWindow( wxCloseEvent& event )
{
  //  The launch's steps use this editor's panel and calculation (#1390).
  if (p_setupArea && p_setupArea->launchBusy() && event.CanVeto()) {
    event.Veto();
    p_feedback->setMessage("A launch is running: close this tab when it ends.",
                           WxFeedback::WARNING, false, false);
    return;
  }
  saveSettings();
  //  Cancel keeps the window: say so, or the Organizer's Quit (#983, one
  //  process) takes the close as done.
  if (doClose(event.CanVeto()) == wxID_CANCEL && event.CanVeto())
    event.Veto();
}


void CalcEd::OnSaveClick( wxCommandEvent& event )
{
  doSave();
  event.Skip();
}


/**
 * Rebuild the input file from the calculation's current settings.
 *
 * Save already does this, but File > Save is greyed out unless something
 * has been edited (enableSave()), so there was no way to rebuild a deck
 * whose settings had not changed.  That matters more than it sounds:
 * the input file is generated once and then kept, so a calculation
 * copied from an older one, or simply created before an ai.<code>
 * generator was improved, goes on using the deck it was born with
 * forever.  A fix to a generator never reaches any existing
 * calculation.
 *
 * Hit live: MOPAC gained a "print molecular orbitals" option, and
 * duplicating an older calculation kept producing decks without it, on
 * four separate attempts, with nothing in the UI to say why or what to
 * do about it.
 *
 * Deliberately destructive of hand edits, and says so first -- the
 * generated file is exactly what Save would have written, so anything
 * typed into the input by hand is lost.  That is the whole point of the
 * action, but it should not be a surprise.
 */
void CalcEd::OnMenuCalcedRegenInputClick( wxCommandEvent& event )
{
  if (!p_iCalc) {
    event.Skip();
    return;
  }

  //  A calculation that has already run needs resetting first.
  //  generateInput() goes through isReady(), which requires the state to
  //  be below SUBMITTED -- rightly, since rewriting the deck of a job
  //  that has run would leave its stored results describing a different
  //  input.  Without this the menu item simply did nothing on a
  //  completed calculation, which is exactly when someone wants it.
  bool hasRun = (p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED);
  if (hasRun) {
    ewxMessageDialog ask(this,
          "This calculation has already run, so its results were produced "
          "by the current input file.\n\n"
          "Reset it for rerun and rebuild the input file?  The previous "
          "results and output are discarded, and any edits made to the "
          "input file by hand are lost.",
          "Regenerate Input File", wxYES_NO | wxICON_QUESTION);
    if (ask.ShowModal() != wxID_YES) {
      event.Skip();
      return;
    }

    TaskJob *task = dynamic_cast<TaskJob*>(
            EDSIFactory::getResource(p_iCalc->getURL()));
    if (task == 0 || !task->resetForRerun()) {
      p_feedback->setMessage("Could not reset the calculation for rerun, "
                             "so the input file was left alone.",
                             WxFeedback::ERROR);
      event.Skip();
      return;
    }
    //  Pick the new state up, so isReady() below sees it.
    p_feedback->setRunState(p_iCalc->getState());
  } else {
    ewxMessageDialog confirm(this,
          "Rebuild the input file from this calculation's current settings?"
          "\n\nAny edits made to the input file by hand will be lost.",
          "Regenerate Input File", wxYES_NO | wxICON_QUESTION);
    if (confirm.ShowModal() != wxID_YES) {
      event.Skip();
      return;
    }
  }

  regenerateConfirmed();
  event.Skip();
}


// Regenerate Input File once the user has confirmed it.
bool CalcEd::regenerateConfirmed()
{
  // Unsaved settings, such as the basis set a new calculation shows but has
  // yet to store, are what the user sees: the deck is made from them by Save.
  if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
    p_regenConfirmed = true;
    doSave();
    p_regenConfirmed = false;
    return !p_inputGenFailed &&
           p_feedback->getEditStatus() != WxFeedback::MODIFIED;
  }
  if (generateInput(false)) {
    if (p_inputGenWarnings.empty()) {
      p_feedback->setMessage("Input file regenerated." +
                             (p_qstStatus.empty() ? string() : " " + p_qstStatus),
                             WxFeedback::INFO);
      setMatchTooltip();
    }
    else
      p_feedback->setMessage("Input file regenerated with warnings. "
                             "See Verify.", WxFeedback::WARNING);
  } else {
    //  generateInput() puts the generator's own diagnostic on screen
    //  when it fails, so do not paper over it with a generic message.
    p_feedback->setMessage("Input file could not be regenerated.",
                           WxFeedback::ERROR);
    return false;
  }
  return true;
}


void CalcEd::OnMenuCalcedSavePrefClick( wxCommandEvent& event )
{
  ewxConfig *config = ewxConfig::getConfig("wxcalced.ini");
  config->Write("Theory", getTheoryName());
  config->Write("Category", getTheoryCategory());
  config->Write("Runtype", getRuntypeName());
  ewxConfig::closeConfig("wxcalced.ini");

  event.Skip();
}


void CalcEd::OnExitClick( wxCommandEvent& event )
{
  saveSettings();
  doClose();
}


void CalcEd::OnHelpClick( wxCommandEvent& event )
{
  WxHelpViewer::showKey("CalculationEditor");
}


void CalcEd::OnMenuFeedbackClick( wxCommandEvent& event )
{
  BrowserHelp help;
  help.showFeedbackPage();
}


void CalcEd::OnTextctrlCalcedNameEnter( wxCommandEvent& event )
{
  if (p_frag) {
    enableSave();
    p_frag->name(event.GetString().ToStdString());
    p_fullFrag->name(event.GetString().ToStdString());
  }

  event.Skip();
}


void CalcEd::OnComboboxCalcedChargeSelected( wxCommandEvent& event )
{
  if (p_frag) {
    int value;
    if (StringConverter::toInt(event.GetString().ToStdString(), value)) {
      enableSave();
      p_frag->charge(value);
      p_fullFrag->charge(value);
      updateChemSysFields();
      restrictSpinByCharge();
      updateNotes();
    }
  }

  event.Skip();
}


void CalcEd::OnComboboxCalcedChargeEnter( wxCommandEvent& event )
{
  OnComboboxCalcedChargeSelected(event);
}


void CalcEd::OnComboboxCalcedSpinMultSelected( wxCommandEvent& event )
{
  setSpinMult(SpinMult::toSpinMult(event.GetString().ToStdString()), true);
  setOpenShells(getSpinMult() - 1);
  restrictTheoriesBySpin();
  enableSave();
  updateNotes();

  event.Skip();
}


void CalcEd::OnComboboxCalcedSpinMultEnter( wxCommandEvent& event )
{
  string valstr = event.GetString().ToStdString();
  if (valstr != "") {
    setSpinMult(SpinMult::toSpinMult(valstr), true);
    setOpenShells(getSpinMult() - 1);
    restrictTheoriesBySpin();
    enableSave();
    updateNotes();
  }

  event.Skip();
}


/**
 * The whole molecule from its symmetry-unique atoms, for the formula and the
 * electron count.  A structure that lost its point group is said once.
 */
void CalcEd::expandFragment()
{
  string warning;
  if (!p_fullFrag->generateFullMolecule(&warning))
    warning = "The full molecule could not be generated from its "
              "symmetry-unique atoms (point group " +
              p_fullFrag->pointGroup() + "); see the terminal for why.";
  else if (!warning.empty()) {
    if (p_lostGroupTold) return;
    p_lostGroupTold = true;
  }
  if (!warning.empty()) p_feedback->setMessage(warning, WxFeedback::WARNING);
}


void CalcEd::OnCheckboxCalcedIrreducibleClick( wxCommandEvent& event )
{
  if (p_frag) {
    if (p_fullFrag) delete p_fullFrag;
    p_fullFrag = new Fragment(*p_frag);
    p_frag->useSymmetry(event.IsChecked());
    if (p_frag->needsExpansion()) expandFragment();

    updateChemSysFields();
    updateBasisSetFields();

    // parameter forces recalculation of frozen core default, etc. even if
    // the theory doesn't need to be updated for the modified chemical system
    restrictSpinByCharge(true);
  }

  event.Skip();
}


/**
 * The basis sets the quick menu offers: the code's own short list when its
 * .edml gives one (ECCE-QM), otherwise the built-in list.  "-" is a separator,
 * "#Name" a greyed group heading.
 */
vector<string> CalcEd::quickPicks() const
{
  vector<string> picks;
  if (p_code) picks = p_code->getBasisSetPicks();
  if (picks.empty()) {
    for (int i = 0; i < BASIS_QUICK_COUNT; i++) picks.push_back(p_BASIS_QUICK_PICKS[i]);
  }
  return picks;
}


void CalcEd::OnButtonCalcedBasisQuickClick( wxCommandEvent& event )
{
  wxMenu menu;
  vector<string> picks = quickPicks();
  for (size_t i = 0; i < picks.size(); i++) {
    if (picks[i] == "-") {
      menu.AppendSeparator();
    } else if (!picks[i].empty() && picks[i][0] == '#') {
      menu.Append(wxID_ANY, wxString::FromUTF8(picks[i].substr(1).c_str()))
          ->Enable(false);
    } else {
      menu.Append(ID_BASIS_PICK0 + (int)i, picks[i]);
    }
  }
  //  Below the button, in this frame's coordinates: the button sits in
  //  nested panels, so its own GetPosition() is relative to one of them.
  wxWindow *btn = FindWindow(event.GetId());
  wxWindow *host = ToolTabs::popupParent(this);   // the page in a tab
  ewxPopupMenu(host, menu, btn ? host->ScreenToClient(btn->ClientToScreen(
                                     wxPoint(0, btn->GetSize().y)))
                               : wxDefaultPosition);
}


void CalcEd::OnChoiceCalcedTheorySelected( wxCommandEvent& event )
{
  if (p_lastTheory != getTheory()) {
    wxString lastTheoryName = p_lastTheory.name();
    if (!lastTheoryName.IsEmpty() && !lastTheoryName.IsSameAs("None")) {
      p_feedback->setMessage("Changing the theory level overrides all detail "
              "field changes.", WxFeedback::WARNING);
    }
    p_lastTheory = getTheory();
    enableSave();
    doTheoryChange();
  }

  event.Skip();
}


void CalcEd::OnChoiceCalcedRuntypeSelected( wxCommandEvent& event )
{
  if (p_lastRuntype != getRuntype()) {
    p_lastRuntype = getRuntype();
    enableSave();
    doRuntypeChange();
  }

  event.Skip();
}


void CalcEd::OnMenuCalcedBasisSetSelected( wxCommandEvent& event )
{
  event.Skip();

  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary *gbsFactory = new EDSIGaussianBasisSetLibrary(
          central.getDefaultBasisSetLibrary());

  vector<string> picks = quickPicks();
  size_t pick = event.GetId() - ID_BASIS_PICK0;
  if (pick >= picks.size()) {
    delete gbsFactory;
    return;
  }
  if (p_basis) {
    delete p_basis;
  }
  p_basis = gbsFactory->simpleLookup(picks[pick].c_str(),
                                     p_frag->uniqueTagStr().c_str());

  TTheory theory = getTheory();
  GBSRules::autoOptimize(p_basis, p_code, &theory);
  makeRuntypeNoSphericalConsistent();

  updateBasisSetFields();
  enableLaunch();

  enableSave();
}


void CalcEd::OnCheckboxCalcedUseExponentsClick( wxCommandEvent& event )
{
  enableSave();

  event.Skip();
}


void CalcEd::OnButtonCalcedTheoryClick( wxCommandEvent& event )
{
  if (!theoryDetailsAvailable()) {
    p_feedback->setMessage("The current theory has no details to set.",
                           WxFeedback::INFO);
    return;
  }
  startTheoryApp(false);

  event.Skip();
}


void CalcEd::OnButtonCalcedRuntypeClick( wxCommandEvent& event )
{
  if (!runtypeDetailsAvailable()) {
    p_feedback->setMessage("The current run type has no details to set.",
                           WxFeedback::INFO);
    return;
  }
  startRuntypeApp(false);

  event.Skip();
}


void CalcEd::OnButtonCalcedPartialClick( wxCommandEvent& event )
{
  if (p_partialCharge == 0) {
      updateESPModel();
      p_partialCharge = new PartialCharge(this);
  }
  p_partialCharge->Show();

  event.Skip();
}


/**
 * Persistently delete the esp constraint model and clean up memory.
 */
void CalcEd::clearESPModel()
{
   ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_iCalc);
   if (task) {
      task->setESPModel(0);
      if (p_ESPCnstrnt != 0) {
         delete p_ESPCnstrnt;
         p_ESPCnstrnt = 0;
      }
   }
}


void CalcEd::updateESPModel()
{
   if (p_frag) {
      if (p_ESPCnstrnt != 0) delete p_ESPCnstrnt;

      p_ESPCnstrnt = new ESPConstraintModel(*p_frag);
      p_ESPCnstrnt->setFragment(*p_frag);
      p_iCalc->getESPModel(*p_ESPCnstrnt);
   }
}

/// A transition-state search, an IRC, or a structure with used constraints or
/// a scan must be free to leave the starting point group.
bool CalcEd::symmetryMustBreak() const
{
  if (!p_iCalc) return false;
  const string rt = getRuntypeName().ToStdString();
  if (rt.find("Transition State") != string::npos || rt.find("QST") != string::npos
      || rt.find("TS") != string::npos || rt.find("NEB") != string::npos
      || rt.compare(0, 3, "IRC") == 0)
    return true;
  return p_constraintCount > 0 && constraintsUsed();
}


/// Untick "Use symmetry" when the run type or constraint state changes into a
/// case that needs it off.  A tick by the user stands until the state changes
/// again, also across reopening: CalcEd.NoSymAuto records that the rule fired.
void CalcEd::applyNoSymmetryRule()
{
  if (!p_GUIValues || !p_frag || !p_iCalc ||
      p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED) return;
  const bool must = symmetryMustBreak();
  GUIValue *mark = p_GUIValues->get("CalcEd.NoSymAuto");
  const bool applied = mark && mark->getValueAsInt() != 0;
  const bool changed = p_noSymKnown ? must != p_noSymWas : must && !applied;
  p_noSymKnown = true;
  p_noSymWas = must;
  if (!changed && !(mark && applied && !must)) return;
  if (!mark) {
    mark = new GUIValue();
    mark->m_key = "CalcEd.NoSymAuto";
    mark->m_type = "toggle_input";
    mark->m_sensitive = true;
    mark->m_write = true;
    p_GUIValues->set("CalcEd.NoSymAuto", mark);
  }
  mark->setValue(must ? 1 : 0);
  if (must) setUseSymmetry(false);
}

void CalcEd::refreshConstraintCount()
{
  p_constraintCount = 0;
  p_fixedCount = 0;
  for (int i = 0; i < 4; i++) p_kindCounts[i] = 0;
  p_scanTexts.clear();
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_iCalc);
  if (task && p_frag) {
    GeomConstraintModel model(*p_frag, GeomConstraintRules());
    task->getGeomConstraintModel(model);
    p_constraintCount = model.size();
    vector<GeomConstraint*> *fixed = model.getAtomConstraints();
    p_kindCounts[0] = fixed->size();
    delete fixed;

    // A scan constraint is a coordinate stepped from its value; the rest are
    // held.
    for (int kind = 2; kind <= 4; kind++) {
      vector<GeomConstraint*> *list = kind == 2 ? model.getBondConstraints()
          : kind == 3 ? model.getAngleConstraints()
          : model.getTorsionConstraints();
      p_kindCounts[kind - 1] = list->size();
      for (size_t i = 0; i < list->size(); i++) {
        const GeomConstraint *c = (*list)[i];
        if (c->getScanSteps() <= 0) continue;
        vector<TAtm*> *atoms = c->getAtoms();
        string name;
        for (size_t a = 0; a < atoms->size(); a++)
          name += (a ? "-" : "") + constraintAtomName(*p_frag, (*atoms)[a]->index());
        delete atoms;
        const double from = c->getConstraintValue();
        const double span = c->getScanSteps() * c->getScanStep();
        double to = from + span;
        char buf[160];
        // A torsion is periodic: its end is named in (-180, 180], and a scan
        // over a whole turn has no end worth naming.
        if (kind == 4 && std::fabs(span) >= 360.0 - std::fabs(c->getScanStep()) / 2) {
          snprintf(buf, sizeof buf, "%s from %.4g deg through a full turn in %d steps",
                   name.c_str(), from, c->getScanSteps());
        } else {
          if (kind == 4) {
            to = std::fmod(to, 360.0);
            if (to > 180.0) to -= 360.0;
            else if (to <= -180.0) to += 360.0;
          }
          snprintf(buf, sizeof buf, "%s from %.4g to %.4g %s in %d steps",
                   name.c_str(), from, to, kind == 2 ? "Å" : "deg",
                   c->getScanSteps());
        }
        p_scanTexts.push_back(buf);
      }
      delete list;
    }
    p_fixedCount = p_constraintCount - (int)p_scanTexts.size();
  }
}


GeomConstraintUse CalcEd::constraintUse() const
{
  return p_code ? p_code->constraintUse() : GeomConstraintUse();
}


bool CalcEd::constraintsUsed() const
{
  const string rt = getRuntypeName().ToStdString();
  return constraintUse().usedBy(rt) ||
         (constraintUse().rigidScan(rt) && !p_scanTexts.empty());
}


/// The Notes row: the current state, replaced on every change.  The
/// constraints belong to the structure, so the line says whether this run
/// type and code use, ignore or refuse them; then "Symmetry off" and why the
/// calculation is not ready.
void CalcEd::updateNotes()
{
  bool supportsConstraints = false;
  if (p_code) p_code->get_bool("SupportsConstraints", supportsConstraints);
  // The constraints line is for run types that apply the constraints and
  // scan; for the others Verify says they are left out (#306).
  string note = supportsConstraints && constraintsUsed()
      ? constraintNote() : string();
  // First: below longer notes it was not seen (#1513).
  if (!p_notReadyWhy.empty())
    note = p_notReadyWhy + (note.empty() ? "" : "\n") + note;
  if (symmetryMustBreak() && !useSymmetryBox())
    note += string(note.empty() ? "" : "\n") +
        "Symmetry off: a transition-state search / scan must be able to "
        "break the starting symmetry";
  //  The Organizer's docking set-up parks the ligand clear of the receptor so
  //  the merged structure does not overlap (#1298), and the automatic box
  //  follows the ligand there, off the protein.  Verify says so as well, but
  //  a user who never presses Verify would otherwise meet it only as a launch
  //  warning at the end of the workflow (#1386).
  if (p_codeName == "Vina" && p_GUIValues) {
    GUIValue *unplaced = p_GUIValues->get("ES.Runtype.Vina.BoxUnplaced");
    GUIValue *automatic = p_GUIValues->get("ES.Runtype.Vina.BoxAuto");
    if (unplaced != NULL && unplaced->getValueAsString() == "1" &&
        (automatic == NULL || automatic->getValueAsString() != "0"))
      note += string(note.empty() ? "" : "\n") +
          "The search box has not been placed. Docking set-up put the ligand "
          "clear of the receptor on purpose, so the two structures do not "
          "overlap: where it lies now means nothing, and Vina searches for "
          "its position inside the box. The automatic box follows the ligand "
          "there, so it is not on a binding site: select the binding-site "
          "residues in the Builder and use Tools > Docking Box Around "
          "Selection.";
  }
  if (p_codeName == "ECCE-QM" && p_GUIValues) {
    GUIValue *solv = p_GUIValues->get("ES.Theory.ECCEQM.Solvent");
    GUIValue *tick = p_GUIValues->get("ES.Runtype.Vibration.UseRaman");
    const string warn = qmSolventWarning(
        solv ? solv->getValueAsString() : string(),
        getRuntypeName().ToStdString(),
        tick != NULL && tick->getValueAsString() == "1");
    if (!warn.empty())
      note += string(note.empty() ? "" : "\n") + warn;
  }
  for (const string& w : tsWarnings())
    note += string(note.empty() ? "" : "\n") + w;
  if (p_codeName == "MLP") {
    note += string(note.empty() ? "" : "\n") +
        "MLP energies are for screening, not for reporting.";
    //  Only for a setting of the user: an odd electron count makes a doublet
    //  by itself.
    const int charge = p_frag != NULL ? (int)p_frag->charge() : 0;
    const bool odd = p_frag != NULL && (p_frag->nuclearCharge() - charge) % 2 != 0;
    if (charge != 0 ||
        getSpinMult() > (odd ? SpinMult::doublet : SpinMult::singlet))
      note += "\nThe MACE potentials contain no charge or spin: these settings "
              "do not affect the energy.";
  }
  if (p_inputFacts.compare(0, p_codeName.size() + 1, p_codeName + "\n") == 0)
    note += string(note.empty() ? "" : "\n") +
        p_inputFacts.substr(p_codeName.size() + 1);
  if (!p_testNote.empty())
    note += string(note.empty() ? "" : "\n") + p_testNote;
  const wxString text = wxString::FromUTF8(note);
  if (text == p_notesText && mainSizer()->IsShown(p_notesPanel) == !note.empty())
    return;
  p_notesText = text;
  p_notesWidth = -1;
  p_notes->SetToolTip(text);
  mainSizer()->Show(p_notesPanel, !note.empty());
  //  The row gets its width from this layout, and its height from the text
  //  wrapped to that width; later widths arrive as size events.
  mainSizer()->Layout();
  wrapNotes();
  mainSizer()->Layout();
  refit();
}


/// Wraps the note to the width its row has now.  True if the row then needs
/// another height than before.
bool CalcEd::wrapNotes()
{
  if (!p_notesPanel->IsShown()) return false;
  //  2 more than the borders: at a scale factor the text can come out a
  //  fraction of a pixel wider than it was measured.
  const int width = p_notesPanel->GetClientSize().x - 2*FromDIP(4) - 2;
  if (width < FromDIP(50) || width == p_notesWidth) return false;
  p_notesWidth = width;
  const int before = p_notes->GetBestSize().y;
  p_notes->SetLabel(p_notesText);
  p_notes->Wrap(width);
  p_notes->InvalidateBestSize();
  p_notesPanel->InvalidateBestSize();
  return p_notes->GetBestSize().y != before;
}


/// Gives the Notes row its new height.  Unlike refit() this keeps the width
/// the user gave the window: it only makes the window higher when needed, so
/// a resize cannot start a chain of further ones.
void CalcEd::growForNotes()
{
  p_notesGrowing = false;
  if (p_startUp) return;           // refit() follows
  if (ToolTabs::hosts(this)) {
    ToolTabs::layout(this);
    return;
  }
  const wxSize least = mainSizer()->GetMinSize();
  SetMinClientSize(least);
  const wxSize client = GetClientSize();
  if (client.y < least.y) SetClientSize(wxSize(client.x, least.y));
  fitToScreen();
  mainSizer()->Layout();
}


/// The Settings box line(s): what the Builder's constraints and scan are, and
/// whether this code and run type use them, leave them out or refuse them
/// (they are edited in the Builder, not here).  Empty when there are none.
string CalcEd::constraintNote() const
{
  if (p_constraintCount <= 0) return "";
  bool supported = true;
  if (p_code) p_code->get_bool("SupportsConstraints", supported);
  const string rt = getRuntypeName().ToStdString();
  const bool rigid = supported && constraintUse().rigidScan(rt);
  const string fate = !supported ? "not used by " + p_codeName
      : constraintsUsed()
          ? "used by this " + rt + " run"
          : constraintUse().notUsedText(rt);
  string note;
  if (p_fixedCount > 0) {
    char buf[96];
    snprintf(buf, sizeof buf, "%d constraint%s, ", p_fixedCount,
             p_fixedCount == 1 ? "" : "s");
    // A rigid scan holds nothing but the stepped coordinate.
    note = buf + (rigid ? constraintUse().notUsedText(rt) : fate);
  }
  for (size_t i = 0; i < p_scanTexts.size(); i++)
    note += string(note.empty() ? "" : "\n") +
            (rigid ? "Rigid scan: " : "Relaxed scan: ") + p_scanTexts[i] +
            ", " + fate;
  const string left = supported && constraintsUsed()
      ? constraintUse().leftOut(p_kindCounts) : string();
  if (!left.empty())
    note += "\n" + p_codeName + " does not take these kinds, they are left out: " + left;
  return note;
}


void CalcEd::OnButtonCalcedFinalEditClick( wxCommandEvent& event )
{
  if (p_iCalc) {
    try {
      if (!regenerateIfStructureChanged()) {
        event.Skip();
        return;
      }

      if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
        doSave(); // also generates input file
      }

      istream* is = p_iCalc->getDataFile(JCode::PRIMARY_INPUT);
      if (is) {
        bool isReadOnly(p_feedback->getRunState() >
                        ResourceDescriptor::STATE_READY);
        if (isReadOnly) {
          p_feedback->setMessage("Input file is read only.  "
                  "Changes cannot be saved.", WxFeedback::INFO);
        } else {
          p_feedback->setMessage("In order for Final Edit changes to be "
                  "applied you must launch the task without making any "
                  "further changes.", WxFeedback::INFO);
        }
        if (p_inputGenFailed) {
          p_feedback->setMessage("The current settings could not be "
                  "generated, so this is the last input file that was: it "
                  "does not reflect the settings the generator refused. "
                  "Saving an edit makes it launchable as you leave it.",
                  WxFeedback::WARNING);
        }
  
        string text;
        StringConverter::streamToText(*is, text);
        delete is;
  
        WxEditSessionMgr sessionMgr;
        sessionMgr.edit(text, "testing", this, isReadOnly,
                        p_codeName + " Input");
      } else {
        p_feedback->setMessage("Input file not found.", WxFeedback::WARNING);
      }
    } catch (EcceException& ex) {
      p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
    }
  }

  event.Skip();
}


//  ------------------------------------------------ input checking (#148)
//
//  A deck can be structurally broken in ways nothing in this editor
//  would notice: the basis block emerging as six bytes of binary
//  (#146), a route card promising /GEN with nothing following it.  Both
//  happened on 2026-09-25, both looked perfectly normal in the editor,
//  and both were discovered when the job died in a queue.  The checker
//  is a script so that what it knows can grow from decks that failed
//  without waiting for a release; see scripts/parsers/verifyinput.

//  A Vina deck's search box, ligand atoms and the line the box starts on.
//  false when the deck does not carry them (an old deck, or a failed
//  generation): nothing is then said about the box.
static bool vinaDeckBox(const string& deck, int natoms,
                        ResidueContacts::Box& box, vector<int>& ligand,
                        int& line)
{
  static const char *const KEYS[6] = {"center_x", "center_y", "center_z",
                                      "size_x", "size_y", "size_z"};
  bool have[6] = {false, false, false, false, false, false};
  double value[6] = {0, 0, 0, 0, 0, 0};
  line = 0;
  int lineNo = 0;
  string::size_type start = 0;
  while (start <= deck.size()) {
    string::size_type eol = deck.find('\n', start);
    if (eol == string::npos) eol = deck.size();
    const string one = deck.substr(start, eol - start);
    lineNo++;
    start = eol + 1;
    const string::size_type eq = one.find('=');
    if (eq == string::npos) continue;
    //  A hand-edited deck may have indented the line; Vina accepts that.
    string key = one.substr(0, eq);
    while (!key.empty() && isspace((unsigned char)key[key.size()-1]))
      key.erase(key.size() - 1);
    while (!key.empty() && isspace((unsigned char)key[0]))
      key.erase(0, 1);
    for (int k = 0; k < 6; k++) {
      if (key != KEYS[k]) continue;
      have[k] = true;
      value[k] = atof(one.c_str() + eq + 1);
      if (line == 0) line = lineNo;
    }
    if (key == "#| LIGAND_ATOMS")
      ligand = LigandSelect::atomRangeIndices(one.substr(eq + 1), natoms);
  }
  for (int k = 0; k < 6; k++) if (!have[k]) return false;
  if (ligand.empty()) return false;
  box.valid = true;
  for (int k = 0; k < 3; k++) { box.centre[k] = value[k]; box.size[k] = value[k+3]; }
  return box.size[0] > 0 && box.size[1] > 0 && box.size[2] > 0;
}


//  The #1296 rule, at the last point before submission: a box that holds
//  almost no receptor is in open space and Vina will dock into nothing.
void CalcEd::addVinaBoxFinding(const string& deck, vector<VerifyFinding>& findings)
{
  if (!p_frag) return;
  const int n = p_frag->numAtoms();
  ResidueContacts::Box box;
  vector<int> ligand;
  int line = 0;
  if (n == 0 || !vinaDeckBox(deck, n, box, ligand, line)) return;
  vector<double> xyz;
  xyz.reserve(3 * n);
  for (int i = 0; i < n; i++) {
    const double *p = p_frag->atomRef(i)->coordinates();
    xyz.insert(xyz.end(), p, p + 3);
  }
  const int receptor = ResidueContacts::receptorAtomsInBox(box, xyz, ligand);
  if (receptor >= ResidueContacts::kMinReceptorAtoms) return;
  char buf[400];
  snprintf(buf, sizeof buf,
           "The search box holds only %d receptor atom%s: it is in open space, "
           "and Vina will dock into nothing. Select the residues lining the "
           "site in the Builder and use Tools > Docking Box Around Selection, "
           "or take a pocket from Tools > Find Binding Pockets.",
           receptor, receptor == 1 ? "" : "s");
  VerifyFinding f;
  f.level = VerifyFinding::BAD;
  f.line = f.lineEnd = line;
  f.check = "box";
  f.message = buf;
  findings.push_back(f);
}


//  How big the box is, as against what Vina can sample and what the ligand
//  needs (#1411).  Both ends are warnings: the run is the student's to make.
void CalcEd::addVinaBoxSizeFinding(const string& deck, vector<VerifyFinding>& findings)
{
  if (!p_frag) return;
  const int n = p_frag->numAtoms();
  ResidueContacts::Box box;
  vector<int> ligand;
  int line = 0;
  if (n == 0 || !vinaDeckBox(deck, n, box, ligand, line)) return;

  //  Vina's own threshold: above 27 000 A^3 it prints a warning of its own,
  //  because the search is over the whole box and the default exhaustiveness
  //  no longer covers it.
  const double volume = box.size[0] * box.size[1] * box.size[2];
  if (volume > 27000.0) {
    char buf[400];
    snprintf(buf, sizeof buf,
             "The search box is %.0f x %.0f x %.0f A = %.0f A^3. Vina itself "
             "warns above 27000 A^3: the search covers the whole box, so a "
             "box this size is sampled thinly and the poses are unreliable. "
             "Put the box on the site -- Tools > Docking Box Around Selection, "
             "or a pocket from Tools > Find Binding Pockets.",
             box.size[0], box.size[1], box.size[2], volume);
    VerifyFinding f;
    f.level = VerifyFinding::UNSURE;
    f.line = f.lineEnd = line;
    f.check = "boxsize";
    f.message = buf;
    findings.push_back(f);
    return;
  }

  //  Too small: the ligand is docked in every orientation, so a box side
  //  shorter than the ligand's own span rules most of them out.  The span is
  //  the largest distance between two of its atoms.
  double span = 0;
  for (size_t i = 0; i < ligand.size(); i++) {
    const int a = ligand[i];
    if (a < 0 || a >= n) continue;
    const double *p = p_frag->atomRef(a)->coordinates();
    for (size_t j = i + 1; j < ligand.size(); j++) {
      const int b = ligand[j];
      if (b < 0 || b >= n) continue;
      const double *q = p_frag->atomRef(b)->coordinates();
      const double d = (p[0]-q[0])*(p[0]-q[0]) + (p[1]-q[1])*(p[1]-q[1]) +
                       (p[2]-q[2])*(p[2]-q[2]);
      if (d > span) span = d;
    }
  }
  span = sqrt(span);
  const double shortest = std::min(box.size[0], std::min(box.size[1], box.size[2]));
  if (span > 0 && shortest < span) {
    char buf[400];
    snprintf(buf, sizeof buf,
             "The search box measures %.0f A across at its narrowest and the "
             "ligand spans %.1f A. The ligand is docked in every orientation, "
             "so most of them do not fit and the pose that scores best may be "
             "the only one that could be tried.",
             shortest, span);
    VerifyFinding f;
    f.level = VerifyFinding::UNSURE;
    f.line = f.lineEnd = line;
    f.check = "boxsize";
    f.message = buf;
    findings.push_back(f);
  }
}


//  Crystal waters and absent hydrogens: facts about the structure, not the
//  deck, and the student's to decide, so a warning and never a refusal
//  (#1442).
void CalcEd::addVinaPrepFinding(const string& deck, vector<VerifyFinding>& findings)
{
  //  Nothing to say about a structure that is not there, or is empty: a note
  //  about an empty receptor would be a finding against nothing.
  if (!p_frag || p_frag->numAtoms() == 0) return;
  //  The editor's structure holds receptor and ligand together, so the deck's
  //  own ligand atoms say which is which; a ligand that has its hydrogens
  //  would otherwise speak for a receptor that has none.  Without a usable
  //  LIGAND_ATOMS there is no way to tell the two sides apart, and a note
  //  that counted the ligand's hydrogens as the receptor's would be wrong.
  ResidueContacts::Box box;
  vector<int> ligand;
  int line = 0;
  if (!vinaDeckBox(deck, p_frag->numAtoms(), box, ligand, line)) return;
  if (ligand.empty() || (int)ligand.size() >= p_frag->numAtoms()) return;
  const string note = DockSetup::preparationNote(*p_frag, ligand);
  if (note.empty()) return;
  VerifyFinding f;
  f.level = VerifyFinding::UNSURE;
  f.line = f.lineEnd = 0;
  f.check = "preparation";
  f.message = note;
  findings.push_back(f);
}


//  A hand edit can leave two of the same ECCE comment in the deck.  Both
//  readers now take the last, but a deck that says two different things is
//  still a mistake worth naming -- silently keeping one of them is how the
//  editor and the job came to disagree in the first place (#1446).
void CalcEd::addVinaDuplicateFinding(const string& deck,
                                     vector<VerifyFinding>& findings)
{
  static const char *const KEYS[3] = {"LIGAND_ATOMS", "RECEPTOR_ATOMS",
                                      "FLEXIBLE_AMIDES"};
  for (int k = 0; k < 3; k++) {
    const string want = string("#| ") + KEYS[k] + "=";
    vector<string> values;
    int last = 0, lineNo = 0;
    string::size_type start = 0;
    while (start <= deck.size()) {
      string::size_type eol = deck.find('\n', start);
      if (eol == string::npos) eol = deck.size();
      const string one = deck.substr(start, eol - start);
      lineNo++;
      start = eol + 1;
      if (one.compare(0, want.size(), want) != 0) continue;
      values.push_back(one.substr(want.size()));
      last = lineNo;
    }
    if (values.size() < 2) continue;
    bool differ = false;
    for (size_t i = 1; i < values.size(); i++)
      if (values[i] != values[0]) differ = true;
    VerifyFinding f;
    f.level = differ ? VerifyFinding::BAD : VerifyFinding::UNSURE;
    f.line = f.lineEnd = last;
    f.check = "duplicate";
    f.message = string("The deck has ") +
      std::to_string((int)values.size()) + " " + KEYS[k] + " lines" +
      (differ ? ", and they do not agree" : "") +
      ".  The last one is used, here \"" + values.back() +
      "\"; the others are ignored.  Delete the lines you do not want.";
    findings.push_back(f);
  }
}


bool CalcEd::verifyInput(vector<VerifyFinding>* out)
{
  if (out) out->clear();
  if (!p_iCalc) return false;

  istream* is = p_iCalc->getDataFile(JCode::PRIMARY_INPUT);
  p_hasInputFile = (is != 0);

  //  A failed generation is a fact about the deck that the checker
  //  script never sees -- it only ever reads what's on disk.  Fold it
  //  in here, as a finding, so the SAME path colours the lamp and
  //  builds the Verify dialog, rather than a second mechanism that
  //  could disagree with this one.
  vector<VerifyFinding> findings;
  if (p_inputGenFailed) {
    VerifyFinding bad;
    bad.level = VerifyFinding::BAD;
    bad.check = "generatorFailed";
    bad.message = "The input generator refused the current settings: " +
                  p_inputGenError + (p_hasInputFile ?
                    "  The deck below is from the last successful "
                    "generation and does not reflect these settings." :
                    "  There is no input file: nothing has ever been "
                    "generated for this calculation.");
    findings.push_back(bad);
  }

  if (!is) {
    //  Unchanged for the plain case: a checker that never ran says
    //  nothing about the deck, so leave the lamp as it was.  But a
    //  known generator failure IS something to say, even with no deck
    //  to check.
    if (findings.empty()) return false;

    if (out) *out = findings;
    setVerifyLight(true, VerifyFinding::BAD,
                   VerifyReportDialog::summary(findings) +
                   ". Click Verify for the detail.");
    return true;
  }

  string text;
  StringConverter::streamToText(*is, text);
  delete is;

  //  How many atoms the calculation thinks it has, so the checker can
  //  compare.  Pass 0 rather than a guess when there is no fragment:
  //  a wrong count here produces a confident and false complaint,
  //  which is the one thing this feature must not do.
  int atoms = 0;
  if (p_frag) atoms = p_frag->numAtoms();

  //  Combination problems the generator reported while still writing
  //  the deck.  Placed on the first deck line holding the anchor, so
  //  the dialog can mark it; 0 (whole file) when it is not there.
  for (size_t w = 0; w < p_inputGenWarnings.size(); w++) {
    VerifyFinding warn;
    warn.level = VerifyFinding::BAD;
    warn.check = "generatorWarning";
    warn.message = p_inputGenWarnings[w].second;
    // A generator note (DeckWriter keeps it as "Note: ...") is advice: shown
    // as "?", it never blocks the launch.
    if (warn.message.compare(0, 6, "Note: ") == 0) {
      warn.level = VerifyFinding::UNSURE;
      warn.message = warn.message.substr(6);
    }
    int lineNo = 1;
    size_t start = 0;
    while (start <= text.size()) {
      size_t eol = text.find('\n', start);
      if (eol == string::npos) eol = text.size();
      if (text.substr(start, eol - start).find(
              p_inputGenWarnings[w].first) != string::npos) {
        warn.line = warn.lineEnd = lineNo;
        break;
      }
      start = eol + 1;
      lineNo++;
    }
    findings.push_back(warn);
  }

  //  Constraints the input leaves out because the run type cannot use them
  //  (#306): said here, since the deck itself cannot show what is missing.
  if (p_constraintCount > 0 &&
      !constraintsUsed()) {
    VerifyFinding note;
    note.level = VerifyFinding::UNSURE;
    note.line = 0;
    note.check = "constraints";
    note.message = constraintNote() + ". They are kept with the structure "
                   "and left out of this input; choose the Geometry run "
                   "type to apply them.";
    findings.push_back(note);
  }

  //  The Vina search box against the structure (#1423), folded in for the
  //  same reason as the generator's own notes above: the checker script is
  //  handed the deck alone, and the deck carries the box and the atom lists
  //  but no coordinates, so it cannot tell a box on the binding site from one
  //  in open space.
  if (p_codeName == "Vina") {
    addVinaBoxFinding(text, findings);
    addVinaBoxSizeFinding(text, findings);
    addVinaPrepFinding(text, findings);
    addVinaDuplicateFinding(text, findings);
  }

  vector<VerifyFinding> checked;
  string error;
  if (InputVerifier::run(text, p_codeName, atoms, checked, error)) {
    findings.insert(findings.end(), checked.begin(), checked.end());
  } else if (findings.empty()) {
    setVerifyLight(false, VerifyFinding::GOOD, error);
    return false;
  }

  if (out) *out = findings;

  const VerifyFinding::Level worst = InputVerifier::worst(findings);
  setVerifyLight(true, worst, VerifyReportDialog::summary(findings) +
                              ". Click Verify for the detail.");
  return true;
}


void CalcEd::setVerifyLight(bool checked, VerifyFinding::Level level,
                            const string& tip)
{
  wxWindow* window = FindWindow(ID_STATICTEXT_CALCED_VERIFY_LIGHT);
  if (!window) return;
  wxStaticText* lamp = wxDynamicCast(window, wxStaticText);
  if (!lamp) return;

  if (!checked) {
    //  Nothing was checked.  Show nothing -- not a green light, and
    //  not a red one either, since a checker that failed to run says
    //  nothing whatever about the deck.
    lamp->SetLabel(wxEmptyString);
    lamp->SetToolTip(wxString(tip.c_str(), wxConvUTF8));
    return;
  }

  //  The glyph differs per level as well as the colour, so the lamp
  //  still carries its meaning to a reader who does not see the
  //  difference between the reds and greens.
  const char* glyph = "\xe2\x97\x8f";          // filled circle
  wxColour colour = ewxThemeColours::statusText(ewxThemeColours::GOOD);
  if (level == VerifyFinding::BAD) {
    glyph = "\xe2\x9c\x95";                     // cross
    colour = ewxThemeColours::statusText(ewxThemeColours::BAD);
  } else if (level == VerifyFinding::UNSURE) {
    glyph = "\xe2\x9a\xa0";                     // warning sign
    colour = ewxThemeColours::statusText(ewxThemeColours::UNSURE);
  }

  lamp->SetLabel(wxString::FromUTF8(glyph));
  lamp->SetForegroundColour(colour);
  lamp->SetToolTip(wxString(tip.c_str(), wxConvUTF8));
  lamp->Refresh();
}


void CalcEd::OnButtonCalcedVerifyClick( wxCommandEvent& event )
{
  if (p_iCalc) {
    try {
      //  DO NOT save first.  Saving regenerates the input file from
      //  the editor's fields, which throws away whatever the user did
      //  in Final Edit -- so a Verify press after a hand edit would
      //  silently destroy the edit and then cheerfully report that
      //  the regenerated deck is fine.  Check the file that is
      //  actually there, and say plainly when the editor has changes
      //  that are not in it.
      vector<VerifyFinding> findings;
      if (!verifyInput(&findings)) {
        p_feedback->setMessage("The input file could not be checked. "
                               "Generate it first, or see the Verify "
                               "light for why.", WxFeedback::WARNING);
      } else {
        istream* is = p_iCalc->getDataFile(JCode::PRIMARY_INPUT);
        string text;
        if (is) {
          StringConverter::streamToText(*is, text);
          delete is;
        }
        //  A stale file is not a wrong file, and must not be reported
        //  as one -- but the user has to know which file they are
        //  looking at.
        if (p_feedback->getEditStatus() == WxFeedback::MODIFIED) {
          VerifyFinding stale;
          stale.level = VerifyFinding::UNSURE;
          stale.line = 0;
          stale.check = "unsaved";
          stale.message = "The editor has changes that are not in this "
                          "file yet. This is the input file as it was "
                          "last generated; save to regenerate it.";
          //  Insert after a generator-failure finding rather than
          //  before it -- that one must stay first, since it is the
          //  more pressing of the two ("at the top" per #187 followup).
          size_t at = 0;
          while (at < findings.size() &&
                 findings[at].check == "generatorFailed")
            at++;
          findings.insert(findings.begin() + at, stale);
        }

        VerifyReportDialog dialog(this, p_codeName, text, findings);
        dialog.ShowModal();
      }
    } catch (EcceException& ex) {
      p_feedback->setMessage(ex.what(), WxFeedback::ERROR);
    }
  }

  event.Skip();
}


void CalcEd::OnButtonCalcedLaunchClick( wxCommandEvent& event )
{
  //  A calculation that is ready but was never saved has no deck yet
  //  (codes without a basis choice never trigger basisMCB's auto-save):
  //  write it now, as Save would, and stop if the generator refuses.
  if (!p_hasInputFile) {
    enableSave();
    doSave();
    verifyInput();
    if (!p_hasInputFile)
      return;
  }

  if (!regenerateIfStructureChanged())
    return;

  //  With the panel already open the button is its Launch button: showing
  //  the panel again would do nothing, e.g. after a launch that failed.
  //  A folded panel is shown, not launched from unseen.
  if (p_setupArea && p_setupArea->launchShown() && !p_setupArea->folded()) {
    if (p_setupArea->launchBusy()) {
      p_feedback->setMessage("A launch is already running.",
                             WxFeedback::INFO);
      return;
    }
    doSave();
    // Cancel in the hand-edit question leaves the edits unsaved: no launch.
    if (p_feedback->getEditStatus() == WxFeedback::MODIFIED)
      return;
    // After the queued notices of this save (a new code or state) reach
    // the panel, so it launches on what was just saved.
    CallAfter([this]() {
      if (!p_setupArea || !p_setupArea->launchShown() ||
          p_setupArea->launchBusy())
        return;
      if (!p_setupArea->launchGo())
        p_feedback->setMessage("Launch is not possible with the Launch "
                               "panel's current settings; check its fields.",
                               WxFeedback::WARNING);
    });
    return;
  }

  ResourceTool *tool =
          ResourceDescriptor::getResourceDescriptor().getTool(LAUNCHER);
  event.SetId(tool->getId());
  OnToolClick(event);
}


/**
 * See CalcEd.H for the full rationale (#GitHub, 2026-09-27).  Asks the
 * calculation itself -- a real WebDAV timestamp comparison, independent
 * of whatever this window's own edit-status bookkeeping believes --
 * whether the structure is newer than the input file, and regenerates
 * when it is, so a stale deck (edited in the Builder viewer while this
 * window stayed open, or simply never regenerated) cannot reach
 * Launch or Final Edit.
 */
bool CalcEd::regenerateIfStructureChanged()
{
  if (!p_iCalc || !p_iCalc->isFragmentNew())
    return true;

  if (p_handEdited) {
    long buttons = wxYES_NO | wxCANCEL | wxICON_QUESTION | wxNO_DEFAULT;
    ewxMessageDialog dialog(this,
        "The chemical structure has changed since this input file was "
        "last generated, but the current input file is a hand edit "
        "(Final Edit) that regenerating it would lose.\n\n"
        "Regenerate the input file from the current structure now?\n"
        "Yes: regenerate it, losing the hand edit.\n"
        "No: launch the hand-edited file unchanged.\n"
        "Cancel: do nothing.",
        "Structure Changed Since Hand Edit", buttons);
    int answer = dialog.ShowModal();
    if (answer == wxID_CANCEL) return false;
    if (answer == wxID_NO) return true;
    // wxID_YES falls through to regenerate, below.
  } else {
    p_feedback->setMessage("The chemical structure has changed since "
            "this input file was last generated.  Regenerating the "
            "input file.", WxFeedback::INFO);
  }

  //  Same refresh-and-regenerate path the JMS "ecce_url_subject"
  //  notification already runs (subjectMCB()) when the Builder is open
  //  on the same calc at the moment the edit is saved.  Calling it
  //  again here is deliberately redundant with that: it is the one
  //  path guaranteed to pick up the new structure even if that
  //  notification was never delivered (CalcEd opened in a separate
  //  session, message missed, this window's context not matched, ...).
  wxCommandEvent dummy;
  subjectMCB(dummy);

  return true;
}


void CalcEd::moveMCB(wxCommandEvent& event)
{
  p_feedback->setContextURL(p_iCalc->getURL());
}


void CalcEd::deleteMCB(wxCommandEvent& event)
{
  freeContext();
}


void CalcEd::basisMCB(wxCommandEvent& event)
{
  enableSave();

  p_basis = p_iCalc->gbsConfig();

  makeRuntypeNoSphericalConsistent();

  updateBasisSetFields();
  enableLaunch();

  // auto-save
  doSave();
}


void CalcEd::codeMCB(wxCommandEvent& event)
{
  restrictSpinByCharge(true);
}


void CalcEd::detailsMCB(wxCommandEvent& event)
{
  //  The Builder's Docking Box Around Selection stores the Vina box with the
  //  calculation (#455).  Only those keys are taken, so unsaved edits of
  //  other details survive; the editor's own Save also lands here, with
  //  nothing different.
  if (!p_iCalc || !p_GUIValues || p_codeName != "Vina") return;
  GUIValues *stored = p_iCalc->guiparams();
  if (!stored) return;
  bool changed = false;
  for (const auto& kv : *stored) {
    if (kv.first.compare(0, 19, "ES.Runtype.Vina.Box") != 0 &&
        kv.first != "ES.Runtype.Docking.LigandAtoms") continue;
    GUIValue *mine = p_GUIValues->get(kv.first);
    const bool same = mine != NULL &&
        mine->getValueAsString() == kv.second->getValueAsString();
    //  Taken whole even when the value matches: an axis the run type dialog
    //  disabled is held but not written, and the deck then falls back to a
    //  20 A cube at the origin (#1367), so the stored entry's flags matter
    //  as much as its value (#1410).
    p_GUIValues->set(kv.first, new GUIValue(*kv.second));
    if (!same) changed = true;
  }
  delete stored;
  if (!changed) return;
  // The Builder reset the state before this message; the state message may
  // not have reached us yet, so lift READONLY here or Save stays disabled.
  if (p_feedback->getEditStatus() == WxFeedback::READONLY) {
    if (p_iCalc->getState() > ResourceDescriptor::STATE_READY) return;
    setEditStatus(WxFeedback::EDIT);
    enableAllFields();
  }
  populateSummaryField("RuntypeSummary");
  //  The box has been placed, so the note that says it has not must go, and
  //  a Runtype Details panel on show is still drawing the old numbers (#1410).
  updateNotes();
  //  Only when a details dialog is already up and done: restarting one that
  //  is still reporting its defaults throws that run away, and the editor
  //  then has no run type values at all.
  if (p_runtypeInitFlag && p_setupArea != NULL &&
      p_setupArea->current() == SetupArea::RUNTYPE)
    startRuntypeApp(false);
  p_feedback->setMessage("The docking box was set in the Builder.  Save to "
                         "write it into the input file.", WxFeedback::WARNING);
  enableSave();
}


//  The box numbers as the run type dialog sends them, before any Save, so
//  the Builder redraws the box while they are typed (#455).
void CalcEd::publishVinaBox() const
{
  if (!p_iCalc || !p_GUIValues || p_codeName != "Vina") return;
  JMSMessage *msg = newMessage();
  msg->addProperty("url", p_iCalc->getURL().toString());
  for (const auto& kv : *p_GUIValues)
    if (kv.first.compare(0, 16, "ES.Runtype.Vina.") == 0 ||
        kv.first == "ES.Runtype.Docking.LigandAtoms")
      msg->addProperty(kv.first, kv.second->getValueAsString());
  publish("ecce_vina_box", *msg);
  delete msg;
}


void CalcEd::launchMCB(wxCommandEvent& event)
{
  enableAllFields();
}


void CalcEd::runtypeMCB(wxCommandEvent& event)
{
}


void CalcEd::spinMCB(wxCommandEvent& event)
{
}


void CalcEd::showOutput()
{
  if (p_setupArea) { p_setupArea->showOutput(); return; }
  // A separate editor window has no Set-up area: the external editor.
  istream *is = p_iCalc ? p_iCalc->getDataFile(JCode::PRIMARY_OUTPUT) : 0;
  if (!is) {
    p_feedback->setMessage("This calculation has no output file yet.",
                           WxFeedback::WARNING);
    return;
  }
  string text;
  StringConverter::streamToText(*is, text);
  delete is;
  WxEditSessionMgr sessionMgr;
  sessionMgr.edit(text, "output", this, true, "Calculation Output");
}


// Terminate while the job is on a machine, Duplicate and Reset once it
// has ended.
void CalcEd::updateResultsBox()
{
  if (!p_resultsRow || !p_terminateBtn) return;
  bool live = false;
  if (p_iCalc) {
    const ResourceDescriptor::RUNSTATE st = p_iCalc->getState();
    live = st == ResourceDescriptor::STATE_SUBMITTED ||
           st == ResourceDescriptor::STATE_RUNNING ||
           st == ResourceDescriptor::STATE_WAITING;
  }
  if (p_terminateBtn->IsShown() != live || p_duplicateBtn->IsShown() == live) {
    p_terminateBtn->Show(live);
    p_duplicateBtn->Show(!live);
    p_rerunBtn->Show(!live);
    p_resultsRow->Layout();
    Layout();
  }
}


string CalcEd::resultsAction(const string& action, const string& answer)
{
  if (!p_iCalc) return "no calculation";
  const string r = InProcessTools::calcAction(action, p_context, answer);
  if (r.compare(0, 2, "no") == 0 || r == "not in the tree" ||
      r.compare(0, 7, "unknown") == 0)
    p_feedback->setMessage("Could not do that from the editor: " + r,
                           WxFeedback::WARNING);
  return r;
}


void CalcEd::stateMCB(wxCommandEvent& event)
{
  if (p_iCalc->getState() > ResourceDescriptor::STATE_READY) {
    setEditStatus(WxFeedback::READONLY);
  } else if (p_feedback->getEditStatus() == WxFeedback::READONLY) {
    // Not from MODIFIED: a state message must not drop unsaved edits.
    setEditStatus(WxFeedback::EDIT);
  }
  enableAllFields();
  if (p_setupArea) p_setupArea->outputStateChanged();
  ToolTabs::refreshStates();
}


void CalcEd::subjectMCB(wxCommandEvent& event)
{
  // Without a code nothing below can be filled in (setup stopped early).
  if (!p_iCalc || !p_code) return;

  // reinitialize fragment(s)
  if (p_frag) {
    delete p_frag;
    p_frag = 0;
  }
  if (p_fullFrag) {
    delete p_fullFrag;
    p_fullFrag = 0;
  }
  p_lostGroupTold = false;

  // I believe the only correct action here can be to blow the models away
  clearESPModel();
  if (p_partialCharge) p_partialCharge->initializeGUI();

  p_frag = p_iCalc->fragment();
  if (p_frag) {

    p_fullFrag = new Fragment(*p_frag);
    if (p_frag->needsExpansion()) {
      expandFragment();
    }
  }
  refreshConstraintCount();

  setSpinMult(p_iCalc->spinMultiplicity(), false);
  restrictSpinByCharge();
  //setContextTheoryRuntype();

  // GDB 7/24/13 runtypes are restricted for single atom systems so
  // make them consistent with the new chemical system
  populateRuntypes();           
  setRuntype(p_lastRuntype);

  updateAllFields();

  // Initialize each dialog separately: a saved calc may hold theory values
  // but no run type values (or vice versa), so one dialog's defaults can
  // still be missing while the other has data.
  //  A dialog not started because its values are already saved counts as
  //  initialized; otherwise the script's "ready" waits for it forever.
  if (isDetailsReady()) {
    if (!hasDetailsValues("ES.Theory")) startTheoryApp(true);
    else p_theoryInitFlag = true;
    if (!hasDetailsValues("ES.Runtype")) startRuntypeApp(true);
    else p_runtypeInitFlag = true;
  }

  // auto-save
  enableSave();
  doSave();
}


void CalcEd::theoryMCB(wxCommandEvent& event)
{
}


void CalcEd::propertyMCB(wxCommandEvent& event)
{
  // this could be an annotation change
  if (p_iCalc->getState() <= ResourceDescriptor::STATE_READY) {
    // auto-save
    enableSave();
    doSave();
  }
  //  The orbitals of an earlier calculation arrive as properties and a file.
  refreshOrbitalGuess();
}


void CalcEd::CreateControls()
{
  p_feedback = new WxFeedback(this);
  p_feedback->setSaveHandler(this);
  mainSizer()->Add(p_notesPanel, 0, wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM, FromDIP(5));
  mainSizer()->Show(p_notesPanel, false);
  //  The height is changed after this layout, not inside it.
  p_notesPanel->Bind(wxEVT_SIZE, [this](wxSizeEvent& ev) {
    ev.Skip();
    if (wrapNotes() && !p_notesGrowing) {
      p_notesGrowing = true;
      CallAfter([this]() { growForNotes(); });
    }
  });
  mainSizer()->Add(p_feedback, 1, wxEXPAND, 0);  // the log takes extra height

  //  Save sits in the button row, a standard button just before Launch.
  wxButton *save = p_feedback->adoptSaveButton(this);
  p_buttonRow->Insert(p_buttonRow->GetItemCount() - 1, save, 0,
                      wxALIGN_CENTER_VERTICAL|wxLEFT|wxRIGHT, 5);

  // After a launch the next step is the job's progress and results.
  p_resultsRow = new wxStaticBoxSizer(wxHORIZONTAL, this, _("Results"));
  wxWindow *rbox = p_resultsRow->GetStaticBox();
  //  The Viewer as the same icon it has on the Organizer toolbar, at the
  //  left.  Own id: the Builder icon can take the Viewer tool's id
  //  (OnToolClick).
  EcceTool *viewer = new EcceTool(rbox,
      ResourceDescriptor::getResourceDescriptor().getTool(CALCVIEWER));
  viewer->SetId(ID_BUTTON_CALCED_VIEWER);
  viewer->SetToolTip(_("Open the Viewer: the job's progress and results"));
  viewer->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    startApp(CALCVIEWER, 0, p_context);
  });
  p_terminateBtn = new wxButton(rbox, ID_BUTTON_CALCED_TERMINATE,
                                _("Terminate..."));
  p_terminateBtn->SetToolTip(_("Stop the job on its machine"));
  p_terminateBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    CallAfter([this]() { resultsAction("terminate", ""); });
  });
  p_duplicateBtn = new wxButton(rbox, ID_BUTTON_CALCED_DUPLICATE,
                                wxString(_("Duplicate")) + wxT(" \u25BE"));
  p_duplicateBtn->SetToolTip(_("Make a new calculation from this one"));
  p_duplicateBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    wxMenu menu;
    const int d = wxWindow::NewControlId(), g = wxWindow::NewControlId(),
              o = wxWindow::NewControlId();
    menu.Append(d, _("Duplicate (Starting Structure)"));
    menu.Append(g, _("Duplicate with Final Geometry"));
    menu.Append(o, _("Duplicate with Final Orbitals"));
    menu.Bind(wxEVT_MENU, [this, d, g](wxCommandEvent& e) {
      const string a = e.GetId() == d ? "duplicate"
                     : e.GetId() == g ? "duplicate-last"
                                      : "duplicate-orbitals";
      CallAfter([this, a]() { resultsAction(a, ""); });
    });
    ewxPopupMenu(p_duplicateBtn, menu, wxPoint(0, p_duplicateBtn->GetSize().y));
  });
  p_rerunBtn = new wxButton(rbox, ID_BUTTON_CALCED_RERUN,
                            _("Reset for Rerun..."));
  p_rerunBtn->SetToolTip(_("Return the calculation to Ready and remove the "
                           "outputs of its run"));
  p_rerunBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    CallAfter([this]() { resultsAction("rerun", ""); });
  });
  p_resultsRow->Add(viewer, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  p_resultsRow->AddStretchSpacer();
  p_resultsRow->Add(p_terminateBtn, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  p_resultsRow->Add(p_duplicateBtn, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  p_resultsRow->Add(p_rerunBtn, 0, wxALIGN_CENTER_VERTICAL|wxALL, 5);
  for (size_t i = 0; i < p_guessColumn->GetItemCount(); i++)
    if (p_guessColumn->GetItem(i)->GetSizer() == p_buttonRow) {
      p_guessColumn->Insert(i + 1, p_resultsRow, 0, wxGROW|wxRIGHT|wxBOTTOM, 5);
      break;
    }
  p_guessColumn->Show(p_resultsRow, false);
  updateResultsBox();

  replaceBuilderButton();
  replaceBasisSetButton();
  createTsControls();

  //  tests/apps/clip_test.py: show Save, which appears with unsaved edits.
  if (getenv("ECCE_CLIP_AUDIT") != 0) {
    wxTimer *timer = ewxWindowTimer(this);   // deleted with the window (#983)
    timer->Bind(wxEVT_TIMER, [this](wxTimerEvent&) {
      p_feedback->setEditStatus(WxFeedback::MODIFIED);
      Layout();
    });
    timer->StartOnce(2000);
  }

  //  Up to 256 ids: a code may give its own quick-pick list (ECCE-QM).
  Connect( ID_BASIS_PICK0, ID_BASIS_PICK0 + 255, wxEVT_COMMAND_MENU_SELECTED,
           wxCommandEventHandler( CalcEd::OnMenuCalcedBasisSetSelected ) );
}


void CalcEd::replaceBuilderButton()
{
  // Hack to support duality of Builders (wx vs motif)
  // Create an EcceTool now to fill the space.  When setContext is called
  // with a valid calculation, we'll determine which Builder is to be 
  // invoked and reset the ID of the EcceTool.
  ResourceDescriptor rd = ResourceDescriptor::getResourceDescriptor();
  ResourceTool *tool = rd.getTool(BUILDER);
  wxWindow *placeHolder = FindWindow(ID_BUTTON_CALCED_BUILDER);
  p_builderTool = new EcceTool(placeHolder->GetParent(), tool);
  Connect( tool->getId(), wxEVT_COMMAND_BUTTON_CLICKED,
           wxCommandEventHandler( CalcEd::OnToolClick ) );

  placeHolder->GetContainingSizer()->Replace(placeHolder, p_builderTool);
  placeHolder->Destroy();
}


void CalcEd::replaceBasisSetButton()
{
  // create our replacement
  ResourceTool *tool =
          ResourceDescriptor::getResourceDescriptor().getTool(BASISTOOL);
  wxWindow *placeholder = FindWindow(ID_BUTTON_CALCED_BASIS_SET);
  p_basisSetTool = new EcceTool(placeholder->GetParent(), tool);
  Connect( tool->getId(), wxEVT_COMMAND_BUTTON_CLICKED,
           wxCommandEventHandler( CalcEd::OnToolClick ) );

  placeholder->GetContainingSizer()->Replace(placeholder, p_basisSetTool);
  placeholder->Destroy();
}


void CalcEd::fixBuilderButtonId()
{
  // The selected code is not stored until Save; the calculation's
  // descriptor can still describe the previous code during a switch.
  ResourceType *descriptor = ResourceDescriptor::getResourceDescriptor().
      getResourceType("virtual_document", "ecceCalculation", p_code->name());
  if (!descriptor) return;
  vector<ResourceTool*> tools = descriptor->getTools();
  vector<ResourceTool*>::iterator tool;
  for (tool = tools.begin(); tool != tools.end(); tool++) {
    string name = (*tool)->getName();
    if (name == BUILDER) {
      break;
    }
  }
  // Keep the existing binding when this descriptor has no Builder.
  if (tool == tools.end()) return;
  Disconnect( p_builderTool->GetId(), wxEVT_COMMAND_BUTTON_CLICKED,
              wxCommandEventHandler( CalcEd::OnToolClick ) );
  p_builderTool->SetId((*tool)->getId());
  Connect( p_builderTool->GetId(), wxEVT_COMMAND_BUTTON_CLICKED,
           wxCommandEventHandler( CalcEd::OnToolClick ) );
}


/**
 * Get currently selected theory category or empty string if none selected.
 */
wxString CalcEd::getTheoryCategory() const
{
  ewxChoice *choice = ((ewxChoice*) FindWindow(ID_CHOICE_CALCED_THEORY));
  int n = choice->GetSelection();
  if (n == wxNOT_FOUND) {
    return wxString();
  } else {
    return ((wxStringClientData*)choice->GetClientObject(n))->GetData();
  }
}


/**
 * Get currently selected theory name or empty string if none selected.
 */
wxString CalcEd::getTheoryName() const
{
  ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_CALCED_THEORY);
  wxString label = choice->GetStringSelection();

  //  Reverse of populateTheories(), which shows name() for every theory
  //  EXCEPT one whose name is literally "None" -- for that it shows
  //  category() instead.
  //
  //  This used to detect that case by comparing the label against the
  //  category, which is a guess, and it is wrong for any code whose
  //  theory NAME EQUALS ITS CATEGORY. Quantum ESPRESSO's is
  //  category="PW" name="PW", so selecting it yielded ("PW", "None") --
  //  a theory that exists in no .edml. Both lookups keyed on it then
  //  fell through to their defaults, which is why QE showed two
  //  unrelated-looking faults at once (reported live 2026-09-22):
  //
  //    * JCode::theoryNeedsBasis() returns true when the theory is not
  //      found, so the Basis Set Tool stayed enabled for a PLANE-WAVE
  //      code, despite needsBasis="false" being set correctly.
  //    * populateRuntypes() found no runtypes for it, so the list came
  //      up empty and CalcEd reported "No runtypes are supported for
  //      the given code/theory combination" -- leaving nothing to edit
  //      and nothing to launch.
  //
  //  Ask the code whether a "None"-named theory in this category
  //  actually exists, rather than inferring it from the label.
  if (p_code) {
    wxString category = getTheoryCategory();
    if (label.IsSameAs(category)) {
      bool hasNoneTheory = false;
      vector<TTheory> *theories = p_code->theories();
      if (theories) {
        vector<TTheory>::iterator it;
        for (it = theories->begin(); it != theories->end(); it++) {
          if (it->name() == "None" && it->category() == category.ToStdString()) {
            hasNoneTheory = true;
            break;
          }
        }
        delete theories;
      }
      if (hasNoneTheory) {
        return "None";
      }
    }
  }

  return label;
}


/**
 * Get currently selected theory.
 * If none selected, theory name and category fields will be empty.
 */
TTheory CalcEd::getTheory() const
{
  return TTheory(getTheoryCategory(), getTheoryName());
}


wxString CalcEd::getRuntypeName() const
{
  return ((ewxChoice*)FindWindow(ID_CHOICE_CALCED_RUNTYPE))
          ->GetStringSelection();
}


/**
 * Returns value of selected runtype's "NoSpherical" value.
 * Will retur false if no runtype is selected, so there is some
 * ambiguity if false is returned.
 */
bool CalcEd::getRuntypeNoSpherical() const
{
  ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_CALCED_RUNTYPE);
  int n = choice->GetSelection();
  return (n != wxNOT_FOUND)
          && ((ewxBoolClientData*)choice->GetClientObject(n))->GetData();
}


TRunType CalcEd::getRuntype() const
{
  return TRunType(getRuntypeName(), getRuntypeNoSpherical());
}


int CalcEd::getOpenShells() const
{
  int ret(0);

  StringConverter::toInt(
          ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_OPEN_SHELLS))
                  ->GetLabel().ToStdString(), ret);

  return ret;
}


bool CalcEd::getUseExpCoeff() const
{
  return ((ewxCheckBox*)FindWindow(ID_CHECKBOX_CALCED_USE_EXPONENTS))
          ->IsChecked();
}


bool CalcEd::getUseIrreducible() const
{
  return ((ewxCheckBox*)FindWindow(ID_CHECKBOX_CALCED_IRREDUCIBLE))
          ->IsChecked();
}


SpinMult::SpinMultEnum CalcEd::getSpinMult() const
{
  return p_spinMult;
}


string CalcEd::getCodeName() const
{
  return p_codeName;
}


/**
 * Persists the given theory choice.
 * If the given theory is not one of the available choices, we try to 
 * intelligently find one that is available.
 * 1) Try the user preference.
 * 2) Try to find the first theory category that matches.
 * 3) If choice list is empty, notify user.
 * 4) If all else fails, just pick the first one in the list.
 *
 * @param[in] value the theory to select
 * @param[in] overrideFlag indicates whether to reset unrestricted theories
 * @return true if the specified theory has been selected,
 *         false if it wasn't found
 */
bool CalcEd::setTheory(const TTheory* value, const bool& overrideFlag)
{
  bool ret = false;

  ewxChoice *choice = (ewxChoice*) FindWindow(ID_CHOICE_CALCED_THEORY);
  wxString lastTheoryName = p_lastTheory.name();
  wxString lastTheoryCategory = p_lastTheory.category();

  bool uTheoryFlag = false;
  if (value && overrideFlag) {
    uTheoryFlag = value->name().find('U') == 0;
  }

  if (!uTheoryFlag && value && choice->SetStringSelection(value->name())) {
    // theory was found based on name and correctly set
    // do nothing (this is Good)
    ret = true;
  }
  else if (!uTheoryFlag && value &&
           choice->SetStringSelection(value->category())) {
    // this is needed for the Amica code, which is a special case because
    // there are only categories and no underlying theory names

    // theory choice was found based on category and correctly set
    // do nothing (this is Good)
    ret = true;
  }
  else {
    // the previous theory is no longer valid
    // now try to auto-select

    wxString theory = wxEmptyString;
    bool rxnFlag = false;
    Resource *parent = EDSIFactory::getResource(p_iCalc->getURL().getParent());
    if (uTheoryFlag || lastTheoryName!="") {
      // no-op: leave theory set to empty string so it falls through to
      // selecting a theory from the current category
    } else if (parent->getApplicationType() ==
                       ResourceDescriptor::AT_REACTION_STUDY) {
      // special STTR logic to set the theory to RDFT (or UDFT if that fails)
      rxnFlag = true;
      theory = "RDFT";
      lastTheoryCategory = "DFT";
    } else {
      // otherwise, try the user preference
      ewxConfig *config = ewxConfig::getConfig("wxcalced.ini");
      config->Read("Theory", &theory, wxEmptyString);
      config->Read("Category", &lastTheoryCategory, wxEmptyString);
      ewxConfig::closeConfig("wxcalced.ini");
    }

    if (theory!=wxEmptyString && choice->SetStringSelection(theory)) {
      // value choice set from prefs or STTR logic
      if (!lastTheoryName.IsEmpty() && !lastTheoryName.IsSameAs("None") &&
          !rxnFlag) {
        p_feedback->setMessage(("Overriding theory " + lastTheoryName
                + " to user preferred theory " + choice->GetStringSelection()
                + ".").ToStdString(), WxFeedback::WARNING);
      }
    } else {
      // could not set theory from preferences, now try to find same category
      size_t n;
      wxString category;
      for (n = 0; n < choice->GetCount(); n++) {
        category = ((wxStringClientData*)choice->GetClientObject(n))->GetData();
        if (category.IsSameAs(lastTheoryCategory)) {
          break;
        }
      }
      if (n < choice->GetCount()) {
        // we found a theory in the same category
        choice->SetSelection(n);
        if (!lastTheoryName.IsEmpty() && !lastTheoryName.IsSameAs("None")) {
          // check if it's really the same theory as before
          if (lastTheoryName == choice->GetStringSelection()) {
            ret = true;
          } else {
            p_feedback->setMessage(("Overriding theory " + lastTheoryName
                    + " to " + choice->GetStringSelection() + ".").ToStdString(),
                    WxFeedback::WARNING);
          }
        }
      }
      else {
        // could not find theory in same category, either because we removed
        // all theories from the list or we just didn't find it
        if (choice->IsEmpty()) {
          // we removed all theories
          choice->SetSelection(wxNOT_FOUND);
          p_feedback->setMessage("The current spin/theory combination is "
                  "not supported.", WxFeedback::ERROR);
        } else {
          // we give up, just pick the first one in the list...
          choice->SetSelection(0);
          if (!lastTheoryName.IsEmpty() && !lastTheoryName.IsSameAs("None")) {
            p_feedback->setMessage(("Overriding theory " + lastTheoryName
                    + " to " + choice->GetStringSelection() + ".").ToStdString(),
                    WxFeedback::WARNING);
          }
        }
      }
    }
  }

  // now that we found a theory and set it, remember it for later
  p_lastTheory = getTheory();

  return ret;
}


bool CalcEd::setRuntype(const TRunType& value)
{
  bool ret = false;

  ewxChoice *choice = (ewxChoice*) FindWindow(ID_CHOICE_CALCED_RUNTYPE);
  wxString lastRuntypeName = p_lastRuntype.name();

  if (choice->SetStringSelection(value.name())) {
    // value choice was correctly set, do nothing
    ret = true;
  }
  else {
    // the previous runtype is no longer valid
    // now try to auto-select
 
    wxString runtype = wxEmptyString;
    bool rxnFlag = false;
    Resource *parent = EDSIFactory::getResource(p_iCalc->getURL().getParent());
    if (parent->getApplicationType()==ResourceDescriptor::AT_REACTION_STUDY) {
      // special STTR logic to set the runtype to GeoVib or Geometry for
      // codes not supporting GeoVib (GAMESS-UK)
      rxnFlag = true;
      runtype = "GeoVib";
      lastRuntypeName = "Geometry";
    } else {
      // otherwise, try the user preference first
      ewxConfig *config = ewxConfig::getConfig("wxcalced.ini");
      config->Read("Runtype", &runtype, wxEmptyString);
      ewxConfig::closeConfig("wxcalced.ini");
    }

    if (runtype!=wxEmptyString && choice->SetStringSelection(runtype)) {
      // value choice set from prefs or STTR logic
      if (!lastRuntypeName.IsEmpty() && !rxnFlag) {
        p_feedback->setMessage(("Overriding runtype " + lastRuntypeName
                + " to user preferred runtype " + choice->GetStringSelection()
                + ".").ToStdString(), WxFeedback::WARNING);
      }
    } else if (lastRuntypeName!=wxEmptyString &&
               choice->SetStringSelection(lastRuntypeName)) {
      // value choice set from STTR logic
      if (p_lastRuntype.name()!="" && !rxnFlag) {
        p_feedback->setMessage(("Overriding runtype " + p_lastRuntype.name()
                + " to user preferred runtype " + choice->GetStringSelection()
                + ".").ToStdString(), WxFeedback::WARNING);
      }
    } else {
      // could not set value from user preferences
      // is the list empty or could we just not find it?
      if (choice->IsEmpty()) {
        // list is empty
        choice->SetSelection(wxNOT_FOUND);
        p_feedback->setMessage("No runtypes are supported for the given "
                "code/theory combination.", WxFeedback::ERROR);
      } else {
        // we give up, just pick the first in the list...
        choice->SetSelection(0);
        if (!lastRuntypeName.IsEmpty()) {
          p_feedback->setMessage(("Overriding runtype " + lastRuntypeName
                  + " to " + choice->GetStringSelection() + ".").ToStdString(),
                  WxFeedback::WARNING);
        }
      }
    }
  }

  // now that we found a runtype and set it, remember it for later
  p_lastRuntype = getRuntype();

  return ret;
}


void CalcEd::setOpenShells(const int& value)
{
  string valueString = StringConverter::toString(value);
  ewxStaticText *text =
          (ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_OPEN_SHELLS);
  text->SetLabel(valueString);
  text->Show(value >= 0 && usesChargeAndSpin());
}


void CalcEd::setUseExpCoeff(const bool& value)
{
  ((ewxCheckBox*)FindWindow(ID_CHECKBOX_CALCED_USE_EXPONENTS))
          ->SetValue(value);
}


bool CalcEd::getUseSymmetry() const
{
  if (p_GUIValues != (GUIValues*)0) {
    GUIValue *value = p_GUIValues->get("ES.Theory.UseSymmetry");
    if (value != (GUIValue*)0) {
      return value->getValueAsInt() != 0;
    }
  }
  //  No stored choice: on.
  return true;
}


void CalcEd::setUseSymmetry(const bool& value)
{
  wxWindow *box = FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY);
  if (box != 0) ((ewxCheckBox*)box)->SetValue(value);
  storeUseSymmetry(value);
}


void CalcEd::storeUseSymmetry(const bool& value)
{
  if (p_GUIValues == (GUIValues*)0) return;

  //  WRITTEN WHETHER OR NOT IT WAS TOUCHED.
  //
  //  ai.gauss16 tests "$useSymmetry == 0", and an absent key is undef,
  //  which is 0 -- so a calculation that never stored the choice got
  //  NoSymm no matter what any dialog's default said.  That is why
  //  flipping the dialog default alone was not enough: the theory
  //  dialog has to be opened before it writes anything.
  GUIValue *entry = p_GUIValues->get("ES.Theory.UseSymmetry");
  if (entry == (GUIValue*)0) {
    entry = new GUIValue();
    entry->m_key = "ES.Theory.UseSymmetry";
    entry->m_type = "toggle_input";
    entry->m_sensitive = true;
    entry->m_write = true;
    p_GUIValues->set("ES.Theory.UseSymmetry", entry);
  }
  entry->setValue(value ? 1 : 0);
}


bool CalcEd::useSymmetryBox() const
{
  wxWindow *box = FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY);
  return box != 0 ? ((ewxCheckBox*)box)->IsChecked() : getUseSymmetry();
}


//  Whether the details dialogs have supplied values under prefix.  The
//  "Use symmetry" key is this page's own and is stored whenever a molecule
//  is shown, so it does not count.
bool CalcEd::hasDetailsValues(const string& prefix) const
{
  if (p_GUIValues == (GUIValues*)0) return false;
  for (GUIValues::const_iterator it = p_GUIValues->begin();
       it != p_GUIValues->end(); ++it) {
    //  The docking box comes from the Builder, not from the run type dialog
    //  (#1410), so it must not stand for the dialog's own defaults: counting
    //  it leaves a calculation with a box and nothing else of its run type.
    if (it->first.compare(0, 19, "ES.Runtype.Vina.Box") == 0 ||
        it->first == "ES.Runtype.Docking.LigandAtoms") continue;
    if (it->first != "ES.Theory.UseSymmetry" &&
        it->first.compare(0, prefix.size(), prefix) == 0)
      return true;
  }
  return false;
}


//  A details dialog sends its fields as ES.Theory.* / ES.Runtype.* values, so
//  a theory/run type whose dialog has nothing to show reports none.  This is
//  the one check both the button enable and the click handler share (#676).
bool CalcEd::theoryDetailsAvailable() const
{
  return hasDetailsValues("ES.Theory");
}

bool CalcEd::runtypeDetailsAvailable() const
{
  return hasDetailsValues("ES.Runtype");
}


void CalcEd::OnCheckboxCalcedUseSymmetryClick( wxCommandEvent& event )
{
  wxWindow *box = FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY);
  if (box != 0) storeUseSymmetry(((ewxCheckBox*)box)->IsChecked());
  showGeomEditor();   // the note says why the box is off

  //  IT IS A CHANGE TO THE CALCULATION, so say so.
  //
  //  Without this the calculation was never marked modified, so no
  //  Save appeared and there was no way to write the new input:
  //  ticking the box changed the stored value and nothing else, and
  //  "Regenerate input file" does not help because the editor does
  //  not believe anything has changed. Every other control on this
  //  panel does the same thing -- see the exponents checkbox.
  enableSave();

  event.Skip();
}


void CalcEd::setUseIrreducible(const bool& value)
{
  ((ewxCheckBox*)FindWindow(ID_CHECKBOX_CALCED_IRREDUCIBLE))
          ->SetValue(value);
}


/**
 * Persists the given spin choice as part of the GUI.
 * If the given spin is not one of the available choices, we try to 
 * intelligently find one that is available by:
 * 1) Just pick the first one in the list (singlet or doublet).
 *
 * @return true if the specified spin has been selected,
 *         false if it wasn't found
 */
bool CalcEd::setSpinMult(const SpinMult::SpinMultEnum& value,
                         const bool& reportFlag)
{
  bool ret = false;
  int spinval = (int)value;
  if (p_fullFrag) {
    if (spinval > 0) {
      if (spinval-1 <= p_fullFrag->numElectrons()) {
        if (p_fullFrag->numElectrons() % 2 == (spinval - 1) % 2) {
          ret = true;
        } else if (reportFlag) {
          if (p_fullFrag->numElectrons() % 2 == 0) { 
            p_feedback->setMessage("The selected spin multiplicity is not "
                  "allowed for an even number of electrons.", WxFeedback::ERROR);
          } else {
            p_feedback->setMessage("The selected spin multiplicity is not "
                  "allowed for an odd number of electrons.", WxFeedback::ERROR);
          }
        }
      } else if (reportFlag) {
        p_feedback->setMessage("The selected spin multiplicity exceeds the "
                    "total number of electrons.", WxFeedback::ERROR);
      }
    } else if (reportFlag) {
      p_feedback->setMessage("Invalid spin multiplicity entered.",
                             WxFeedback::ERROR);
    }
  }

  ewxComboBox *combo = (ewxComboBox*) FindWindow(ID_COMBOBOX_CALCED_SPIN_MULT);

  if (ret) {
    combo->SetValue(SpinMult::toString(value));
    p_spinMult = value;
  }
  else {
    // auto-select spin based on first available item
    combo->SetSelection(0);
    p_spinMult = SpinMult::toSpinMult(combo->GetString(0).ToStdString());
  }

  // footprints 1530, needs to be set regardless
  setOpenShells(getSpinMult() - 1);

  return ret;
}


/**
 * Set theory choices based on application code.
 * This function clears the current theory selection.
 * Will not perform without an application code set.
 */
void CalcEd::populateTheories()
{
  ewxChoice *choice = (ewxChoice*) FindWindow(ID_CHOICE_CALCED_THEORY);
  choice->SetSelection(wxNOT_FOUND);
  choice->Clear();
  if (p_code) {
    vector<TTheory> *theories = p_code->theories();
    vector<TTheory>::iterator it;
    for (it = theories->begin(); it != theories->end(); it++) {
      if (it->name() != "None") {
        choice->Append(it->name(), new wxStringClientData(it->category()));
      } else {
        choice->Append(it->category(), new wxStringClientData(it->category()));
      }
    }
    delete theories;
  }
}


/**
 * Set runtype choices based on the currently selected theory.
 * This function clears the current runtype selection.
 * Will not perform without a valid code and theory set.
 */
void CalcEd::populateRuntypes()
{
  ewxChoice *choice = (ewxChoice*) FindWindow(ID_CHOICE_CALCED_RUNTYPE);
  choice->SetSelection(wxNOT_FOUND);
  choice->Clear();
  if (p_code) {
    // as per Robert Shroll's and Bruce's comments
    // Geometry, Vibration, and GeoVib should be disabled if the 
    // chemical system contains a single atom
    TTheory theory = getTheory();
    vector<TRunType> *runTypes = p_code->runTypes(&theory);
    vector<TRunType>::iterator it;
    //  QST, NEB-TS and Two Ends need a reactant picked through TS Search; without one
    //  only an imported job's own run type still shows.
    string current;
    if (p_iCalc) current = p_iCalc->runtype().name();
    for (it = runTypes->begin(); it != runTypes->end(); it++) {
      const bool tsRun = tsEndsOf(it->name()) != TS_ENDS_NONE;
      if (tsRun && !p_tsSource && it->name() != current)
        continue;
      if (p_tsSource && !tsRun)
        continue;
      if (p_frag && p_frag->numAtoms() > 1)
        choice->Append(it->name(), new ewxBoolClientData(it->noSpherical()));
      else if (it->name() != "Geometry"
            && it->name() != "Vibration"
            && it->name() != "GeoVib"
            && it->name() != "Transition State (Opt-TS)"
            && it->name() != "IRC"
            && !tsRun)
        choice->Append(it->name(), new ewxBoolClientData(it->noSpherical()));
    }
    delete runTypes;
  }
}


/**
 * Set spin choices based on number of electrons in full fragment.
 * This function clears the current spin selection.
 * Will not perform without a valid full fragment set.
 */
void CalcEd::populateSpinMultiplicities()
{
  ewxComboBox *combo = (ewxComboBox*) FindWindow(ID_COMBOBOX_CALCED_SPIN_MULT);
  combo->SetSelection(wxNOT_FOUND);
  combo->Clear();
  if (p_fullFrag) {
    size_t spin;
    if (p_fullFrag->numElectrons() % 2 == 0) {
      spin = SpinMult::singlet;
    } else {
      spin = SpinMult::doublet;
    }
    for (; spin <= SpinMult::nontet; spin += 2) {
      combo->Append(SpinMult::toString((SpinMult::SpinMultEnum)spin));
    }
  }
}


void CalcEd::populateSummaryFields()
{
  populateSummaryField("TheorySummary");
  populateSummaryField("RuntypeSummary");
}


void CalcEd::populateSummaryField(const string& summaryType)
{
  string topLabel("");
  bool toggleSet(false), noDefault(false);
  vector<string> keys, labels;

  GUIValue *guival(NULL);
  string label(""), value(""), unitstr("");
  //bool labFlag(false), togTrue(false);

  wxFlexGridSizer *sizer;
  if (summaryType == "TheorySummary") {
    sizer = p_theoryDetailsSizer;
  } else if (summaryType == "RuntypeSummary") {
    sizer = p_runtypeDetailsSizer;
  } else {
    return; // bad, so bail
  }
  sizer->Clear(true);
  sizer->Layout();
  //  No SetSizeHints(this) here: this sizer is a small part of the window,
  //  and just emptied it made the whole window shrink to a title bar until
  //  refit() at the end of the update.
  // A gap between label and value: a long label ("SCF Conv. Algorithm")
  // otherwise runs into its value.
  sizer->SetHGap(FromDIP(8));

  if (p_code && p_GUIValues) {
    SummaryIterator *it = p_code->getSummaryIterator(summaryType);
    while (it->next(topLabel, toggleSet, noDefault, keys, labels)) {
      bool isNested = !topLabel.empty();
      int count = 0;
      // Go through all key/values and make sure at least one gets
      // displayed before outputting the top label
      for (size_t i = 0; i < keys.size(); i++) {
        if ((guival = p_GUIValues->get(keys[i]))
                && guival->m_sensitive
                && (!noDefault || (noDefault && guival->m_write))) {
          if (toggleSet) {
            if (guival->m_type == "toggle_input" && guival->getValueAsInt()) {
              count++;
            }
          } else {
            count++;
          }
        }
      }
      //  A group heading ("SCF Convergence-") goes in front of each label
      //  ("SCF Conv. Density") instead of on a line of its own; the full
      //  text is the tooltip.  A toggle group keeps its heading line.
      if (isNested && toggleSet && count > 0) {
        sizer->Add(new ewxNonBoldLabel(clientParent(), wxID_ANY, topLabel), 0, 0, 0);
        sizer->AddSpacer(1);
      }
      for (size_t i = 0; i < keys.size(); i++) {
        if ((guival = p_GUIValues->get(keys[i]))
                && guival->m_sensitive
                && (!noDefault || (noDefault && guival->m_write))) {
          if (guival->m_type == "toggle_input") {
            value = guival->getValueAsInt() ? "true" : "false";
          } else {
            value = guival->getValueAsString();
          }
          if (toggleSet) {
            if (value == "true") {
              sizer->Add(new ewxStaticText(clientParent(), wxID_ANY, labels[i]),
                         0, isNested ? wxLEFT : 0, isNested ? FromDIP(12) : 0);
              sizer->AddSpacer(0);
            }
          } else {
            wxString full = wxString::FromUTF8(labels[i]);
            wxString shown = full;
            if (isNested) {
              wxString head = wxString::FromUTF8(topLabel);
              if (head.EndsWith("-")) head.RemoveLast();
              full = head + " " + full;
              shown = full;
              shown.Replace("Convergence", "Conv.");
            }
            ewxNonBoldLabel *lab = new ewxNonBoldLabel(clientParent(), wxID_ANY, shown);
            if (shown != full) lab->SetToolTip(full);
            sizer->Add(lab, 0, wxRIGHT, 0);
            wxSizer *valSizer = new wxBoxSizer(wxHORIZONTAL);
            valSizer->Add(new ewxStaticText(clientParent(), wxID_ANY, value),
                          0, wxLEFT, 2);
            valSizer->Add(new ewxNonBoldLabel(clientParent(), wxID_ANY,
                                              details::shownUnit(guival->m_units)),
                          0, wxLEFT, 2);
            sizer->Add(valSizer, 0, 0, 0);
          }
        }
      }
      
      keys.clear();
      labels.clear();
    }
    delete it;
  }

  p_theoryDetailsSizer->Layout();
  p_runtypeDetailsSizer->Layout();
  p_detailsBox->GetContainingSizer()->Layout();
  refit();
  // The summary arrives from the details dialog after the theory change's
  // hold has ended; without a full layout and repaint, wxMSW keeps the old
  // button row's pixels where the shorter summary used to end (#294).
  mainSizer()->Layout();
  Refresh(true);
}


/**
 * Clears both theory and runtype details changes.
 */
void CalcEd::resetTheoryDetails()
{
  //  The details dialogs go back to their defaults; the "Use symmetry"
  //  tick on this page does not.  Without its key the generators read
  //  "off" and write NoSymm/noautosym under a ticked box.
  bool useSymmetry = useSymmetryBox();
  if (p_GUIValues) {
    delete p_GUIValues;
  }
  p_GUIValues = new GUIValues();
  p_runtypeEdited = false;
  storeUseSymmetry(useSymmetry);

  if (!p_startUp) {
    startTheoryApp(true);
    startRuntypeApp(true);
  }
}


/**
 * Clear runtype details changes.
 */
void CalcEd::resetRuntypeDetails()
{
  if (p_GUIValues) {
    p_GUIValues->deletePrefix("ES.Runtype");
    syncTsKeys();
    updateNotes();
  }

  if (!p_startUp) {
    // A warning only when there was something to lose.
    if (p_runtypeEdited)
      p_feedback->setMessage("Changing the runtype overrides all runtype detail "
              "field changes.", WxFeedback::WARNING);
    else
      p_feedback->setMessage("The runtype details are the defaults of " +
                             getRuntypeName().ToStdString() + ".",
                             WxFeedback::INFO);
    p_runtypeEdited = false;
    startRuntypeApp(true);
  }
}


/**
 * Close details dialogs and give a warning about possible theory/runtype
 * inconsistencies.
 */
void CalcEd::resetMinorDetails()
{
  p_feedback->setMessage("Check detail fields since changing the chemical "
          "system, spin multiplicity, or theory can make the current values "
          "invalid.", WxFeedback::WARNING);

  closeTheoryApp(true);
  closeRuntypeApp(true);
}


/**
 * Repopulate spin choices and reselect current spin.
 * Spin is populated based on the number of electrons in the current fragment.
 * If our previously selected spin is not found in the new list of choices,
 * we pick a new spin intelligently and inform the user.
 *
 * @param[in] force ignored but passed through to restrictTheoriesBySpin
 */
void CalcEd::restrictSpinByCharge(const bool& force)
{
  SpinMult::SpinMultEnum spinMult = getSpinMult();
  populateSpinMultiplicities();
  if (!setSpinMult(spinMult, false)) {
    // spin overridden due to incompatibility
    if (spinMult != SpinMult::unknown) {
      p_feedback->setMessage(("Overriding spin "
              + SpinMult::toString(spinMult) + " to "
              + SpinMult::toString(getSpinMult()) + ".").c_str(),
              WxFeedback::WARNING);
    }
    restrictTheoriesBySpin(force);
  }
}


/**
 * Repopulate theory choices and remove those that are inappropriate for the
 * current spin/open shell selection.
 */
void CalcEd::restrictTheoriesBySpin(const bool& force)
{
  /* The following code really only applies to Amica calculations.
   * Truth is, it doesn't hurt anything to execute ::restrictTheoriesBySpin
   * even for Amica calcs, since it's just a long no-op.  Also, it turns out
   * the ::populateTheories() called below is needed during startup anyway.
   * The code is included here because similar logic was in the old calced.
  // This only applies to theories with names implying restricted/unrestricted.
  // Skip this method if there are only theory categories.
  if (p_code) {
    vector<TTheory> *theories = p_code->theories();
    vector<TTheory>::iterator it;
    for (it = theories->begin(); it != theories->end(); it++) {
      if (it->name() != "None") {
        break;
      }
    }
    bool hasOnlyTheoryCategories = (it == theories->end());
    delete theories;
    if (hasOnlyTheoryCategories) return;
  }
  */

  ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_CALCED_THEORY);

  // we need to restore all theories for the code before removing them
  // otherwise we'd only get shorter and shorter lists of theories
  populateTheories();

  SpinMult::SpinMultEnum spinMult = getSpinMult();
  int openShells = getOpenShells();

  if (spinMult == SpinMult::singlet && openShells == 0) {
    // remove restricted open shell (RO) theories
    // remove UMP5* for closed shell systems
    for (size_t i = 0; i < choice->GetCount(); /*i++*/) {
      string name = choice->GetString(i).ToStdString();
      if (name.find("RO") == 0 || name.find("UMP5") == 0) {
        choice->Delete(i);
      } else {
        i++;
      }
    }
  } else if ((int)spinMult-1 == openShells) {
    // remove restricted spin theories
    for (size_t i = 0; i < choice->GetCount(); /*i++*/) {
      string name = choice->GetString(i).ToStdString();
      if (name.find('R') == 0 && name.find('O') != 1) {
        choice->Delete(i);
      } else {
        i++;
      }
    }
  } else { // below the diagonal
    // remove restricted, unrestricted, restricted open shell spin theories
    for (size_t i = 0; i < choice->GetCount(); /*i++*/) {
      string name = choice->GetString(i).ToStdString();
      // RO handled by first (R)
      if (name.find('R') == 0 || name.find('U') == 0) {
        choice->Delete(i);
      } else {
        i++;
      }
    }
  }

  // try to restore last theory
  wxString lastTheoryName = p_lastTheory.name();
  if ((!p_startUp && !setTheory(&p_lastTheory, true)) || force) {
    if (!lastTheoryName.IsEmpty() && !lastTheoryName.IsSameAs("None")) {
      p_feedback->setMessage("Changing the theory level overrides all detail "
              "field changes.", WxFeedback::WARNING);
    }
    doTheoryChange();
  }
}


/**
 * Check that the calculation has an associated and valid application code.
 * It's an error if there isn't one since the code is established at
 * the time of calculation creation.
 * Also check that we have appropriate parsers for the given application code.
 */
bool CalcEd::isValidCode(const JCode* code)
{
  bool ret = false;

  if (!code) {
    p_feedback->setMessage("Calculation does not have an application code "
            "associated.", WxFeedback::ERROR);
    ret = false;
  } else {
    string inputGeneratorString, templateString;
    code->get_string("InputGenerator", inputGeneratorString);
    code->get_string("Template", templateString);
    ret = (!inputGeneratorString.empty() && !templateString.empty());
    if (!ret) {
      p_feedback->setMessage("Code not supported by Electronic Structure "
              "Editor.  This could be due to an error in the codecap files.",
              WxFeedback::ERROR);
    }
  }

  return ret;
}


bool CalcEd::isDetailsReady() const
{
  return p_frag && !p_frag->containsNubs();
}

bool CalcEd::theoryNeedsBasis() const
{
  if (!p_code) return true;
  TTheory theory = getTheory();
  return DeckWriter::needsBasis(p_code, &theory, p_GUIValues);
}


/**
 * A theory detail can decide whether a basis set is needed at all.
 */
void CalcEd::theoryMethodChanged()
{
  // The Basis Set button still shows what the last method needed.
  if (p_frag && theoryNeedsBasis() != p_basisSetTool->IsEnabled())
    updateBasisSetFields();
  else
    refreshBasisSetFields();
  if (p_theoryInitFlag && p_runtypeInitFlag) enableLaunch();
}

/**
 * True when this code cannot run without a unit cell and the structure
 * does not have one.
 *
 * Declared per code as <RequiresPeriodic>true</RequiresPeriodic> in its
 * .edml. JCode::getValue() is a generic getElementsByTagName lookup, so
 * this needed no parser change -- and being declarative keeps the
 * knowledge next to the code it describes rather than hardcoded here.
 *
 * Quantum ESPRESSO is the case that motivated it: pw.x is a plane-wave
 * code and cannot run on a non-periodic structure at all. ai.qe already
 * refused loudly, naming the Builder's "Periodic Builder" panel -- but
 * only at input-generation time, which is after the user has set up the
 * whole calculation. Reported live as "drawing a molecule doesn't do
 * anything when it comes to creating a periodic system" and "Launch
 * doesn't do anything".
 */
bool CalcEd::requiresMissingCell() const
{
  return DeckWriter::missingCell(p_code, p_frag);
}


bool CalcEd::isReady() const
{
  if (p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED) return false;
  if (!DeckWriter::refusesReduced(p_code, p_frag, p_fullFrag).empty())
    return false;
  // One rule with the Organizer's Duplicate, which applies it to stored data.
  TTheory theory = getTheory();
  if (p_GUIValues)
    return DeckWriter::setupComplete(p_frag, p_basis, p_code, &theory,
                                     p_GUIValues);
  // While the calculation is being opened the details are still the stored ones.
  std::unique_ptr<GUIValues> stored(p_iCalc->guiparams());
  return DeckWriter::setupComplete(p_frag, p_basis, p_code, &theory,
                                   stored.get());
}


/**
 * A code with a basisSetDefault in its .edml starts every calculation with
 * that basis set, so a student has nothing to choose to get a working setup.
 */
void CalcEd::applyDefaultBasis()
{
  if (p_basis || !p_code || !p_frag || !p_iCalc || !theoryNeedsBasis()) return;
  if (p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED) return;
  string name = p_code->getBasisSetDefault();
  if (name.empty()) return;

  EDSIServerCentral central;
  EDSIGaussianBasisSetLibrary gbsFactory(central.getDefaultBasisSetLibrary());
  p_basis = gbsFactory.simpleLookup(name.c_str(), p_frag->uniqueTagStr().c_str());
  TTheory theory = getTheory();
  GBSRules::autoOptimize(p_basis, p_code, &theory);
  makeRuntypeNoSphericalConsistent();
  enableSave();
}


/**
 * For a code that only offers its quick-pick basis sets (ECCE-QM): which
 * elements of the molecule the chosen basis has no functions for, in words
 * a student can act on.
 */
string CalcEd::uncoveredElementsMessage() const
{
  if (!p_basis || !p_code || p_code->getBasisSetPicks().empty()) return "";

  set<string> missing;
  for (TGBSConfig::iterator it = p_basis->begin(); it != p_basis->end(); ++it) {
    const TGBSGroup *group = it->second;
    if (group == NULL) continue;
    TGBSConfigTags tags(it->first.c_str());
    vector<const TGaussianBasisSet*> *sets = group->getOrbitalGBSList();
    for (size_t i = 0; i < tags.size(); i++) {
      bool covered = (sets != 0 && !sets->empty());
      if (sets) {
        for (size_t j = 0; j < sets->size(); j++) {
          if ((*sets)[j]->p_contractions.find(tags[i]) == (*sets)[j]->p_contractions.end()) {
            covered = false;
          }
        }
      }
      if (!covered) missing.insert(tags[i]);
    }
    delete sets;
  }

  if (missing.empty()) return "";
  string msg = "The basis set " + p_basis->name() + " has no functions for ";
  for (set<string>::const_iterator e = missing.begin(); e != missing.end(); ++e)
    msg += (e == missing.begin() ? "" : ", ") + *e;
  msg += ", which is in this molecule.  Choose another basis set from the "
         "Basis Set menu, or another molecule.";
  return msg;
}


/**
 * For a code that only offers its quick-pick basis sets (ECCE-QM): which
 * elements of the molecule the chosen basis carries a core potential for.
 * Called before ICalcUtils::makeConsistent() drops the ECP the code cannot
 * use, so the warning can name the elements before launch.
 */
string CalcEd::ecpElementsMessage() const
{
  if (!p_basis || !p_code || p_code->getBasisSetPicks().empty()) return "";

  set<string> ecp;
  for (TGBSConfig::iterator it = p_basis->begin(); it != p_basis->end(); ++it) {
    const TGBSGroup *group = it->second;
    if (group == NULL) continue;
    TGBSConfigTags tags(it->first.c_str());
    const TGaussianBasisSet *ecpSet = group->ecp();
    if (!ecpSet) continue;
    for (size_t i = 0; i < tags.size(); i++) {
      if (ecpSet->p_contractions.find(tags[i]) != ecpSet->p_contractions.end()) {
        ecp.insert(tags[i]);
      }
    }
  }

  if (ecp.empty()) return "";
  string msg = "The basis set " + p_basis->name() + " uses a core potential for ";
  for (set<string>::const_iterator e = ecp.begin(); e != ecp.end(); ++e)
    msg += (e == ecp.begin() ? "" : ", ") + *e;
  msg += ", which ECCE-QM does not have, so the input for this basis set "
         "cannot be written.  Choose another basis set from the Basis Set menu "
         "or the Basis Set button's panel, or another molecule.";
  return msg;
}


bool CalcEd::isGbsValid()
{
  bool ret = true;

  ErrMsg errors;
  errors.flush();

  TTheory theory = getTheory();

  if (p_frag && p_basis && p_code && !theory.name().empty()) {
    // makeConsistent() drops an ECP the code cannot use, so name the
    // elements that would lose one first; the warning must not block launch.
    string ecpWarning = ecpElementsMessage();

    string atomNote;
    bool consistent = ICalcUtils::makeConsistent(p_frag, p_basis, p_code,
                                                 &theory, &atomNote);
    if (!consistent) {
      if (errors.count() > 0) {
        p_feedback->setMessage(errors.messageText(errors.last()),
                               WxFeedback::WARNING);
      }
    }
    errors.flush();

    string uncovered = uncoveredElementsMessage();
    if (!uncovered.empty()) {
      p_feedback->setMessage(uncovered, WxFeedback::ERROR);
      ret = false;
    } else if (!atomNote.empty()) {
      p_feedback->setMessage(atomNote, WxFeedback::WARNING);
    } else if (!ecpWarning.empty()) {
      p_feedback->setMessage(ecpWarning, WxFeedback::WARNING);
    } else if (!GBSRules::isComplete(p_frag, p_basis, p_code, &theory)) {
      p_feedback->setMessage("The selected configuration doesn't cover all "
              "elements in the chemical system.  Use the Basis Set button to "
              "complete the coverage.", WxFeedback::ERROR);
      ret = false;
    } else {
      if (errors.count() > 0) {
        p_feedback->setMessage(errors.messageText(errors.last()),
                               WxFeedback::WARNING);
      }
      errors.flush();
    }
    errors.flush();
  }

  return ret;
}


// Freezes the window that holds the controls: the page when in a tab (the
// frame holds nothing then, and thawing it repaints nothing).
struct CalcEd::UpdateHold {
  CalcEd *ed;
  wxWindow *held;
  explicit UpdateHold(CalcEd *e) : ed(e), held(e->clientParent())
  {
    held->Freeze();
    ed->p_holdDepth++;
  }
  ~UpdateHold() {
    if (--ed->p_holdDepth == 0 && ed->p_refitPending) {
      ed->p_refitPending = false;
      ed->refit();
    }
    held->Thaw();
#ifdef __WXMSW__
    ::RedrawWindow((HWND)held->GetHWND(), NULL, NULL,
                   RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN);
#endif
  }
};


// The window takes its content's size once the fields are filled; while a
// context is set up (p_startUp) each section only lays itself out, or the
// window is resized once per section.
void CalcEd::refit()
{
  if (p_startUp) return;
  if (p_holdDepth > 0) {
    p_refitPending = true;
    return;
  }
  if (ToolTabs::hosts(this)) {
    // The tab's scroller takes the sizer's minimum as its virtual size.
    ToolTabs::layout(this);
    return;
  }
  mainSizer()->SetSizeHints(this);
  fitToScreen();
  //  On a scaled display the content outgrows the window and scrolls; the
  //  Settings box must be in view when a calculation opens, but later
  //  refits must not undo the user's scroll.
  if (p_revealSettings && p_detailsBox) {
    p_revealSettings = false;
    revealSettingsWhenShown(40);
  }
}


//  The scroller exists and is laid out only once the window is shown, which
//  is after the first refit; wait for that (a few idle rounds at most).
void CalcEd::revealSettingsWhenShown(int tries)
{
  CallAfter([this, tries]() {
    if (!p_detailsBox) return;
    if ((!(IsShown() || ToolTabs::hosts(this)) ||
         !p_detailsBox->IsShownOnScreen()) && tries > 0) {
      revealSettingsWhenShown(tries - 1);
      return;
    }
    Layout();
    ewxWindowUtils::revealInScroller(p_detailsBox);
  });
}


// The two boxes are panels with a sizer of their own. The outer layout gives
// a panel its size; one that keeps its size gets no size event, and so would
// not place a new label or a button that has just been shown.
void CalcEd::layoutBoxes()
{
  mainSizer()->Layout();
  p_chemSysInner->Layout();
  p_basisInner->Layout();
}


void CalcEd::updateAllFields()
{
  refreshAllFields();
  enableAllFields();
  showAllFields();
  layoutBoxes();
  refit();
}


void CalcEd::updateChemSysFields()
{
  refreshChemSysFields();
  enableChemSysFields();
  showChemSysFields();
  layoutBoxes();
  refit();
}


void CalcEd::updateBasisSetFields()
{
  basisChanged();
  refreshBasisSetFields();
  enableBasisSetFields();
  showBasisSetFields();
  layoutBoxes();
  refit();
}


void CalcEd::updateDetailsFields()
{
  refreshDetailsFields();
  refreshOrbitalGuess();
  enableDetailsFields();
  showDetailsFields();
  mainSizer()->Layout();
  refit();
}


/**
 * Refreshes all values displayed on the GUI.
 */
void CalcEd::refreshAllFields()
{
  refreshChemSysFields();
  refreshBasisSetFields();
  refreshDetailsFields();
  applyNoSymmetryRule();
}


/**
 * Set text values associated with chemical system.
 */
void CalcEd::refreshChemSysFields()
{
  refreshChemSysThumb();
  refreshTsBox();

  if (p_frag && p_fullFrag) {
    setUseIrreducible(p_frag->useSymmetry());

    //  THE CHOICE IS THE USER'S, AND THE DEFAULT IS ON.
    //
    //  This is a different thing from "Use As Irreducible Fragment"
    //  just above, which asks whether the geometry is written out as
    //  its symmetry-unique atoms.  This one asks whether the CODE is
    //  told to exploit the point group -- Gaussian's NoSymm, NWChem's
    //  noautosym.  They were conflated once; they are not the same
    //  question and must not share a flag.
    //
    //  Read from the calculation where it has one, and defaulted on
    //  where it does not: a job run without symmetry reports no
    //  orbital symmetry labels at all, which is why no Gaussian
    //  calculation had ever produced any (#145).
    setUseSymmetry(getUseSymmetry());
    ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_CALCED_NAME))
            ->SetValue(p_fullFrag->name());
    ((ewxComboBox*)FindWindow(ID_COMBOBOX_CALCED_CHARGE))
            ->SetValue(StringConverter::toString(p_fullFrag->charge()));
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_FORMULA))
            ->SetLabel(p_fullFrag->generateEmpiricalFormula());
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_SYMMETRY))
            ->SetLabel(p_fullFrag->pointGroup());
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_ATOMS))
            ->SetLabel(StringConverter::toString(p_fullFrag->numAtoms()));
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_ELECTRONS))
            ->SetLabel(StringConverter::toString(p_fullFrag->numElectrons()));
  } else {
    // clear local basis and GUIValues because they would be inconsistent
    if (p_basis) {
      delete p_basis;
      p_basis = 0;
    }

    if (p_GUIValues) {
      bool useSymmetry = useSymmetryBox();
      delete p_GUIValues;
      p_GUIValues = new GUIValues();
      storeUseSymmetry(useSymmetry);
      updateDetailsFields();
    }

    ((ewxComboBox*)FindWindow(ID_COMBOBOX_CALCED_CHARGE))->SetValue("0");
    ((ewxComboBox*)FindWindow(ID_COMBOBOX_CALCED_SPIN_MULT))->SetValue("Singlet");
    ((ewxTextCtrl*)FindWindow(ID_TEXTCTRL_CALCED_NAME))->SetValue("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_FORMULA))->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_SYMMETRY))->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_ATOMS))->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_ELECTRONS))->SetLabel("");
  }
  refreshOrbitalGuess();
}


/**
 * Set the bitmap for the chemical system or just the vanilla bitmap.
 */
void CalcEd::refreshChemSysThumb()
{
  bool restoreStandardBitmap = false;

  if (p_iCalc) {
    SFile *thumbnail = TempStorage::getTempFile();
    if (!p_iCalc->getThumbnail(thumbnail)) requestChemSysThumb();
    if (p_iCalc->getThumbnail(thumbnail)) {
      wxLogNull quiet;   // an unreadable thumbnail is shown as the plain icon
      wxBitmap bitmap(thumbnail->path(), wxBITMAP_TYPE_JPEG);
      if (bitmap.Ok()) 
        p_builderTool->setBitMap(bitmap);
      else
        restoreStandardBitmap = true;
    } else {
      restoreStandardBitmap = true;
    }
    thumbnail->remove();
    delete thumbnail;
  } else {
    restoreStandardBitmap = true;
  }

  if (restoreStandardBitmap) {
    //  The tool's own (SVG) icon; setBitMap would show the old pixmap as
    //  if it were a thumbnail.
    p_builderTool->clearBitMap();
  }
}


void CalcEd::requestChemSysThumb()
{
  //  The renderer works in its own process and publishes the stored
  //  thumbnail back, which brings us here again; ask once per calculation.
  if (!p_iCalc || getenv("ECCE_NO_VIZIMAGES")) return;
  const string url = p_iCalc->getURL().toString();
  //  The renderer is started by the gateway when the request reaches it; a
  //  request published while this editor's own connection is still coming up
  //  is lost, so ask again if no picture has arrived (#1421).
  const long now = (long)wxGetLocalTime();
  std::map<std::string, long>::iterator seen = p_thumbAsked.find(url);
  if (seen != p_thumbAsked.end() && now - seen->second < 15) return;
  p_thumbAsked[url] = now;
  ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_iCalc);
  Fragment fragment;
  if (!task || !task->hasFragment() || !task->getFragment(fragment) ||
      fragment.numAtoms() == 0) return;
  VizThumbnail::thumbnail(CALCED, url);
}


std::string CalcEd::chemSysThumbInfo()
{
  string stored = "no";
  if (p_iCalc) {
    SFile *t = TempStorage::getTempFile();
    if (p_iCalc->getThumbnail(t)) stored = t->size() > 0 ? "yes" : "empty";
    t->remove();
    delete t;
  }
  //  Reports what the box would draw now, so it asks for the picture as the
  //  editor itself does.
  refreshChemSysThumb();
  string asked = "no";
  int atoms = -1;
  if (p_iCalc) {
    asked = p_thumbAsked.count(p_iCalc->getURL().toString()) ? "yes" : "no";
    ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_iCalc);
    Fragment f;
    if (task && task->hasFragment() && task->getFragment(f)) atoms = f.numAtoms();
  }
  stored += " asked=" + asked + " atoms=" + std::to_string(atoms);
  const wxBitmap& shown = p_builderTool ? p_builderTool->thumbnail() : wxNullBitmap;
  if (!shown.IsOk()) return "stored=" + stored + " shown=icon size=0x0 ink=0";
  const wxImage img = shown.ConvertToImage();
  const unsigned char *d = img.GetData();
  //  Ink: pixels that differ from the corner, i.e. anything drawn on the
  //  background.  A blank square has none.
  long ink = 0;
  const int n = img.GetWidth() * img.GetHeight();
  for (int i = 0; i < n; ++i)
    if (abs(d[3 * i] - d[0]) > 12 || abs(d[3 * i + 1] - d[1]) > 12 ||
        abs(d[3 * i + 2] - d[2]) > 12) ink++;
  char buf[64];
  snprintf(buf, sizeof buf, " size=%dx%d ink=%ld", img.GetWidth(), img.GetHeight(), ink);
  return "stored=" + stored + " shown=thumbnail" + buf;
}


void CalcEd::refreshBasisSetFields()
{
  bool hasFullFragment(p_fullFrag);
  bool hasCalc(p_iCalc);

  applyDefaultBasis();

  // A finished or imported calculation keeps the basis set it is stored with:
  // its orbitals are drawn from it.
  TTheory theory = getTheory();
  const string own = DeckWriter::ownBasisMethod(p_code, &theory, p_GUIValues);
  const bool submitted = hasCalc &&
      p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED;
  if (!theoryNeedsBasis() && p_basis && !(submitted && !own.empty())) {
    if (!own.empty())
      p_feedback->setMessage(own + " uses its own basis set; " +
                             p_basis->name() + " is not used.",
                             WxFeedback::INFO);
    delete p_basis;
    p_basis = 0;
  }

  if (hasCalc) {
    setUseExpCoeff(p_iCalc->gbsUseExpCoeff());
  }

  if (p_basis && isGbsValid()) {
    setUseExpCoeff(p_basis->hasGeneralContractions() && !p_basis->optimize());

    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_BASIS_NAME))
            ->SetLabel(p_basis->name());
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_POLARIZATION))
            ->SetLabel(p_basis->coordsys() == TGaussianBasisSet::Cartesian ?
                       "Cartesian" : "Spherical");

    if (hasFullFragment) {
      TagCountMap *tcmap = p_fullFrag->tagCountsSTL();
      ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_FUNCTIONS))
              ->SetLabel(StringConverter::toString(
                         p_basis->num_functions(*tcmap)));
      ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_PRIMITIVES))
              ->SetLabel(StringConverter::toString(
                         p_basis->num_primitives(*tcmap)));
      delete tcmap;
    }

    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_ECP))
            ->SetLabel(p_basis->ecpName().empty() ? "None" :
                       p_basis->ecpName());
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_XC))
            ->SetLabel(p_basis->dftFittingName().empty() ? "None" :
                       p_basis->dftFittingName());
    // ORCA RI-J fits the Coulomb term with an auxiliary basis kept in the
    // theory details, not in the basis set (#894).
    string cdName = p_basis->dftChargeFittingName();
    if (cdName.empty())
      cdName = OrcaRIFitting::resolve(p_iCalc, p_GUIValues).auxiliary;
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_CD))
            ->SetLabel(cdName.empty() ? "None" : cdName);
  } else {
    ((ewxCheckBox*)FindWindow(ID_CHECKBOX_CALCED_USE_EXPONENTS))
            ->SetValue(false);
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_BASIS_NAME))
            ->SetLabel(own.empty() ? "" : "Own basis set of " + own);
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_POLARIZATION))
            ->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_FUNCTIONS))->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_PRIMITIVES))
            ->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_ECP))->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_XC))->SetLabel("");
    ((ewxStaticText*)FindWindow(ID_STATICTEXT_CALCED_CD))->SetLabel("");
  }
  refreshOrbitalGuess();
}


/**
 * The initial-guess line under the Settings box: shown only when this
 * calculation carries the orbitals of an earlier one. Compatibility
 * requirements depend on the code that reads the guess.
 */
void CalcEd::refreshOrbitalGuess()
{
  TaskJob *job = dynamic_cast<TaskJob*>(p_iCalc);
  bool has = job != 0 && job->hasOrbitalGuess();
  //  A recorded source without its file: the line must not claim orbitals
  //  that the job cannot read.
  bool lost = job != 0 && !has && !OrbitalGuess::sourceName(job).empty();
  bool editable = job != 0 &&
      job->getState() < ResourceDescriptor::STATE_SUBMITTED;
  if (has || lost) {
    string text;
    if (lost) {
      text = "Initial guess: the orbitals from " +
             OrbitalGuess::sourceName(job) +
             " are missing; the job starts from the default guess";
    } else {
      text = (p_codeName == "QuantumESPRESSO" ? "Initial guess: charge density from " :
              "Initial guess: MOs from ") + OrbitalGuess::sourceName(job);
      //  Gaussian 16 reads the checkpoint when it was kept, else the
      //  orbitals rebuilt from results.h5 (no projection then).
      const bool cards = job->attachedOrbitalGuessFile() == "guess.cardsin";
      if (p_codeName == "Gaussian-16")
        text += cards ? ", from its results.h5" : ", from its checkpoint";
      string was = OrbitalGuess::sourceBasis(job);
      //  The importer stores the name in lower case, the library in mixed.
      if (p_codeName != "MOPAC" && p_codeName != "CP2K" &&
          p_codeName != "QuantumESPRESSO" &&
          p_basis != 0 && !was.empty() &&
          wxString::FromUTF8(was).CmpNoCase(
              wxString::FromUTF8(p_basis->name())) != 0) {
        //  The deck has no "vectors input project": NWChem stops on a
        //  vectors file of another basis.
        if (p_codeName == "ECCE-QM")
          text += "; ECCE-QM needs the same basis set (" + was +
                  "): choose it again or use the default guess";
        else if (p_codeName == "NWChem")
          text += "; NWChem needs the same basis set (" + was +
                  "): choose it again or use the default guess";
        else if (p_codeName == "Gaussian-16" && cards)
          text += "; Gaussian 16 needs the same basis set (" + was +
                  ") for orbitals from results.h5: choose it again or use "
                  "the default guess";
        else
          text += " (projected from " + was + ")";
      }
      text += OrbitalGuess::compatibilityWarning(job, p_fullFrag, p_GUIValues);
      //  A deck made before the orbitals were attached does not read them,
      //  and Save does nothing unless something is marked changed.
      if (editable && !deckNamesOrbitalGuess()) {
        text += "; the input file is out of date, Save to apply";
        enableSave();
      }
    }
    p_guessText->SetLabel(wxString::FromUTF8(text));
    p_guessText->SetToolTip(wxString::FromUTF8(text));
    FindWindow(ID_BUTTON_CALCED_GUESS_DEFAULT)->Enable(has && editable);
  }
  wxSizer *column = p_guessColumn;
  bool show = has || lost;
  if (column != 0 && column->IsShown(p_guessRow) != show) {
    column->Show(p_guessRow, show);
    mainSizer()->Layout();
    refit();
  }
}


//  True when there is no deck yet, or the deck refers to the guess file.
bool CalcEd::deckNamesOrbitalGuess()
{
  try {
    istream *is = p_iCalc->getDataFile(JCode::PRIMARY_INPUT);
    if (is == 0) return true;
    string text;
    StringConverter::streamToText(*is, text);
    delete is;
    TaskJob *job = dynamic_cast<TaskJob*>(p_iCalc);
    if (p_codeName == "MOPAC") return text.find("OLDENS") != string::npos;
    if (p_codeName == "QuantumESPRESSO")
      return text.find("startingpot = 'file'") != string::npos;
    string name = job != 0 ? job->attachedOrbitalGuessFile() : string();
    return !name.empty() && text.find(name) != string::npos;
  } catch (...) {
    return true;
  }
}


void CalcEd::OnButtonCalcedGuessDefaultClick( wxCommandEvent& event )
{
  TaskJob *job = dynamic_cast<TaskJob*>(p_iCalc);
  if (job != 0) job->clearOrbitalGuess();
  refreshOrbitalGuess();
  //  The deck has to be written again without MORead.
  enableSave();
  event.Skip();
}


void CalcEd::refreshDetailsFields()
{
  populateSummaryFields();
}


void CalcEd::enableAllFields()
{
  enableChemSysFields();
  enableBasisSetFields();
  enableDetailsFields();
  enableLaunch();
  enableGeomConstraints();
}


/**
 * Enable/Disable fields based on whether a chemical system has been specified.
 */
void CalcEd::enableChemSysFields()
{
  bool hasFragment(p_frag);
  bool hasCalc(p_iCalc);
  bool isSubmitted(hasCalc
          && p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED);

  bool isReaction(false);
  if (hasCalc) {
    Resource *parent = EDSIFactory::getResource(p_iCalc->getURL().getParent());
    isReaction = parent->getApplicationType() ==
                         ResourceDescriptor::AT_REACTION_STUDY;
  }

  p_builderTool->Enable(hasCalc && !p_tsSource);
  if (p_resultsRow && p_guessColumn->IsShown(p_resultsRow) != isSubmitted) {
    p_guessColumn->Show(p_resultsRow, isSubmitted);
    Layout();
  }
  updateResultsBox();
  if (p_setupArea) p_setupArea->submittedChanged(isSubmitted);
  if (p_tsPanel) {
    for (int k = 0; k < 3; k++) p_tsChoice[k]->Enable(!isSubmitted);
  }
  FindWindow(ID_TEXTCTRL_CALCED_NAME)->Enable(!isSubmitted && hasFragment);
  FindWindow(ID_STATIC_CALCED_CHARGE)->Enable(!isSubmitted && hasFragment &&
                                              !isReaction);
  FindWindow(ID_COMBOBOX_CALCED_CHARGE)->Enable(!isSubmitted && hasFragment &&
                                                !isReaction);
  FindWindow(ID_STATIC_CALCED_SPIN_MULT)->Enable(!isSubmitted && hasFragment &&
                                                 !isReaction);
  FindWindow(ID_COMBOBOX_CALCED_SPIN_MULT)->Enable(!isSubmitted && hasFragment&&
                                                   !isReaction);
  FindWindow(ID_CHOICE_CALCED_THEORY)->Enable(!isSubmitted && hasFragment);
  FindWindow(ID_CHOICE_CALCED_RUNTYPE)->Enable(!isSubmitted && hasFragment);
  FindWindow(ID_CHECKBOX_CALCED_IRREDUCIBLE)->Enable(!isSubmitted && hasFragment);
}


void CalcEd::enableBasisSetFields()
{
  bool hasFragment(p_frag);
  bool needsBasis = theoryNeedsBasis();
  bool hasCalc(p_iCalc);
  bool isSubmitted(hasCalc
          && p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED);

  //  A code none of whose theories has a basis set (MOPAC, QE) gets no
  //  box (#348). A code with both kinds (NWChem's plane waves) keeps it
  //  greyed, so the layout does not jump while the theory is changed.
  bool codeUsesBasis = !p_code;
  if (p_code) {
    vector<TTheory> *all = p_code->theories();
    for (size_t i = 0; all && i < all->size() && !codeUsesBasis; i++)
      codeUsesBasis = p_code->theoryNeedsBasis((*all)[i]);
    delete all;
  }
  if (p_basisMark && p_basisMark->IsShown() != codeUsesBasis) {
    p_basisMark->Show(codeUsesBasis);
    Layout();
  }
  p_basisSetTool->Enable(hasFragment && needsBasis);
  FindWindow(ID_BUTTON_CALCED_BASIS_QUICK)->Enable(!isSubmitted
          && hasFragment && needsBasis);
  FindWindow(ID_CHECKBOX_CALCED_USE_EXPONENTS)->Enable(!isSubmitted
          && hasFragment && needsBasis && p_basis
          && !(p_basis->hasGeneralContractions() && !p_basis->optimize()));
}


void CalcEd::enableDetailsFields()
{
  bool hasFragment(p_frag);

  p_detailsBox->Enable(hasFragment);
  //  A Details dialog is worth opening only when it has fields to show.
  //  Until it has reported values the button stays closed, so a theory/run
  //  type with no details panel cannot be opened into an empty dialog (#676).
  FindWindow(ID_BUTTON_CALCED_THEORY)->Enable(isDetailsReady()
          && theoryDetailsAvailable());
  FindWindow(ID_BUTTON_CALCED_RUNTYPE)->Enable(isDetailsReady()
          && runtypeDetailsAvailable());
}



/**
 * The first thing the user still has to supply, for the greyed-out
 * buttons; empty when nothing is missing or the run is past setup.
 */
string CalcEd::notReadyReason(int *box) const
{
  int dummy;
  if (!box) box = &dummy;
  *box = BOX_NONE;
  if (!p_frag) {
    *box = BOX_CHEMSYS;
    if (p_tsSource)
      return "Not ready: pick the reactant calculation (TS Search).";
    return "Not ready: build a molecule (Builder) or use TS Search.";
  }
  if (p_frag->containsNubs()) {
    *box = BOX_CHEMSYS;
    return "Not ready: " + p_frag->openBondsText() + ", drawn as orange "
           "balls. In the Builder, close them with Add H, or select the balls "
           "and delete them.";
  }
  if (requiresMissingCell()) {
    *box = BOX_CHEMSYS;
    return "Not ready: this code needs a periodic unit cell.";
  }
  const string beads = DeckWriter::refusesBeads(p_code, p_frag);
  if (!beads.empty()) {
    *box = BOX_CHEMSYS;
    return "Not ready: " + beads;
  }
  const string reduced = DeckWriter::refusesReduced(p_code, p_frag, p_fullFrag);
  if (!reduced.empty()) {
    *box = BOX_CHEMSYS;
    return "Not ready: " + reduced;
  }
  if (p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED)
    return "";
  if (theoryNeedsBasis()) {
    if (!p_basis) {
      *box = BOX_BASIS;
      return "Not ready: choose a basis set (Basis Set or Quick Basis Menu).";
    }
    TTheory theory = getTheory();
    if (!GBSRules::isConsistent(p_frag, p_basis, p_code, &theory) ||
        !GBSRules::isComplete(p_frag, p_basis, p_code, &theory)) {
      *box = BOX_BASIS;
      return "Not ready: the basis set does not cover every element of "
             "the molecule; open Basis Set to complete it.";
    }
  }
  return "";
}


/**
 * Outlines the box the first missing item belongs to in red (a panel
 * round the box; the other box keeps the system background) and shows
 * the reason on a line above the buttons, empty when nothing is missing.
 */
void CalcEd::markBlockingBox(int box, const string& why)
{
  wxPanel *marks[] = { p_chemSysMark, p_basisMark };
  int ids[] = { BOX_CHEMSYS, BOX_BASIS };
  const wxColour red = ewxThemeColours::statusText(ewxThemeColours::BAD);
  for (int i = 0; i < 2; i++) {
    const bool on = box == ids[i];
    if (on == (marks[i]->GetBackgroundColour() == red)) continue;
    //  The inner panel keeps the system background so only the 2 px
    //  margin turns red, not the box's interior.
    (i ? p_basisInner : p_chemSysInner)->SetBackgroundColour(GetBackgroundColour());
    marks[i]->SetBackgroundColour(on ? red : GetBackgroundColour());
    marks[i]->Refresh();
  }
  if (why != p_notReadyWhy) {
    p_notReadyWhy = why;
    updateNotes();
  }
}


void CalcEd::enableLaunch()
{
  if (p_iCalc) {
    bool ready = isReady();

    if (ready) {
      p_feedback->setRunState(ResourceDescriptor::STATE_READY);
    } else {
      //  Say WHY, for the one not-ready reason the user cannot deduce
      //  from the setup panels. Everything else that blocks readiness
      //  (no theory, an incomplete basis) is visible in the dialog that
      //  owns it; a missing unit cell is not, because nothing in CalcEd
      //  mentions cells at all -- it belongs to the structure, and is
      //  created in a different application.
      //
      //  Without this the Launch and Final Edit buttons simply stay
      //  greyed with no explanation, which is what "Launch doesn't do
      //  anything" looked like from the outside.
      if (requiresMissingCell()) {
        p_feedback->setMessage(
            "This code requires a periodic unit cell, and this structure "
            "has none.\n"
            "Open the structure in the Builder, show the \"Periodic "
            "Builder\" tool panel, and create a lattice.",
            WxFeedback::ERROR);
      }
      if (p_iCalc->getState() == ResourceDescriptor::STATE_READY) {
        p_feedback->setRunState(ResourceDescriptor::STATE_CREATED);
      } else {
        p_feedback->setRunState(p_iCalc->getState());
      }
    }
  
    bool togo = p_feedback->getRunState() > ResourceDescriptor::STATE_CREATED
            && p_feedback->getRunState() != ResourceDescriptor::STATE_LOADED;
    FindWindow(ID_BUTTON_CALCED_FINAL_EDIT)->Enable(togo);
    //  Unlike Final Edit, Launch has nothing to submit if a deck was
    //  never actually written -- everything ELSE about whether a bad
    //  or stale deck may be launched is Verify's job, not this one's
    //  (Andy, 2026-09-29: Verify is what should flag a bad deck; Launch
    //  should let people do what they want with it).  A missing deck is
    //  written by the Launch click itself.
    //  A submitted job is launched again only after Reset for Rerun.
    const bool hasRun =
        p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED;
    FindWindow(ID_BUTTON_CALCED_LAUNCH)->Enable(togo && !hasRun);
    FindWindow(ID_BUTTON_CALCED_VERIFY)->Enable(togo);

    int box;
    string why = ready ? "" : notReadyReason(&box);
    markBlockingBox(ready ? (int)BOX_NONE : box, why);
    wxString tip(why.c_str(), wxConvUTF8);
    FindWindow(ID_BUTTON_CALCED_FINAL_EDIT)->SetToolTip(tip);
    FindWindow(ID_BUTTON_CALCED_LAUNCH)->SetToolTip(hasRun
        ? wxString("This calculation has been launched. To run it again, "
                   "use Run Mgmt > Reset for Rerun in the Organizer.")
        : tip);
    FindWindow(ID_BUTTON_CALCED_VERIFY)->SetToolTip(tip);

    //  Deliberately NOT running the checker here.  enableLaunch() is
    //  reached from enableAllFields(), which runs on essentially every
    //  change in the editor, and a check costs a WebDAV fetch of the
    //  input file plus a process -- a round trip behind every edit.
    //  The check runs where the input file is actually written
    //  instead: generateInput(), below.  All this has to do is stop
    //  the lamp making a claim about a file that no longer exists.
    if (!togo)
      setVerifyLight(false, VerifyFinding::GOOD,
                     "There is no input file to check yet.");
  } else {
    FindWindow(ID_BUTTON_CALCED_FINAL_EDIT)->Enable(false);
    FindWindow(ID_BUTTON_CALCED_LAUNCH)->Enable(false);
    FindWindow(ID_BUTTON_CALCED_VERIFY)->Enable(false);
    markBlockingBox(BOX_NONE, "");
    setVerifyLight(false, VerifyFinding::GOOD,
                   "There is no input file to check yet.");
  }
}


void CalcEd::enableGeomConstraints()
{
  showGeomEditor();
}


void CalcEd::enableSave(const bool& enable)
{
  if (p_iCalc && p_feedback->getEditStatus() != WxFeedback::READONLY) {
    setEditStatus(enable ? WxFeedback::MODIFIED : WxFeedback::EDIT);
    GetMenuBar()->GetMenu(GetMenuBar()->FindMenu("File"))
            ->Enable(wxID_SAVE, enable);
  } else {
    GetMenuBar()->GetMenu(GetMenuBar()->FindMenu("File"))
            ->Enable(wxID_SAVE, false);
  }
}


void CalcEd::showAllFields()
{
  showChemSysFields();
  showBasisSetFields();
  showDetailsFields();
}


void CalcEd::showChemSysFields()
{
  bool hasCode(p_code);
  bool isIrreducibleFragmentSupported(hasCode
          && p_code->getIrreducibleFragmentSupported());
  FindWindow(ID_CHECKBOX_CALCED_IRREDUCIBLE)->Show(
          isIrreducibleFragmentSupported);
  //  Hidden, not greyed: a greyed "Doublet" still reads as a statement about
  //  the system (a radical protein for Vina).
  bool chargeSpin = usesChargeAndSpin();
  FindWindow(ID_STATIC_CALCED_CHARGE)->Show(chargeSpin);
  FindWindow(ID_COMBOBOX_CALCED_CHARGE)->Show(chargeSpin);
  FindWindow(ID_STATIC_CALCED_SPIN_MULT)->Show(chargeSpin);
  FindWindow(ID_COMBOBOX_CALCED_SPIN_MULT)->Show(chargeSpin);
  FindWindow(ID_STATIC_CALCED_OPEN_SHELLS)->Show(chargeSpin);
  FindWindow(ID_STATICTEXT_CALCED_OPEN_SHELLS)->Show(chargeSpin &&
          getOpenShells() >= 0);
  bool symmetry = !p_code || p_code->usesSymmetry();
  FindWindow(ID_STATIC_CALCED_SYMMETRY_LABEL)->Show(symmetry);
  FindWindow(ID_STATICTEXT_CALCED_SYMMETRY)->Show(symmetry);
  FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY)->Show(symmetry);
}


bool CalcEd::usesChargeAndSpin() const
{
  return !p_code || p_code->usesChargeAndSpin();
}


void CalcEd::showBasisSetFields()
{
  if (p_code) {
    bool libraryNames = true;
    p_code->get_bool("LibraryNames", libraryNames);
    FindWindow(ID_CHECKBOX_CALCED_USE_EXPONENTS)->Show(libraryNames);
    bool toolHidden = p_code->getBasisSetToolHidden();
    FindWindow(ID_BUTTON_CALCED_BASIS_QUICK)
            ->Show(p_code->getBasisSetQuickListSupported() || toolHidden);
    //  A code with a fixed list of basis sets (ECCE-QM) is chosen from the
    //  menu alone; the Basis Set Tool would offer what it cannot use.
    if (p_basisSetTool) p_basisSetTool->Show(!toolHidden);
    FindWindow(ID_BUTTON_CALCED_BASIS_QUICK)->SetLabel(
        toolHidden ? wxString::FromUTF8("Basis Set ▼") : wxString::FromUTF8("Quick Basis Menu ▼"));
  }

  int ids[] = { ID_STATICTEXT_CALCED_ECP, ID_LABEL_CALCED_ECP,
                ID_STATICTEXT_CALCED_XC,  ID_LABEL_CALCED_XC,
                ID_STATICTEXT_CALCED_CD,  ID_LABEL_CALCED_CD };
  for (int i = 0; i < 6; i += 2) {
    ewxStaticText *text = (ewxStaticText*) FindWindow(ids[i]);
    bool show = !(text->GetLabel().IsSameAs("None")
            || text->GetLabel().IsEmpty());
    text->Show(show);
    FindWindow(ids[i+1])->Show(show);
  }
}


/**
 * Determine whether we need to display the details buttons.
 */
void CalcEd::showDetailsFields()
{
  if (p_code) {
    vector<string> theoryCommand, runCommand;
    if (!p_code->getTheoryRunTypeEditorNames(theoryCommand, runCommand)) {
      INVALIDEXCEPTION(0,"Theory and Runtype dialog executables not defined.");
    }
    FindWindow(ID_BUTTON_CALCED_THEORY)->Show(!theoryCommand.empty());
    p_theoryDetailsSizer->Show(!theoryCommand.empty());
    FindWindow(ID_BUTTON_CALCED_RUNTYPE)->Show(!runCommand.empty());
    p_runtypeDetailsSizer->Show(!runCommand.empty());
    showGeomEditor();
    showPartialEditor();
  }
}


void CalcEd::showGeomEditor()
{
  bool hasFragment(p_frag);
  bool hasCalc(p_iCalc);
  bool isSubmitted(hasCalc
          && p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED);
  bool supportsConstraints = false;
  if (p_code) {
    p_code->get_bool("SupportsConstraints", supportsConstraints);
  }

  updateNotes();
}


void CalcEd::showPartialEditor()
{
  bool hasFragment(p_frag);
  bool hasCalc(p_iCalc);
  bool isSubmitted(hasCalc
          && p_iCalc->getState() >= ResourceDescriptor::STATE_SUBMITTED);
  bool hasRuntypeESP(getRuntypeName().IsSameAs("ESP"));
  bool supportsConstraints = false;
  if (p_code) {
    p_code->get_bool("SupportsConstraints", supportsConstraints);
  }

  FindWindow(ID_BUTTON_CALCED_PARTIAL)->Show(!isSubmitted
          && hasFragment && hasRuntypeESP && supportsConstraints);
}


void CalcEd::makeRuntypeNoSphericalConsistent()
{
  if (getRuntypeNoSpherical() && !GBSRules::sphericalOnly(p_code)
          && p_basis && p_basis->coordsys() == TGaussianBasisSet::Spherical) {
    p_basis->coordsys(TGaussianBasisSet::Cartesian);
  }
}


void CalcEd::urlChangeNotify(const string& topic) const
{
  JMSMessage *msg = newMessage();
  msg->addProperty("url", p_iCalc->getURL().toString());
  publish(topic, *msg);
  delete msg;
}


//  One warning per line, "anchor<TAB>message".  Escaped by hand because
//  putMetaData() writes the value into XML unescaped.
static string escapeWarningText(const string& in)
{
  string out;
  for (size_t i = 0; i < in.size(); i++) {
    switch (in[i]) {
      case '%':  out += "%25"; break;
      case '<':  out += "%3C"; break;
      case '>':  out += "%3E"; break;
      case '&':  out += "%26"; break;
      case '\t': out += "%09"; break;
      case '\n': out += "%0A"; break;
      case '\r': out += "%0D"; break;
      default:   out += in[i];
    }
  }
  return out;
}

static string unescapeWarningText(const string& in)
{
  string out;
  for (size_t i = 0; i < in.size(); i++) {
    if (in[i] == '%' && i + 2 < in.size() && isxdigit(in[i+1]) &&
        isxdigit(in[i+2])) {
      out += (char)strtol(in.substr(i + 1, 2).c_str(), 0, 16);
      i += 2;
    } else {
      out += in[i];
    }
  }
  return out;
}


//  What the generator chose as the Vina ligand, as one line for the run type
//  dialog's read-only text under Ligand atoms ("Automatic: residue STI, 37
//  atoms (4463-4499)").  Not a setting: it goes through a side file next to
//  the dialog's restore file, which the dialog polls (the socket only runs
//  from the dialog to the editor).
void CalcEd::writeVinaAutoNote() const
{
  if (p_codeName != "Vina" || p_runtypeNotePath.empty()) return;
  // The dialog's list of ligand choices: label TAB atom range, likely
  // ligand first.  No file when the structure has no candidates.
  {
    string molPath = p_runtypeNotePath;
    molPath.replace(molPath.size() - 5, 5, ".molecules");
    vector<LigandSelect::Candidate> cands;
    if (p_frag) cands = LigandSelect::ligandCandidates(*p_frag);
    if (cands.empty()) {
      remove(molPath.c_str());
    } else {
      ofstream mol(molPath.c_str());
      for (const auto& c : cands)
        mol << c.name << " " << c.number << " (" << c.atoms << " atom"
            << (c.atoms == 1 ? "" : "s") << ")\t"
            << LigandSelect::atomRangeString(c.atomIndices) << endl;
    }
  }
  string line;
  const string key = "the ligand was chosen automatically: ";
  for (const auto& w : p_inputGenWarnings) {
    size_t a = w.second.find(key);
    if (a == string::npos) continue;
    a += key.size();
    size_t b = w.second.find(" (atoms ", a);
    size_t e = b == string::npos ? string::npos : w.second.find(')', b);
    if (e == string::npos) continue;
    string range = w.second.substr(b + 8, e - b - 8);
    size_t dash = range.find('-');
    if (dash != string::npos) range.replace(dash, 1, "\xE2\x80\x93");
    line = "Automatic: " + w.second.substr(a, b - a) + " (" + range + ")";
  }
  const string& path = p_runtypeNotePath;
  if (line.empty()) {
    remove(path.c_str());
    return;
  }
  ofstream out(path.c_str());
  out << line << endl;
}


//  The generator knows the structure, the details dialogs do not: what it
//  recommends reaches them through a side file, as the Vina note does.
void CalcEd::writeHints() const
{
  const string head = p_codeName + "\n";
  for (const string& path : {p_theoryHintsPath, p_runtypeHintsPath}) {
    if (path.empty()) continue;
    if (p_inputHints.compare(0, head.size(), head) != 0) {
      remove(path.c_str());
      continue;
    }
    ofstream out(path.c_str());
    out << p_inputHints.substr(head.size());
  }
}


void CalcEd::storeInputGenWarnings()
{
  writeVinaAutoNote();
  writeHints();
  if (!p_iCalc) return;
  if (p_feedback->getRunState() > ResourceDescriptor::STATE_READY) return;

  string value;
  for (size_t w = 0; w < p_inputGenWarnings.size(); w++)
    value += escapeWarningText(p_inputGenWarnings[w].first) + "\t" +
             escapeWarningText(p_inputGenWarnings[w].second) + "\n";

  if (p_iCalc->getProp(TaskJob::inputWarningsProp()) != value)
    p_iCalc->addProp(TaskJob::inputWarningsProp(), value);
  if (p_iCalc->getProp(TaskJob::inputFactsProp()) != p_inputFacts)
    p_iCalc->addProp(TaskJob::inputFactsProp(), p_inputFacts);
  if (p_iCalc->getProp(TaskJob::inputHintsProp()) != p_inputHints)
    p_iCalc->addProp(TaskJob::inputHintsProp(), p_inputHints);
}


void CalcEd::loadInputGenWarnings()
{
  p_inputGenWarnings.clear();
  p_inputFacts.clear();
  p_inputHints.clear();
  if (!p_iCalc) return;

  p_inputFacts = p_iCalc->getProp(TaskJob::inputFactsProp());
  p_inputHints = p_iCalc->getProp(TaskJob::inputHintsProp());
  string value = p_iCalc->getProp(TaskJob::inputWarningsProp());
  struct NoteAfter {
    const CalcEd *c;
    ~NoteAfter() { c->writeVinaAutoNote(); c->writeHints(); }
  } noteAfter = {this};
  size_t pos = 0;
  while (pos < value.size()) {
    size_t eol = value.find('\n', pos);
    if (eol == string::npos) eol = value.size();
    string line = value.substr(pos, eol - pos);
    pos = eol + 1;
    size_t tab = line.find('\t');
    if (tab != string::npos)
      p_inputGenWarnings.push_back(std::make_pair(
          unescapeWarningText(line.substr(0, tab)),
          unescapeWarningText(line.substr(tab + 1))));
  }
}


bool CalcEd::generateInput(const bool& paramFlag)
{
  bool success = false;

  if (isReady()) {
    string message;
    success = input_controller(paramFlag, getUseExpCoeff(), message);

    //  Feeds the Verify lamp/dialog below, not readiness -- a failed
    //  generation is Verify's news to carry (Andy, 2026-09-29), so
    //  nothing here touches p_iCalc's stored state or Launch.
    p_inputGenFailed = !success;
    p_inputGenError = success ? "" : cleanGeneratorMessage(message);

    // The deck on disk only changes on success; after a failure the
    // stored warnings still describe it, so put them back.
    if (success) storeInputGenWarnings();
    else         loadInputGenWarnings();
    updateNotes();      // the generator's facts are among them

    if (!success && !message.empty()) {
      //  One line, not the generator's whole session transcript -- the
      //  detail (and the reproduction command) is for the Verify
      //  dialog, which has room for it.
      p_feedback->setMessage("Input file not generated: " +
              firstSentence(p_inputGenError) + "  See Verify for details.",
              WxFeedback::ERROR);
    }

    //  A freshly-generated deck is not a hand edit, whatever the file
    //  it just replaced was.
    if (success) {
      p_handEdited = false;
      InputMark::store(p_iCalc);
    }

    //  A deck has just been written, or the attempt to write one has
    //  just failed -- either way something changed that the lamp
    //  beside the Verify button needs to reflect (#148).  Here rather
    //  than in enableLaunch(), which runs on every edit: this is the
    //  one moment the file can have changed, so it is also the only
    //  moment worth spending a WebDAV fetch and a process on.
    if (p_saveStage) p_saveStage("Checking the input file");
    DeckWriter::StepTimer verifyTimer("CalcEd");
    verifyInput();
    verifyTimer.lap("verifyInput (fetch deck + checker)");
  }

  return success;
}


wxWindowID CalcEd::doClose(const bool& allowCancel)
{
  wxWindowID answer = wxID_ANY;

  if (hasUnsavedEdits()) {
    long buttonFlags = wxYES_NO | wxYES_DEFAULT | wxICON_QUESTION;
    buttonFlags |= allowCancel ? wxCANCEL : 0;
    ewxMessageDialog *dialog = new ewxMessageDialog(this,
            "The current calculation has unsaved changes!  Do you "
            "want to save changes before quitting?",
            "Save " + p_codeName + " Editor Changes?", buttonFlags);
    answer = dialog->ShowModal();
    if (answer != wxID_CANCEL) {
      if (answer == wxID_YES) {
        doSave();
        //  Cancel in one of Save's own questions: nothing was stored, and
        //  closing would lose the edit (#1291).
        if (allowCancel && hasUnsavedEdits()) return wxID_CANCEL;
      }
      Destroy();
    }
  } else {
    Destroy();
  }

  return answer;
}


namespace {
//  Save runs the input generator and the checker as processes, which are
//  slow to start on Windows; the dialog appears only once a Save has taken
//  half a second, at the next step, so quick Saves never flash it.
class SaveProgress
{
  public:
    explicit SaveProgress(wxWindow *parent) : p_parent(parent) {}
    ~SaveProgress() { if (p_dlg) p_dlg->Destroy(); }
    void stage(const string& what)
    {
      const wxString msg = wxString::FromUTF8(what.c_str());
      if (!p_dlg) {
        if (p_watch.Time() < 500) return;
        p_dlg = new ewxProgressDialog("Saving", msg, 100, p_parent,
                                      wxPD_AUTO_HIDE | wxPD_APP_MODAL);
        p_dlg->Show();
      }
      p_dlg->Pulse(msg);
    }
  private:
    wxWindow *p_parent;
    ewxProgressDialog *p_dlg = nullptr;
    wxStopWatch p_watch;
};
}


void CalcEd::doSave()
{
  // check that there's really been something changed
  if (p_feedback->getEditStatus() == WxFeedback::MODIFIED)
  {
    //  Settings are saved either way; only the input file is at stake.
    //  ECCE_CALCED_HANDEDIT=keep|regenerate|cancel answers for tests.
    p_keepHandInput = false;
    const InputMark::State edited = p_regenConfirmed ? InputMark::UNTOUCHED
                                                     : InputMark::state(p_iCalc);
    if (edited != InputMark::UNTOUCHED) {
      int answer;
      const char *env = getenv("ECCE_CALCED_HANDEDIT");
      if (env) {
        string a = env;
        answer = a == "regenerate" ? wxID_NO
               : a == "cancel" ? wxID_CANCEL : wxID_YES;
      } else {
        ewxMessageDialog dialog(this,
            edited == InputMark::EDITED
              ? "The input file was edited after ECCE generated it.\n\n"
                "Saving now can regenerate it from the settings, which loses "
                "your edits."
              : "The input file may have been edited, or written by an older "
                "version of ECCE.\n\n"
                "Saving now can regenerate it from the settings. If you never "
                "edited it, choose Regenerate.",
            edited == InputMark::EDITED ? "The input file was changed by hand"
                                        : "Keep this input file?",
            wxYES_NO | wxCANCEL | wxICON_QUESTION | wxYES_DEFAULT);
        dialog.SetButtonLabel(wxID_YES, "Keep my input");
        dialog.SetButtonLabel(wxID_NO, "Regenerate");
        answer = dialog.ShowModal();
      }
      if (answer == wxID_CANCEL) return;
      p_keepHandInput = (answer == wxID_YES);
    }

    wxBusyCursor busy;
    DeckWriter::StepTimer saveTimer("CalcEd::doSave");
    SaveProgress progress(this);
    p_saveStage = [&progress](const string& what) { progress.stage(what); };
    struct ClearStage {
      std::function<void(const string&)>& f;
      ~ClearStage() { f = nullptr; }
    } clearStage{p_saveStage};

    // save code
    bool saveCode = false;
    const JCode *currentCode = p_iCalc->application();
    if (!currentCode || currentCode->name() != p_code->name()) {
      p_iCalc->application(p_code);
      saveCode = true;
    }
    if (currentCode) currentCode = 0;

    if (p_saveStage) p_saveStage("Storing the structure and settings");
    // save frag and spin and open shells
    // name, charge, and use irreducible are part of the frag
    bool saveFrag = false;
    bool saveSpin = false;
    if (p_frag) {
      Fragment *currentFragment = p_iCalc->fragment();
      if (!currentFragment) {
        p_iCalc->fragment(p_frag);
        saveFrag = true;
      } else if (currentFragment->charge() != p_frag->charge() ||
                 currentFragment->name() != p_frag->name() ||
                 currentFragment->useSymmetry() != p_frag->useSymmetry()) {
        // update the old fragment with new values because we may have
        // either an irreducible fragment or full generated molecule in the
        // calced with a different number of coordinates than what we need
        // to be saved
        currentFragment->charge(p_frag->charge());
        currentFragment->name(p_frag->name());
        currentFragment->useSymmetry(p_frag->useSymmetry());
        p_iCalc->fragment(currentFragment);
        saveFrag = true;
      }
      if (currentFragment) delete currentFragment;

      // save spin multiplicity and open shells
      if (p_iCalc->spinMultiplicity() != getSpinMult()
              || p_iCalc->openShells() != getOpenShells()) {
        p_iCalc->spinMultiplicity(getSpinMult());
        p_iCalc->openShells(getOpenShells());
        saveSpin = true;
      }

    }

    // Save the ESP constraint model (the geometry constraints are saved by
    // the Builder, which edits them)
    ChemistryTask *task = dynamic_cast<ChemistryTask*>(p_iCalc);
    if (p_frag) {
      task->setESPModel(p_ESPCnstrnt);
    }
    else {
      // make sure to remove model if there was one
      task->setESPModel(0);
    }

    // save basis
    bool saveBasis = false;
    //  A basis chosen before the code was, or by an older client, can
    //  carry Cartesian for a code that has no Cartesian functions.
    GBSRules::enforceCodeCoordSys(p_basis, p_code);
    TGBSConfig *currentBasis = p_iCalc->gbsConfig();
    if ((p_basis && (!currentBasis || !currentBasis->isEqual(p_basis)))
            || !p_basis) {
      p_iCalc->gbsConfig(p_basis);
      saveBasis = true;
    }
    if (currentBasis) delete currentBasis;

    // save "use exp and coeffs" value
    p_iCalc->gbsUseExpCoeff(getUseExpCoeff());

    // save theory
    bool saveTheory = false;
    TTheory *currentTheory = p_iCalc->theory();
    if (!currentTheory
            || getTheoryCategory() != currentTheory->category()
            || getTheoryName() != currentTheory->name()) {
      TTheory theory = getTheory();
      p_iCalc->theory(&theory);
      saveTheory = true;
    }
    if (currentTheory) delete currentTheory;

    // save runtype
    bool saveRuntype = false;
    TRunType currentRuntype = p_iCalc->runtype();
    if (currentRuntype.name() != getRuntypeName()) {
      TRunType runtype = getRuntype();
      p_iCalc->runtype(runtype);
      saveRuntype = true;
    }

    if (p_saveStage) p_saveStage("Storing the calculation settings");
    // save GUIValues; the input is generated from what the box shows
    storeUseSymmetry(useSymmetryBox());
    syncTsKeys();
    p_iCalc->guiparams(p_GUIValues);
    saveTimer.lap("store settings (code..guiparams)");

    // determine whether to save intermediate files for debugging
    // save if shift key is held down
    bool save_param = ::wxGetKeyState(WXK_SHIFT) || p_testKeepParams;

    // input file
    // must generate a valid input file before changing state so that
    // other apps (launcher) are guaranteed the calculation is launchable
    if (p_keepHandInput) {
      p_keepHandInput = false;
      p_feedback->setMessage("Settings saved; your edited input file was "
                             "kept.", WxFeedback::INFO);
    } else if ((saveTimer.lap("hand-edit check"), generateInput(save_param))) {
      p_feedback->setMessage("New input file generated.", WxFeedback::INFO);
      if (p_iCalc->getState() != p_feedback->getRunState()) {
        p_iCalc->setState(p_feedback->getRunState());
      }
    }

    saveTimer.lap("generateInput (all)");
    // reset the save status indicator
    enableSave(false);

    //  On a failed generation, generateInput() has already put the one
    //  line that matters on screen -- the generator's own reason.
    //  Following it straight up with "Calculation saved" would bury
    //  that line and imply the deck is fine when it is not.
    const string blocked = isReady() ? string() : notReadyReason();
    if (!blocked.empty()) {
      p_feedback->setMessage("Calculation saved as " + p_iCalc->getName() +
                             ", but it cannot be launched yet. " + blocked,
                             WxFeedback::WARNING);
    } else if (!p_inputGenFailed) {
      if (p_inputGenWarnings.empty()) {
        p_feedback->setMessage("Calculation saved as " + p_iCalc->getName() +
                               "." + (p_qstStatus.empty() ? string()
                                      : " " + p_qstStatus), WxFeedback::INFO);
        setMatchTooltip();
      }
      else
        p_feedback->setMessage("Calculation saved as " + p_iCalc->getName() +
                               ". Input file generated with warnings. "
                               "See Verify.", WxFeedback::WARNING);
    }
    saveTimer.lap("state, messages, tooltip");
    enableLaunch();
    saveTimer.lap("enableLaunch");
    refreshTsBox();
    saveTimer.lap("refreshTsBox");

    if (saveCode)    urlChangeNotify("ecce_url_code");
    if (saveFrag)    urlChangeNotify("ecce_url_subject");
    if (saveSpin)    urlChangeNotify("ecce_url_spin");
    if (saveTheory)  urlChangeNotify("ecce_url_theory");
    if (saveRuntype) urlChangeNotify("ecce_url_runtype");
    if (saveBasis)   urlChangeNotify("ecce_url_basis");
    
    // Details always change because any calced change
    // triggers them to be reset
    urlChangeNotify("ecce_url_details");
    saveTimer.lap("notify other apps");
  }
}


/**
 * Support method for changing the theory category/name.
 */
void CalcEd::doTheoryChange()
{
  UpdateHold hold(this);
  populateRuntypes();
  setRuntype(p_lastRuntype);

  enableSave();
  makeRuntypeNoSphericalConsistent();
  resetTheoryDetails();
  updateBasisSetFields();
  updateDetailsFields();
  enableLaunch();
}


void CalcEd::doRuntypeChange()
{
  UpdateHold hold(this);
  enableSave();
  makeRuntypeNoSphericalConsistent();
  applyNoSymmetryRule();
  resetRuntypeDetails();
  updateBasisSetFields();
  updateDetailsFields();
  enableLaunch();
}


void CalcEd::saveSettings()
{
  //ewxConfig *config = ewxConfig::getConfig("wxcalced.ini");
  ewxConfig::closeConfig("wxcalced.ini");
}


void CalcEd::restoreSettings()
{
  //ewxConfig *config = ewxConfig::getConfig("wxcalced.ini");
  ewxConfig::closeConfig("wxcalced.ini");
}


void CalcEd::startApp(int id, int force, const string& url) const
{
  // getTool() is NULL when that <Tool> is not registered -- which happens
  // as soon as a code or tool is disconnected from the resource files, and
  // used to be an outright crash (see ewxWindowUtils::setToolIcon for the
  // case that bit metadyn). Nothing useful can be launched without a name,
  // so do nothing rather than die.
  ResourceTool *tool =
      ResourceDescriptor::getResourceDescriptor().getTool(id);
  if (tool == (ResourceTool*)0) return;

  startApp(tool->getName(), force, url);
}


void CalcEd::startApp(const string& app, int force, const string& url) const
{
  // The Basis Set Tool is the basis panel.
  if (app == BASISTOOL) {
    const_cast<CalcEd*>(this)->showBasisPanel();
    return;
  }
  // A tool that opens in this process (#983, the editor is a window of the
  // Organizer): the gateway would start a program instead.
  if (InProcessTools::handles(app)) {
    JMSMessage *req = newMessage();
    req->addProperty("appname", app);
    req->addIntProperty("forcenew", force);
    req->addProperty("calcurl", url);
    InProcessTools::open(*req);
    delete req;
    return;
  }

  JMSMessage *msg = newMessage();
  msg->addProperty("action", "start");
  publish("ecce_activity", *msg);
  delete msg;

  Target gateway(GATEWAY, "");
  msg = newMessage(gateway);
  msg->addProperty("appname", app);
  msg->addIntProperty("forcenew", force);
  msg->addProperty("calcurl", url);
  publish("ecce_get_app", *msg);
  delete msg;
}


vector<string> CalcEd::buildTheoryRuntypeArgs(const bool& isTheory) const
{
  vector<string> args;

  if (p_iCalc->getState() > ResourceDescriptor::STATE_READY) {
    args.push_back("ReadOnly");
  } else {
    args.push_back("Writable");
  }

#ifdef DEBUG
  args.push_back("DebugOn");
#else
  args.push_back("DebugOff");
#endif

  args.push_back(string(getTheoryCategory().ToUTF8()));
  args.push_back(string(getTheoryName().ToUTF8()));
  args.push_back(string(getRuntypeName().ToUTF8()));
  args.push_back(p_iCalc->getName());

  Resource *parent = EDSIFactory::getResource(p_iCalc->getURL().getParent());
  if (parent->getApplicationType() == ResourceDescriptor::AT_REACTION_STUDY) {
    args.push_back("1");
  } else {
    args.push_back("0");
  }

  string symmetry = "C1";
  if (p_fullFrag) {
    string symmetryTmp = p_fullFrag->pointGroup();
    StringConverter::capitalize(symmetryTmp, symmetry);
  }
  args.push_back(symmetry);

  int electrons, spin, frozenOrbs, occupiedOrbs, virtualOrbs, normalModes;
  getOrbitalParams(electrons, spin, frozenOrbs, occupiedOrbs,
                   virtualOrbs, normalModes);
  for (int n : {electrons, spin, frozenOrbs, occupiedOrbs, virtualOrbs,
                normalModes})
    args.push_back(std::to_string(n));

  return args;
}


void CalcEd::getOrbitalParams(int &electrons, int &spin, int &frozenOrbs, 
                           int &occupiedOrbs, int &virtualOrbs,
                           int &normalModes) const
{
  // Note: Our definition for total number of orbitals is:
  // #TotalOrbs = #Occupied + #Unoccupied + #OpenShells
  // where #Unoccupied is equivalent to #Virtual

  // -1 is a flag to the theory dialogs that we can't determine a value
  // because it is dependent upon the basis set which hasn't been set yet.
  // Otherwise we don't let them invoke the details dialogs until the
  // basis set has been set and Theresa did not like that idea at all.
  electrons = spin = occupiedOrbs = normalModes = 0;
  frozenOrbs = virtualOrbs = -1;

  if (p_fullFrag) {
    electrons = p_fullFrag->nuclearCharge() - p_fullFrag->charge();

    spin = getSpinMult();

    normalModes = 3 * p_frag->numAtoms();

    int coreElectrons = 0;
    for (size_t i=0; i < p_frag->numAtoms(); i++) {
      coreElectrons += getCoreElectrons(p_frag->atomRef(i)->atomicNumber());
    }

    string theory = getTheoryName().ToStdString();
    int openShells = 0;
    if (theory.find("RO") == 0 || theory.find('U') == 0) {
      openShells = getOpenShells();
    }

    occupiedOrbs = (electrons - openShells)/2;

    if (p_basis) {
      TagCountMap *tcmap = p_fullFrag->tagCountsSTL();
      // subtract off ECP electron contributions
      frozenOrbs = (coreElectrons - p_basis->num_ecpCoreElectrons(*tcmap))/2;
      virtualOrbs = p_basis->num_functions(*tcmap) - occupiedOrbs - openShells;
    }
  }
}


unsigned long CalcEd::getCoreElectrons(const unsigned long atomicNumber) const
{
  static unsigned long electrons[] = {0, 2, 10, 18, 36, 54, 86, 999};

  int ie;
  for (ie=1; atomicNumber > electrons[ie]; ie++);

  return electrons[ie-1];
}


void CalcEd::startTheoryApp(const bool& localInitFlag)
{
  vector<string> cmd, otherCmd;
  if (!p_code->getTheoryRunTypeEditorNames(cmd, otherCmd)) {
    EE_RT_ASSERT(0, EE_FATAL,
                "Theory and Runtype dialog executables not defined.");
  }

  if (!cmd.empty()) {
    // Close existing details dialog
    closeTheoryApp(true);

    p_theoryOutFile = TempStorage::getTempFile();
    p_theoryHintsPath = p_theoryOutFile->path() + ".hints";
    ofstream outStream(p_theoryOutFile->path().c_str());

    // Create a file just to guarantee a unique name
    SFile *tmpFile = TempStorage::getTempFile();
    p_theoryInFilePath = tmpFile->path();
    tmpFile->remove();
    delete tmpFile;

    // Setup socket based server for wxPython detail dialog IPC
    // Create datagram socket, Let Wx select a port for us - (Service(0))
    wxIPV4address bindAddress;
    bindAddress.Service(0);
    // Only the dialog on this machine may send: unbound, anyone on the
    // network could set this editor's values.
    bindAddress.LocalHost();
    p_theoryInSocket = new wxDatagramSocket(bindAddress);

    // Check state of new socket, if its OK:
    //   Configure socket as non-blocking
    //   Set socket event handler and enable event notification
    //   Save port number for future reference
    if (p_theoryInSocket->Ok()) {
      p_theoryInSocket->SetFlags(wxSOCKET_NOWAIT);
      p_theoryInSocket->SetEventHandler(*this, wxID_THEORY_CHANGE);
      p_theoryInSocket->SetNotify(wxSOCKET_INPUT_FLAG);
      p_theoryInSocket->Notify(true);
      p_theoryInSocket->GetLocal(bindAddress);
      p_theoryInPort = bindAddress.Service();
    }
    else {
      cerr << "Theory dialog IPC socket creation failed." << endl;
    }

    p_theoryInFlag = false;
    p_theoryInitFlag = false;

    cmd.push_back(p_theoryOutFile->path());
    cmd.push_back(std::to_string(p_theoryInPort));

    if (localInitFlag) {
      p_theoryHoldFlag = true;
      cmd.push_back("NO_GUIValues");
    } else {
      p_theoryHoldFlag = false;
      cmd.push_back("GUIValues");
      p_GUIValues->dump(outStream);
      outStream << "END_GUIValues" << endl << flush;
    }

    outStream.close();
    writeHints();

    const vector<string> args = buildTheoryRuntypeArgs(true);
    cmd.insert(cmd.end(), args.begin(), args.end());
    // The fragment guess is offered only for a structure with fragments.
    wxSetEnv("ECCE_FRAGMENTS", wxString::Format("%d",
             p_frag ? (int)p_frag->fragmentStates().size() : 0));

    // Settings of the cell are offered only for a structure with one.
    wxSetEnv("ECCE_CELL", p_frag && p_frag->getLattice() ? "1" : "0");

    // The dialog places itself over the editor before it is first shown,
    // instead of appearing where the window manager puts it and moving.
    wxRect r = ToolTabs::screenWindow(this)->GetScreenRect();
    wxSetEnv("ECCE_EDITOR_RECT", wxString::Format("%d,%d,%d,%d",
             r.x, r.y, r.width, r.height));
    // Set-up tab: the details fill its detail area when they have a .dlg.
    const bool embedded = !localInitFlag && p_setupArea &&
        p_setupArea->showDetails(SetupArea::THEORY, cmd);
    if (!embedded && !localInitFlag && p_setupArea)
      p_setupArea->external(SetupArea::THEORY);
    if (getenv("ECCE_DIAG"))
      cerr << "CALCED: theory dialog " << (embedded ? "embedded" : "started")
           << (localInitFlag ? " for its defaults" : "") << endl;
    if (!embedded && !Spawn::start(cmd)) {
      p_feedback->setMessage("Unable to invoke theory details dialog",
                             WxFeedback::ERROR);
    } else {
      // TODO Add wxTimer derived class to add a timeout capability to
      // starting the details dialog.  See wxgui/wxtools/WxEditSessionMgr.C
      // and search for WxEditTimer for an example of how to do this with
      // a "helper" class.  For now, don't use a timeout and hope that
      // nothing hangs when bringing up the details dialog.
      p_theoryHoldFlag = false;
    }
  }
}

void CalcEd::startRuntypeApp(const bool& localInitFlag)
{
  vector<string> cmd, otherCmd;
  if (!p_code->getTheoryRunTypeEditorNames(otherCmd, cmd)) {
    EE_RT_ASSERT(0, EE_FATAL,
                "Theory and Runtype dialog executables not defined.");
  }

  if (!cmd.empty()) {
    // Close existing details dialog
    closeRuntypeApp(true);

    p_runtypeOutFile = TempStorage::getTempFile();
    p_runtypeNotePath = p_runtypeOutFile->path() + ".note";
    p_runtypeHintsPath = p_runtypeOutFile->path() + ".hints";
    ofstream outStream(p_runtypeOutFile->path().c_str());

    // Create a file just to guarantee a unique name
    SFile *tmpFile = TempStorage::getTempFile();
    p_runtypeInFilePath = tmpFile->path();
    tmpFile->remove();
    delete tmpFile;

    // Setup socket based server for wxPython detail dialog IPC
    // Create datagram socket, Let Wx select a port for us - (Service(0))
    wxIPV4address bindAddress;
    bindAddress.Service(0);
    // Only the dialog on this machine may send: unbound, anyone on the
    // network could set this editor's values.
    bindAddress.LocalHost();
    p_runtypeInSocket = new wxDatagramSocket(bindAddress);

    // Check state of new socket, if its OK:
    //   Configure socket as non-blocking
    //   Set socket event handler and enable event notification
    //   Save port number for future reference
    if (p_runtypeInSocket->Ok()) {
      p_runtypeInSocket->SetFlags(wxSOCKET_NOWAIT);
      p_runtypeInSocket->SetEventHandler(*this, wxID_RUNTYPE_CHANGE);
      p_runtypeInSocket->SetNotify(wxSOCKET_INPUT_FLAG);
      p_runtypeInSocket->Notify(true);
      p_runtypeInSocket->GetLocal(bindAddress);
      p_runtypeInPort = bindAddress.Service();
    }
    else {
      cerr << "Runtype dialog IPC socket creation failed." << endl;
    }

    p_runtypeInFlag = false;
    p_runtypeInitFlag = false;

    cmd.push_back(p_runtypeOutFile->path());
    cmd.push_back(std::to_string(p_runtypeInPort));

    if (localInitFlag) {
      p_runtypeHoldFlag = true;
      cmd.push_back("NO_GUIValues");
    } else {
      p_runtypeHoldFlag = false;
      cmd.push_back("GUIValues");
      p_GUIValues->dump(outStream);
      outStream << "END_GUIValues" << endl << flush;
    }

    outStream.close();
    writeVinaAutoNote();
    writeHints();

    const vector<string> args = buildTheoryRuntypeArgs(false);
    cmd.insert(cmd.end(), args.begin(), args.end());

    // Settings of the cell are offered only for a structure with one.
    wxSetEnv("ECCE_CELL", p_frag && p_frag->getLattice() ? "1" : "0");

    // The dialog places itself over the editor before it is first shown,
    // instead of appearing where the window manager puts it and moving.
    wxRect r = ToolTabs::screenWindow(this)->GetScreenRect();
    wxSetEnv("ECCE_EDITOR_RECT", wxString::Format("%d,%d,%d,%d",
             r.x, r.y, r.width, r.height));
    // Set-up tab: the details fill its detail area when they have a .dlg.
    const bool embedded = !localInitFlag && p_setupArea &&
        p_setupArea->showDetails(SetupArea::RUNTYPE, cmd);
    if (!embedded && !localInitFlag && p_setupArea)
      p_setupArea->external(SetupArea::RUNTYPE);
    if (getenv("ECCE_DIAG"))
      cerr << "CALCED: runtype dialog " << (embedded ? "embedded" : "started")
           << (localInitFlag ? " for its defaults" : "") << endl;
    if (!embedded && !Spawn::start(cmd)) {
      p_feedback->setMessage("Unable to invoke runtype details dialog",
                             WxFeedback::ERROR);
    } else {
      // TODO Add wxTimer derived class to add a timeout capability to
      // starting the details dialog.  See wxgui/wxtools/WxEditSessionMgr.C
      // and search for WxEditTimer for an example of how to do this with
      // a "helper" class.  For now, don't use a timeout and hope that
      // nothing hangs when bringing up the details dialog.
      p_runtypeHoldFlag = false;
    }
  }
}


void CalcEd::OnTheoryIPC(wxSocketEvent& event)
{
#ifdef DEBUG
  cout << "OnTheoryIPC" << endl;
#endif

  static char databuf[8192];

  p_theoryInSocket->Read(databuf, 8191);
  int nbytes = p_theoryInSocket->LastCount();
  if ((!p_theoryInSocket->Error() > 0) && (nbytes > 0)) {
    databuf[nbytes] = '\0';
    processTheoryInput(databuf);
  }
}

void CalcEd::OnRuntypeIPC(wxSocketEvent& event)
{
#ifdef DEBUG
  cout << "OnRuntypeIPC" << endl;
#endif

  static char databuf[8192];

  p_runtypeInSocket->Read(databuf, 8191);
  int nbytes = p_runtypeInSocket->LastCount();
  if ((!p_runtypeInSocket->Error() > 0) && (nbytes > 0)) {
    databuf[nbytes] = '\0';
    processRuntypeInput(databuf);
  }
}

void CalcEd::processTheoryInput(const char* databuf)
{
#ifdef DEBUG
  cout << "processTheoryInput (" << databuf << ")" << endl;
#endif

  if (p_GUIValues->append(databuf)) {
    p_theoryInFlag = true;
    if (!p_theoryHoldFlag) {
      // RI auxiliary fitting lives in theory details but is displayed in
      // the Basis Set box, so a live change must refresh both summaries.
      theoryMethodChanged();
      populateSummaryField("TheorySummary");
      updateNotes();
      if (p_theoryInitFlag && p_feedback->getEditStatus() !=
                                          WxFeedback::READONLY) {
        enableSave();
#ifdef DEBUG
        cout << "**** theory set modified" << endl;
#endif
      }
    }
  } else if (strstr(databuf, "#READONLY") != NULL) {
    p_theoryInFlag = true;
  }

  // These comparisons are not mutually exclusive (else if...) because a single
  // getTheoryInput invocation may contain multiple messages
  char *start;
  if ((start = (char*)strstr(databuf, "#STARTED")) != NULL) {
    // TODO stop wx timeout?
    // Grab process id as the second argument
    start = strchr(start, ' ');
    if (start != NULL) {
      p_theoryPid = (int)strtol(start, NULL, 10);
    } else {
      p_theoryPid = 0;
    }
  }

  if (strstr(databuf, "#INITIALIZED") != NULL) {
    p_theoryOutFile->remove();
    delete p_theoryOutFile;

    p_theoryInitFlag = true;
    theoryMethodChanged();

    FindWindow(ID_BUTTON_CALCED_THEORY)->Enable(isDetailsReady() &&
                (p_theoryInFlag || hasDetailsValues("ES.Theory")));

    if (p_theoryHoldFlag) {
      p_theoryHoldFlag = false;
      // This logic assumes theory and runtype dialogs are always
      // initialized as a pair since it waits for both to complete
      if (!p_runtypeHoldFlag) {
        populateSummaryField("TheorySummary");
      }
      if (p_feedback->getEditStatus() != WxFeedback::READONLY) {
        enableSaveForDefaults();
      }
    }
    //  Readiness depends on these details; codes without a basis choice
    //  have no auto-save to re-check Launch, so check it here.
    if (p_theoryInitFlag && p_runtypeInitFlag) enableLaunch();
  }

  if (strstr(databuf, "#CLOSING") != NULL) {
    closeTheoryApp(false);
  }
}

void CalcEd::processRuntypeInput(const char* databuf)
{
#ifdef DEBUG
  cout << "processRuntypeInput (" << databuf << ")" << endl;
#endif

  //  The run type dialog is started with NO_GUIValues when the calculation
  //  holds no run type values, and sends back its own defaults for every
  //  field -- the box among them, centred on nothing and automatic again.
  //  The box comes from the Builder and was carried over when the editor
  //  opened, so keep it until the dialog is up (#1410, #1471); what the user
  //  then does in the dialog is a real edit.  The test is the init flag, not
  //  the hold flag: the hold flag is already clear once the dialog launched.
  GUIValues *box = NULL;
  if (!p_runtypeInitFlag && p_GUIValues != NULL) {
    box = new GUIValues();
    for (GUIValues::const_iterator it = p_GUIValues->begin();
         it != p_GUIValues->end(); ++it)
      if (it->first.compare(0, 19, "ES.Runtype.Vina.Box") == 0 ||
          it->first == "ES.Runtype.Docking.LigandAtoms")
        box->set(it->first, new GUIValue(*it->second));
  }

  if (p_GUIValues->append(databuf)) {
    p_runtypeInFlag = true;
    if (p_runtypeInitFlag) p_runtypeEdited = true;
    if (box != NULL)
      for (GUIValues::const_iterator it = box->begin();
           it != box->end(); ++it)
        p_GUIValues->set(it->first, new GUIValue(*it->second));
    if (strstr(databuf, "ES.Runtype.Vina.Box") ||
        strstr(databuf, "ES.Runtype.Docking.LigandAtoms"))
      publishVinaBox();
    if (!p_runtypeHoldFlag) {
      populateSummaryField("RuntypeSummary");
      updateNotes();
      if (p_runtypeInitFlag && p_feedback->getEditStatus() !=
                                          WxFeedback::READONLY) {
        enableSave();
#ifdef DEBUG
        cout << "**** runtype set modified" << endl;
#endif
      }
    }
  } else if (strstr(databuf, "#READONLY") != NULL) {
    p_runtypeInFlag = true;
  }
  delete box;

  // These comparisons are not mutually exclusive (else if...) because a single
  // getRuntypeInput invocation may contain multiple messages
  char *start;
  if ((start = (char*)strstr(databuf, "#STARTED")) != NULL) {
    // TODO stop wx timeout?
    // Grab process id as the second argument
    start = strchr(start, ' ');
    if (start != NULL) {
      p_runtypePid = (int)strtol(start, NULL, 10);
    } else {
      p_runtypePid = 0;
    }
  }

  if (strstr(databuf, "#INITIALIZED") != NULL) {
    p_runtypeOutFile->remove();
    delete p_runtypeOutFile;
    p_runtypeOutFile = NULL;

    p_runtypeInitFlag = true;

    FindWindow(ID_BUTTON_CALCED_RUNTYPE)->Enable(isDetailsReady() &&
                (p_runtypeInFlag || hasDetailsValues("ES.Runtype")));

    if (p_runtypeHoldFlag) {
      p_runtypeHoldFlag = false;
      // This logic assumes theory and runtype dialogs are always
      // initialized as a pair since it waits for both to complete
      if (!p_theoryHoldFlag) {
        populateSummaryField("RuntypeSummary");
      }
      if (p_feedback->getEditStatus() != WxFeedback::READONLY) {
        enableSaveForDefaults();
      }
    }
    //  Readiness depends on these details; codes without a basis choice
    //  have no auto-save to re-check Launch, so check it here.
    if (p_theoryInitFlag && p_runtypeInitFlag) enableLaunch();
  }

  if (strstr(databuf, "#CLOSING") != NULL) {
    closeRuntypeApp(false);
  }
}

void CalcEd::closeTheoryApp(const bool& sendTerm)
{
#ifdef DEBUG
  cout << "closeTheoryApp(" << sendTerm << ")" << endl;
#endif

  if (sendTerm && (p_theoryPid)) {
    (void)kill((p_theoryPid), SIGTERM);
  }
  if (sendTerm && p_setupArea) p_setupArea->closeDetails(SetupArea::THEORY);
  if (!p_theoryHintsPath.empty()) {
    remove(p_theoryHintsPath.c_str());
    p_theoryHintsPath.clear();
  }
  if (p_setupArea) p_setupArea->externalClosed(SetupArea::THEORY);

  if (p_theoryInPort != 0) {
    p_theoryInSocket->Notify(false);
    p_theoryInSocket->Destroy();
    p_theoryInPort = 0;
  }
}

void CalcEd::closeRuntypeApp(const bool& sendTerm)
{
#ifdef DEBUG
  cout << "closeRuntypeApp(" << sendTerm << ")" << endl;
#endif

  if (sendTerm && (p_runtypePid)) {
    (void)kill((p_runtypePid), SIGTERM);
  }
  if (sendTerm && p_setupArea) p_setupArea->closeDetails(SetupArea::RUNTYPE);
  if (p_setupArea) p_setupArea->externalClosed(SetupArea::RUNTYPE);

  if (!p_runtypeHintsPath.empty()) {
    remove(p_runtypeHintsPath.c_str());
    p_runtypeHintsPath.clear();
  }
  if (!p_runtypeNotePath.empty()) {
    remove(p_runtypeNotePath.c_str());
    string molPath = p_runtypeNotePath;
    molPath.replace(molPath.size() - 5, 5, ".molecules");
    remove(molPath.c_str());
    p_runtypeNotePath.clear();
  }

  if (p_runtypeInPort != 0) {
    p_runtypeInSocket->Notify(false);
    p_runtypeInSocket->Destroy();
    p_runtypeInPort = 0;
  }
}



// ---- Transition-state structure source (#419) ------------------------------

bool CalcEd::tsRuntypeSelected() const
{
  return tsEndsOf(getRuntypeName().ToStdString()) != TS_ENDS_NONE;
}

static const char *const kTsKeys[] = {
  "ES.Runtype.GeomOpt.QSTReactant", "ES.Runtype.GeomOpt.QSTProduct",
  "ES.Runtype.GeomOpt.QSTGuess", "ES.Runtype.NEB.Reactant",
  "ES.Runtype.NEB.Product", "ES.Runtype.NEB.Guess" };

static const char *const kTsLevelKey = "ES.Runtype.NEB.LevelsDiffer";

void CalcEd::createTsControls()
{
  wxSizerItem *item = p_chemSysInner->GetSizer()->GetItem((size_t)1);
  wxSizer *col = item ? item->GetSizer() : 0;
  if (!col) return;

  // Under the Builder button, as wide as it; shown only while there is no
  // structure yet.
  wxSizer *box = p_chemSysInner->GetSizer();
  p_tsSearchBtn = new wxButton(p_chemSysInner, wxID_ANY, "TS Search",
                               wxDefaultPosition, wxDefaultSize, wxBU_EXACTFIT);
  p_tsSearchBtn->SetToolTip("Take the structures from other calculations "
                            "(reactant, product, TS guess)");
  p_tsSearchBtn->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    tsSourceChanged(true);
  });
  wxBoxSizer *stack = new wxBoxSizer(wxVERTICAL);
  if (box->Detach(p_builderTool)) {
    stack->Add(p_builderTool, 0, wxEXPAND);
    stack->Add(p_tsSearchBtn, 0, wxEXPAND | wxTOP, 2);
    box->Insert(0, stack, 0, wxALIGN_TOP | wxALL, 5);
  } else {
    delete stack;
    box->Insert(1, p_tsSearchBtn, 0, wxALIGN_TOP | wxALL, 5);
  }
  p_tsSearchBtn->Show(false);

  p_tsPanel = new wxPanel(p_chemSysInner);
  wxBoxSizer *v = new wxBoxSizer(wxVERTICAL);
  p_tsNote = new wxStaticText(p_tsPanel, wxID_ANY,
      "Structure taken from the reactant (not edited in the Builder).");
  v->Add(p_tsNote, 0, wxBOTTOM, 3);
  wxFlexGridSizer *g = new wxFlexGridSizer(2, 3, 5);
  const char *labels[3] = { "Reactant:", "Product:", "TS guess (optional):" };
  for (int k = 0; k < 3; k++) {
    g->Add(new wxStaticText(p_tsPanel, wxID_ANY, labels[k]), 0,
           wxALIGN_CENTER_VERTICAL);
    p_tsChoice[k] = new wxChoice(p_tsPanel, wxID_ANY);
    p_tsChoice[k]->Bind(wxEVT_CHOICE, [this, k](wxCommandEvent&) {
      tsPicked(k, p_tsChoice[k]->GetSelection());
    });
    g->Add(p_tsChoice[k], 1, wxEXPAND);
  }
  v->Add(g, 0, wxEXPAND);
  p_tsKeep = new wxCheckBox(p_tsPanel, wxID_ANY, "Keep my numbering");
  p_tsKeep->SetToolTip("The atoms of the product and the TS guess stay in the "
                       "order of their calculations. ECCE only checks that the "
                       "elements agree with the reactant's.");
  p_tsKeep->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) {
    tsKeepChanged(e.IsChecked());
  });
  v->Add(p_tsKeep, 0, wxTOP, 4);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  p_tsLine = new wxStaticText(p_tsPanel, wxID_ANY, "");
  v->Add(p_tsLine, 0, wxEXPAND | wxTOP, 4);
  wxButton *map = new wxButton(p_tsPanel, wxID_ANY, "Show mapping");
  map->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showTsMapping(); });
  row->Add(map, 0);
  v->Add(row, 0, wxTOP, 4);
  p_tsPanel->SetSizer(v);
  col->Insert(0, p_tsPanel, 0, wxBOTTOM, 4);
  p_tsPanel->Show(false);
}

// The source is "other" when the calculation stores a reactant pick.
void CalcEd::loadTsKeys()
{
  p_tsSource = false;
  p_tsKeepOrder = false;
  for (int k = 0; k < 3; k++) p_tsPick[k].clear();
  p_qstStatus.clear();
  p_qstDetail.clear();
  p_qstTable.clear();
  GUIValues *g = p_iCalc ? p_iCalc->guiparams() : 0;
  if (g) {
    auto val = [this, g](const char *key) {
      GUIValue *v = g->get(key);
      return v ? qstResolvePick(p_iCalc, v->getValueAsString()) : string();
    };
    const bool neb = tsEndsOf(p_iCalc->runtype().name()) == TS_ENDS_XYZ;
    p_tsPick[0] = val(neb ? kTsKeys[3] : kTsKeys[0]);
    p_tsPick[1] = val(neb ? kTsKeys[4] : kTsKeys[1]);
    p_tsPick[2] = val(neb ? kTsKeys[5] : kTsKeys[2]);
    p_tsSource = !p_tsPick[0].empty();
    GUIValue *keep = g->get(kTsKeepKey);
    p_tsKeepOrder = keep && keep->getValueAsString() == "true";
    delete g;
    matchTsStructures(neb);
  }
}

// The mapping depends only on the picked structures, so it is shown as soon
// as they are known, not first by a Save that regenerates the input.
void CalcEd::matchTsStructures(bool neb)
{
  p_qstStatus.clear();
  p_qstDetail.clear();
  p_qstTable.clear();
  p_tsPathWarning.clear();
  p_tsPickLevel[0] = p_tsPickLevel[1] = TsLevel();
  if (!p_iCalc || !p_tsSource || p_tsPick[0].empty() || p_tsPick[1].empty())
    return;
  string warning;
  tsMatchStructures(p_iCalc, neb, p_tsPick, p_qstStatus, warning,
                    &p_qstDetail, &p_qstTable, &p_tsPathWarning,
                    p_tsKeepOrder);
  if (p_qstStatus.empty()) p_qstStatus = warning;
  for (int k = 0; k < 2; k++) p_tsPickLevel[k] = tsLevelOfCalculation(p_tsPick[k]);
}

// The level this calculation is set up with right now, from the editor.
TsLevel CalcEd::tsOwnLevel() const
{
  TsLevel lv;
  lv.theory = getTheoryName().ToStdString();
  if (lv.theory.find("DFT") != string::npos && p_GUIValues) {
    GUIValue *f = p_GUIValues->get("ES.Theory.DFT.XCFunctionals");
    if (f) lv.functional = f->getValueAsString();
  }
  if (p_basis) lv.basis = p_basis->name();
  return lv;
}

bool CalcEd::tsLevelsDiffer() const
{
  const TsLevel mine = tsOwnLevel();
  for (int k = 0; k < 2; k++)
    if (!tsLevelWarning("", p_tsPickLevel[k], mine).empty()) return true;
  return false;
}

// Warnings only: Launch stays available.
vector<string> CalcEd::tsWarnings() const
{
  vector<string> out;
  if (!p_tsSource || p_tsPick[0].empty() || p_tsPick[1].empty()) return out;
  const TsLevel mine = tsOwnLevel();
  const char *role[2] = {"Reactant", "Product"};
  for (int k = 0; k < 2; k++) {
    string w = tsLevelWarning(role[k], p_tsPickLevel[k], mine);
    if (!w.empty()) out.push_back(w);
  }
  if (!p_tsPathWarning.empty()) out.push_back(p_tsPathWarning);
  return out;
}

// The stored keys are what the input generators read; the picks themselves
// live in members so a runtype or theory reset cannot lose them.
void CalcEd::syncTsKeys()
{
  if (!p_GUIValues) return;
  for (const char *key : kTsKeys) {
    GUIValues::iterator it = p_GUIValues->find(key);
    if (it != p_GUIValues->end()) {
      delete it->second;
      p_GUIValues->erase(it);
    }
  }
  for (const char *key : {kTsLevelKey, kTsKeepKey}) {
    GUIValues::iterator it = p_GUIValues->find(key);
    if (it != p_GUIValues->end()) {
      delete it->second;
      p_GUIValues->erase(it);
    }
  }
  if (!p_tsSource || !tsRuntypeSelected()) return;
  const bool neb = tsEndsOf(getRuntypeName().ToStdString()) == TS_ENDS_XYZ;
  auto store = [this](const char *key, const string& value) {
    GUIValue *e = new GUIValue();
    e->m_key = key;
    e->m_type = "menu_input";
    e->m_sensitive = true;
    e->m_write = true;
    p_GUIValues->set(e->m_key, e);
    e->setValue(value);
  };
  // ai.orca's "Automatic" end-point re-optimisation reads this.
  if (neb) store(kTsLevelKey, tsLevelsDiffer() ? "true" : "false");
  if (p_tsKeepOrder) store(kTsKeepKey, "true");
  for (int k = 0; k < 3; k++)
    if (!p_tsPick[k].empty()) store(kTsKeys[(neb ? 3 : 0) + k], p_tsPick[k]);
}

void CalcEd::refreshTsBox()
{
  if (!p_tsPanel) return;
  if (p_tsSearchBtn) {
    p_tsSearchBtn->Show(!p_frag && !p_tsSource);
  }
  p_tsPanel->Show(p_tsSource);
  p_chemSysInner->Layout();

  // A search from two ends always runs without symmetry (stage A), so the box says so.
  if (wxWindow *sym = FindWindow(ID_CHECKBOX_CALCED_USE_SYMMETRY)) {
    if (p_tsSource) {
      if (getUseSymmetry() || useSymmetryBox()) setUseSymmetry(false);
      sym->Enable(false);
    } else {
      sym->Enable(!p_iCalc ||
                  p_iCalc->getState() < ResourceDescriptor::STATE_SUBMITTED);
    }
  }
  if (!p_tsSource) return;

  p_tsUrls.clear();
  p_tsNames.clear();
  if (p_iCalc) {
    vector<QstEntry> cands = qstCandidates(p_iCalc);
    for (size_t i = 0; i < cands.size(); i++) {
      p_tsUrls.push_back(cands[i].url);
      p_tsNames.push_back(cands[i].name);
    }
  }
  for (int k = 0; k < 3; k++) {
    p_tsChoice[k]->Clear();
    p_tsChoice[k]->Append("(none)");
    int sel = 0;
    for (size_t i = 0; i < p_tsUrls.size(); i++) {
      p_tsChoice[k]->Append(wxString::FromUTF8(p_tsNames[i].c_str()));
      if (p_tsUrls[i] == qstPickUrl(p_tsPick[k])) sel = (int)i + 1;
    }
    p_tsChoice[k]->SetSelection(sel);
  }
  p_tsKeep->SetValue(p_tsKeepOrder);
  p_tsKeep->Enable(!p_iCalc ||
                   p_iCalc->getState() <= ResourceDescriptor::STATE_READY);
  string line = p_qstStatus;
  if (line.empty())
    line = p_tsPick[0].empty() ? "Pick the reactant."
         : p_tsPick[1].empty() ? "Pick the product."
         : "The structures could not be matched.";
  const wxString txt = wxString::FromUTF8(line.c_str());
  p_tsLine->SetLabel(txt);
  p_tsLine->Wrap(300);
  p_tsLine->SetToolTip(wxString::FromUTF8(p_qstDetail.c_str()));
  //  The TS warnings are notes, not controls: they go to the notes panel.
  p_tsPanel->GetContainingSizer()->Layout();
  updateNotes();
}

void CalcEd::tsSourceChanged(bool other)
{
  if (p_tsSource == other) return;
  p_tsSource = other;
  if (p_iCalc && p_iCalc->getState() <= ResourceDescriptor::STATE_READY) {
    enableSave();
    if (p_frag) {
      populateRuntypes();
      setRuntype(p_lastRuntype);
    }
  }
  updateAllFields();
}

void CalcEd::tsPicked(int role, int sel)
{
  const string url = (sel > 0 && sel - 1 < (int)p_tsUrls.size())
                         ? p_tsUrls[sel - 1] : string();
  p_tsPick[role] = url;
  if (!p_iCalc || p_iCalc->getState() > ResourceDescriptor::STATE_READY) return;
  if (role == 0 && !url.empty()) {
    Fragment *f = qstReactantFragment(url);
    if (f) {
      p_iCalc->fragment(f);
      delete f;
      matchTsStructures(tsEndsOf(getRuntypeName().ToStdString()) == TS_ENDS_XYZ);
      wxCommandEvent ev;
      subjectMCB(ev);
      return;
    }
    p_feedback->setMessage("The reactant calculation has no structure.",
                           WxFeedback::WARNING);
  }
  matchTsStructures(tsEndsOf(getRuntypeName().ToStdString()) == TS_ENDS_XYZ);
  enableSave();
  refreshTsBox();
}

void CalcEd::tsKeepChanged(bool keep)
{
  if (!p_iCalc || p_iCalc->getState() > ResourceDescriptor::STATE_READY) return;
  p_tsKeepOrder = keep;
  matchTsStructures(tsEndsOf(getRuntypeName().ToStdString()) == TS_ENDS_XYZ);
  enableSave();
  refreshTsBox();
}

string CalcEd::tsMappingText()
{
  return p_qstTable.empty()
      ? "No atom mapping yet: pick the reactant and product."
      : p_qstDetail + "\n\n" + p_qstTable;
}

void CalcEd::showTsMapping()
{
  string text = tsMappingText();
  wxMessageBox(wxString::FromUTF8(text.c_str()), "Atom mapping",
               wxOK, this);
}
