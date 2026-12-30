/**
 * @file
 *
 * @author Jeff Daily
 *
 */

#include "util/UnitDisplay.H"
#include <iostream>
  using std::ofstream;
  using std::ostream;

#include <stdio.h>

#include "wx/image.h"
#include "wx/app.h"
#include "wx/weakref.h"
#include "wx/stopwatch.h"

#include "util/Preferences.H"
#include "util/PreferenceLabels.H"
#include "util/ResourceUtils.H"
#include "util/TDateTime.H"
#include "util/PrefDateTime.H"
#include <ctime>
#include "tdat/TFormula.H"
#include "tdat/Fragment.H"
#include "tdat/SpinMult.H"
#include "tdat/TProperty.H"
#include "tdat/PropVector.H"
#include "util/TempStorage.H"
#include "util/NullPointerException.H"

#include "dsm/EDSIFactory.H"
#include "dsm/JCode.H"
#include "util/Ecce.H"
#include "util/VizThumbnail.H"
#include <set>
#include "dsm/MdTask.H"
#include "dsm/PropertyTask.H"
#include "dsm/Resource.H"
#include "dsm/ResourceProperty.H"
#include "dsm/GridProperty.H"
#include "dsm/ResourceTool.H"
#include "dsm/Session.H"
#include "dsm/TaskJob.H"
#include "dsm/LaunchInfoRows.H"
#include "dsm/ICalculation.H"
#include "dsm/OrcaRIFitting.H"
#include "dsm/TCalculation.H"
#include "comm/AllocationQuery.H"
#include "dsm/ToolPropertyView.H"
#include "dsm/VDoc.H"

#include "wxgui/ewxButton.H"
#include "wxgui/ewxNonBoldLabel.H"
#include "wxgui/ewxSelectableText.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/EcceTool.H"
#include "wxgui/WxResourceImageList.H"
#include "wxgui/WxResourceTreeItemData.H"
#include "wxgui/WxState.H"

#include "CalcMgr.H"
#include "CalcMgrGUI.H"
#include "CalculationContextPanel.H"
#include "ProgressBox.H"
#include "CompareEnergies.H"
#include "util/JobProgress.H"

//  The Basis Set button and its rows are dropped for a code that has no basis
//  set; the registration (needsBasis of its theories) decides.
static bool noBasisView(Resource *res, ResourceTool *tool)
{
  if (tool->getName() != BASISTOOL) return false;
  TaskJob *task = dynamic_cast<TaskJob*>(res);
  const JCode *code = task ? task->application() : 0;
  return code && !code->usesBasisSet();
}

//  A code that has a basis but is not used with the Basis Set Tool (ECCE-QM:
//  quick picks in the editor) shows the button and rows, greyed out.
static bool basisToolOff(Resource *res, ResourceTool *tool)
{
  if (tool->getName() != BASISTOOL) return false;
  TaskJob *task = dynamic_cast<TaskJob*>(res);
  const JCode *code = task ? task->application() : 0;
  return code && code->getBasisSetToolHidden();
}

// wxGTK's fixed-position child container may still allocate widgets hidden
// through a sizer. Collapse inactive controls in the sizer while keeping the
// native child GTK-visible at zero size.
static void setSizerChildVisible(wxWindow *window, bool visible)
{
  wxSizer *sizer = window->GetContainingSizer();
  if (visible) {
    if (sizer) sizer->Show(window, true);
    window->Show(true);
  } else {
    if (sizer) sizer->Show(window, false);
    window->Show(true);
    window->SetSize(0, 0, 0, 0);
  }
}



static string formatDateTime(const string& stored) { return prefDateTime(stored); }

//  "category/name" as the Theory line shows it: the reference (RDFT, ROHF,
//  ...) decides whether the MOs come as one list or alpha + beta (#1560).
//  ECCE-QM stores only "DFT/DFT" or "SCF/HF"; its orbitals follow from the
//  multiplicity and the Unrestricted setting, as ai.ecceqm writes them, and
//  the tooltip gives the keyword (RKS/ROKS/UKS).  Unknown: unchanged.
static string theoryReference(const string& stored, ICalculation *calc,
                              GUIValues *params, wxString& tip)
{
  const size_t slash = stored.find('/');
  if (slash == string::npos) return stored;
  const string category = stored.substr(0, slash);
  string name = stored.substr(slash + 1);
  const bool generic = (category == "DFT" && name == "DFT") ||
                       (category == "SCF" && name == "HF");
  const SpinMult::SpinMultEnum sm = calc ? calc->spinMultiplicity()
                                         : SpinMult::unknown;
  if (generic && sm != SpinMult::unknown) {
    auto on = [params](const char *key) {
      GUIValue *v = params ? params->get(key) : 0;
      return v && v->getValueAsString() == "1";
    };
    const bool singlet = sm == SpinMult::singlet;
    //  An excited-state singlet and a broken-symmetry singlet are the
    //  exceptions ai.ecceqm makes to the Unrestricted setting.
    const bool unrestricted =
        (on("ES.Theory.ECCEQM.Unrestricted") &&
         !(singlet && on("ES.Theory.TDDFT.Use"))) ||
        (singlet && on("ES.Theory.ECCEQM.BrokenSymmetry"));
    const string ref = unrestricted ? "U" : singlet ? "R" : "RO";
    if (name == "DFT") tip = ref + "KS";
    return ref + name;
  }
  static const char *refs[] = {"RDFT", "RODFT", "UDFT", "RHF", "ROHF", "UHF"};
  for (const char *r : refs)
    if (name == r) return name;
  return name == category ? name : stored;
}



/**
 * Constructor with default parameters.
 */
CalculationContextPanel::CalculationContextPanel( CalcMgr * calcMgr,
                                               WxResourceTreeItemData *itemData,
                                               wxWindow *parent,
                                               wxWindowID id,
                                               const wxPoint& pos,
                                               const wxSize& size,
                                               long style ):
  ewxScrolledWindow(parent, id, pos, size, style),
  ContextPanelInterface(calcMgr),
  p_itemData(itemData),
  p_url(itemData ? itemData->getUrl() : EcceURL()),
  p_state(NULL),
  p_properties(NULL),
  p_inpProvProps(NULL),
  p_progressBox(NULL),
  p_progressSizer(NULL),
  p_launchHolder(NULL),
  p_launchTool(NULL)
{
  // set the scroll rate of the scrolled window
  SetScrollbars(10, 10, 0, 0);

  // generate the tool portion of the panel
  createControls();

  // the Launch Info values wrap to the width the panel has
  Bind(wxEVT_SIZE, [this](wxSizeEvent& e) { e.Skip(); ewxFitLaunchInfo(this); });

  // update data fields
  refresh();
}



/**
 * Destructor.
 */
CalculationContextPanel::~CalculationContextPanel( )
{
  p_itemData = 0;
}



/**
 * Updates all data fields to the current metadata property values.
 */
namespace {
std::string s_lastRefreshTimings;
}

std::string CalculationContextPanel::lastRefreshTimings()
{
  return s_lastRefreshTimings;
}

std::string CalculationContextPanel::fieldText(const std::string &name)
{
  ewxStaticText *w = dynamic_cast<ewxStaticText*>(FindWindow(name));
  return w ? std::string(w->GetLabel().ToUTF8()) : std::string("none");
}

/**
 * Updates all data fields to the current metadata property values.  The
 * fields are filled and laid out first; the slow parts (the progress
 * backfill, the thumbnail) follow from the event loop, so the pane paints
 * before them (#1237).
 */
void CalculationContextPanel::refresh()
{
  if (!p_itemData) return;
  wxStopWatch total, phase;
  long tProps = 0, tLaunch = 0;

  // update the properties first, since this is why refresh is likely being
  // called
  if (dynamic_cast<MdTask*>(p_itemData->getResource()))
  {
    p_inpProvProps = p_itemData->getResource()->getProps(true);
  }
  p_properties = p_itemData->getResource()->getProps();

  // The tools, their properties, and their views are defined in the 
  // ResourceDescriptor class.
  ResourceDescriptor &rd = ResourceDescriptor::getResourceDescriptor();

  // Define and initialize the toolPropertyViews multimap, as well as an
  // iterator to traverse it.
  multimap<int, pair<ResourceTool*,ToolPropertyView*> > toolPropertyViews;
  multimap<int, pair<ResourceTool*,ToolPropertyView*> >::iterator tpvIt;
  toolPropertyViews = rd.getToolPropertyViews(
      p_itemData->getResource()->getDescriptor());

  for (tpvIt = toolPropertyViews.begin();
       tpvIt != toolPropertyViews.end();
       tpvIt++) {
    if (tpvIt->second.first->getName() == BASISTOOL && !p_basisRows)
      continue;
    if (tpvIt->second.first->getName() == "Launcher")
      continue;

    // get the ResourceProperties for this tool and iterate through them
    multimap<int, ResourceProperty*> properties;
    multimap<int, ResourceProperty*>::iterator propIt;
    properties = tpvIt->second.second->getProperties();

    for (propIt = properties.begin(); propIt != properties.end(); propIt++) {
      setPropValue(propIt->second);
    }
  } 

  // lastly, the annotation is added if one exists
  // annotations don't search input providers since annotations are local to the
  // resource at hand
  wxWindow *annotationWin = FindWindow("annotation");
  ewxTextCtrl *annotationCtrl = dynamic_cast<ewxTextCtrl*>(annotationWin);
  NULLPOINTEREXCEPTION(annotationCtrl, "failed to reacquire annotation window");
  string annotation = "";
  p_properties->findValue(VDoc::getEcceNamespace() + ":annotation", annotation);
  // Stored notes are UTF-8 (the examples carry Å and Löwdin), whatever the locale.
  wxString shown = wxString::FromUTF8(annotation.c_str());
  if (shown.empty() && !annotation.empty()) shown = annotation;
  annotationCtrl->SetValue(shown);
  tProps = phase.Time();

  phase.Start();
  refreshLaunchInfo();
  tLaunch = phase.Time();

  p_storedProgress.clear();
  p_properties->findValue(VDoc::getEcceNamespace() + ":progress",
                          p_storedProgress);
  updateProgress();
  const bool needBackfill = p_storedProgress.empty() && p_calcMgr;

  // New values (a longer formula after a Save) need their columns widened.
  Layout();
  FitInside();
  // After a tool tab closed, GTK did not repaint the refilled pane until the
  // window lost and regained focus (#1237); ask for the paint explicitly.
  Refresh();

  const bool isTask = dynamic_cast<ChemistryTask *>(p_itemData->getResource()) != 0;
  const long tSync = total.Time();
  const string url = getUrl().toString();
  const string name = p_itemData->getResource()->getName();

  // manage memory
  if (p_properties != 0) delete p_properties;
  if (p_inpProvProps != 0) delete p_inpProvProps;
  p_properties = 0;
  p_inpProvProps = 0;

  // The panel can be replaced or the calculation changed before this runs.
  wxWeakRef<wxWindow> self(this);
  CallAfter([this, self, url, name, needBackfill, isTask, tSync,
             tProps, tLaunch]() {
    if (!self || getUrl().toString() != url) return;
    wxStopWatch sw;
    if (needBackfill) p_calcMgr->backfillProgress(getUrl());
    const long tBackfill = sw.Time();

    sw.Start();
    if (isTask) refreshThumbnail(url);
    const long tThumb = sw.Time();

    const long all = tSync + tBackfill + tThumb;
    char buf[512];
    snprintf(buf, sizeof buf,
             "ORGANIZER: refresh %s total=%ld props=%ld launch=%ld backfill=%ld thumb=%ld",
             name.c_str(), all, tProps, tLaunch, tBackfill, tThumb);
    s_lastRefreshTimings = buf;
    if (getenv("ECCE_TIMING") || getenv("ECCE_DIAG")) std::cerr << buf << std::endl;
  });
}

/**
 * Replaces the Builder button's icon by the stored thumbnail, or asks once
 * per session for one when the calculation has a structure but no thumbnail.
 */
void CalculationContextPanel::refreshThumbnail(const std::string &url)
{
  if (!p_itemData) return;
  ChemistryTask *chemTask = dynamic_cast<ChemistryTask *>(p_itemData->getResource());
  if (!chemTask) return;
  SFile *thumbnail = TempStorage::getTempFile();
  bool displayed = false;
  if (chemTask->getThumbnail(thumbnail)) {
    wxWindow *window = this->FindWindow(BUILDER);
    EcceTool *button = window ? dynamic_cast<EcceTool*>(window) : 0;
    if (button) {
      wxLogNull quiet;
      wxBitmap bitmap(thumbnail->path(), wxBITMAP_TYPE_JPEG);
      if (bitmap.IsOk()) {
        button->setBitMap(bitmap);
        displayed = true;
        if (getenv("ECCE_TIMING"))
          std::cerr << "Organizer: thumbnail displayed " << url << std::endl;
      } else {
        std::cerr << "Organizer: unreadable thumbnail " << url << std::endl;
      }
    }
  }
  thumbnail->remove();
  delete thumbnail;
  if (displayed) return;

  static std::set<string> asked;
  if (getenv("ECCE_NO_VIZIMAGES") || asked.count(url)) return;
  // Imported structures need not carry formula metadata. Read the structure
  // itself before deciding whether the generic icon is appropriate.
  // Marked before the read so a calculation without a structure is read once.
  asked.insert(url);
  const bool timing = getenv("ECCE_TIMING") != 0;
  // hasFragment() first: a failed getFragment() leaves its error on the
  // shared calculation, and the Calculation Editor then opens a new
  // calculation read-only, without its code bar.
  Fragment fragment;
  if (!chemTask->hasFragment() || !chemTask->getFragment(fragment) ||
      fragment.numAtoms() == 0) {
    if (timing)
      std::cerr << "Organizer: no structure for thumbnail " << url << std::endl;
    return;
  }
  if (timing)
    std::cerr << "Organizer: thumbnail requested " << url << std::endl;
  VizThumbnail::thumbnail(ORGANIZER, url);
}


//  Cores x wall time, to the completion date or, while running, to now.
static std::string launchCost(TaskJob *job, long processors)
{
  const std::string start = job->startDate(), end = job->completionDate();
  if (start.empty()) return "";
  const bool running = end.empty() &&
      job->getState() == ResourceDescriptor::STATE_RUNNING;
  if (end.empty() && !running) return "";
  const long s = TDateTime(start).toSeconds();
  const long e = running ? (long)time(NULL) : TDateTime(end).toSeconds();
  return LaunchInfoRows::coreHoursText(processors, s, e, running);
}


//  Wall time left while running; requested while queued; used once ended.
static std::string launchWallTime(TaskJob *job, const std::string& maxwall)
{
  const long limit = LaunchInfoRows::maxWallSeconds(maxwall);
  const std::string start = job->startDate(), end = job->completionDate();
  const ResourceDescriptor::RUNSTATE st = job->getState();
  if (!end.empty() && !start.empty())
    return LaunchInfoRows::wallTimeText(limit, LaunchInfoRows::ENDED,
        TDateTime(start).toSeconds(), TDateTime(end).toSeconds());
  if (!start.empty() && (st == ResourceDescriptor::STATE_RUNNING ||
                         st == ResourceDescriptor::STATE_WAITING))
    return LaunchInfoRows::wallTimeText(limit, LaunchInfoRows::RUNNING,
        TDateTime(start).toSeconds(), (long)time(NULL));
  if (st == ResourceDescriptor::STATE_SUBMITTED)
    return LaunchInfoRows::wallTimeText(limit, LaunchInfoRows::WAITING, 0, 0);
  return "";
}


/**
 * Builds the Launch Info block (see LaunchInfoRows.H): rows with nothing to
 * show are not made.
 */
void CalculationContextPanel::refreshLaunchInfo()
{
  if (!p_launchHolder || !p_itemData) return;
  p_launchHolder->Clear(true);

  LaunchInfoRows::Input in;
  TaskJob *job = dynamic_cast<TaskJob*>(p_itemData->getResource());
  if (job) {
    Launchdata launch = job->launchdata();
    in.machine = launch.machine;
    in.processors = launch.totalprocs;
    in.queue = launch.queue;
    in.jobId = job->jobdata().jobid;
    if (ResourceUtils::stringToState(job->getProp(
            VDoc::getEcceNamespace() + ":state")) ==
        ResourceDescriptor::STATE_SUBMITTED)
      in.queueWait = job->getProp(VDoc::getEcceNamespace() + ":queueWait");
    in.startDate = formatDateTime(job->startDate());
    in.completionDate = formatDateTime(job->completionDate());
    in.coreHours = launchCost(job, launch.totalprocs);
    in.booked = LaunchInfoRows::bookedText(launch.totalprocs,
        LaunchInfoRows::maxWallSeconds(launch.maxwall));
    in.wallTime = launchWallTime(job, launch.maxwall);
    if (!launch.machine.empty()) {
      in.allocation = AllocationQuery::account(launch);
    }
    // An MD task's input is made in its own steps.
    if (job->getState() == ResourceDescriptor::STATE_CREATED &&
        dynamic_cast<ICalculation*>(job) && !dynamic_cast<MdTask*>(job)) {
      string formula;
      p_properties->findValue(VDoc::getEcceNamespace() + ":empiricalFormula",
                              formula);
      in.notReady = LaunchInfoRows::notReadyText(formula);
    }
  }
  if (p_launchTool)
    p_launchTool->SetToolTip(in.notReady.empty() ? wxString()
        : "Not ready: " + wxString::FromUTF8(in.notReady.c_str()));
  wxSizer *block = ewxLaunchInfoBlock(this, LaunchInfoRows::build(in));
  p_launchHolder->Add(block);
  // The values of every block start at one x (#657).
  vector<wxSizer*> aligned(p_firstGrids.begin(), p_firstGrids.end());
  aligned.push_back(block);
  ewxAlignLabelColumns(aligned);
  Layout();
  ewxFitLaunchInfo(this);
  Layout();
  FitInside();
}



void CalculationContextPanel::updateProgress()
{
  if (!p_progressBox || !p_itemData) return;
  const ResourceDescriptor::RUNSTATE state = ResourceUtils::stringToState(
      p_itemData->getResource()->getProp(VDoc::getEcceNamespace() + ":state"));
  const bool finished = state >= ResourceDescriptor::STATE_COMPLETED;

  string text = p_storedProgress;
  double received = 0;
  string live;
  double liveAt = 0;
  if (p_calcMgr && p_calcMgr->liveProgress(getUrl(), live, liveAt)) {
    text = live;
    received = liveAt;
  }
  // A rerun resets the state, and a queued job has produced nothing yet:
  // until it runs, any snapshot is the previous run's.
  if (state < ResourceDescriptor::STATE_RUNNING) {
    text.clear();
    p_storedProgress.clear();
    if (p_calcMgr) p_calcMgr->forgetProgress(getUrl());
  }

  // Read once: the property comes from the data server.
  if (finished && !p_energyRead) {
    p_energyRead = true;
    PropertyTask *task = dynamic_cast<PropertyTask*>(p_itemData->getResource());
    vector<double> frequencies;
    PropVector *freq = task ? dynamic_cast<PropVector*>(task->getProperty("VIBFREQ")) : 0;
    if (freq)
      for (int i = 0; i < freq->rows(); ++i) frequencies.push_back(freq->value(i));
    p_progressBox->setFrequencies(frequencies);
    const FinalEnergy fe = finalEnergyOf(task);
    const bool scanned = fe.scanned, hof = fe.heat;
    if (fe.found) {
      string unit = scanned || fe.ts ? "Hartree"
                        : fe.units == "NA" ? "" : unitLabel(fe.units);
      // Every energy in the box is Eh with six decimals and a real minus (#826).
      if (unit == "Hartree" || unit == "hartree") unit = "Eh";
      const string value = valueLabel(fe.value, 6, unit == "Eh");
      string shown = value;
      if (!shown.empty() && shown[0] == '-') shown.replace(0, 1, "\xe2\x88\x92");
      // What the code's own output says the final energy contains.
      string contains;
      if (!scanned && !hof && !fe.ts) {
        JobProgress cp;
        if (cp.parse(text)) {
          const string d = cp.fieldOf("result", "disp"), g = cp.fieldOf("result", "gcp");
          if (!d.empty() || !g.empty()) {
            contains = " (SCF";
            if (!d.empty()) contains += " + " + d;
            if (!g.empty()) contains += " + " + g;
            contains += ")";
          }
        }
      }
      char line[160];
      snprintf(line, sizeof line, "%s %s%s%s",
               scanned ? "Final energy (last scan point)"
                       : fe.ts ? "TS energy" : hof ? "Heat of formation" : "Final energy",
               shown.c_str(), unit.empty() ? "" : (" " + unit).c_str(), contains.c_str());
      p_progressBox->setFinalEnergy(line, value, unit);
      // A dynamics run's result is the average over the run, not the last step.
      JobProgress jp;
      double avg, sd;
      if (!scanned && !hof && jp.parse(text) && jp.average("gmx-etot", avg, sd)) {
        const string v = valueLabel(avg, 6, unit == "Eh");
        string vs = v;
        if (!vs.empty() && vs[0] == '-') vs.replace(0, 1, "\xe2\x88\x92");
        char avgLine[160];
        snprintf(avgLine, sizeof avgLine, "Total energy %s \xc2\xb1 %.2g%s (average)",
                 vs.c_str(), sd, unit.empty() ? "" : (" " + unit).c_str());
        p_progressBox->setFinalEnergy(avgLine, v, unit);
      }
    } else if (!fe.none.empty()) {
      p_progressBox->setFinalEnergy("No TS energy: " + fe.none);
    }
  }

  p_progressBox->setStopped(state == ResourceDescriptor::STATE_UNSUCCESSFUL ||
                            state == ResourceDescriptor::STATE_KILLED
      ? p_itemData->getResource()->getProp(VDoc::getEcceNamespace() + ":runStatusReason")
      : string(), state == ResourceDescriptor::STATE_KILLED);
  p_progressBox->setWarning(state == ResourceDescriptor::STATE_COMPLETED ||
                            state == ResourceDescriptor::STATE_LOADED
      ? p_itemData->getResource()->getProp(VDoc::getEcceNamespace() + ":runStatusReason")
      : string());
  const bool queued = state == ResourceDescriptor::STATE_SUBMITTED;
  p_progressBox->setQueued(
      queued,
      atof(p_itemData->getResource()->getProp(
               VDoc::getEcceNamespace() + ":submitdate").c_str()),
      p_itemData->getResource()->getProp(
          VDoc::getEcceNamespace() + ":job_jobid"),
      queued && p_calcMgr ? p_calcMgr->lastChecked(p_itemData->getResource())
                          : 0);
  double lastHeard = 0;
  const bool lost = p_calcMgr &&
      p_calcMgr->outOfContact(p_itemData->getResource(), lastHeard, queued);
  if (p_state) p_state->setOutOfContact(lost && !queued);
  if (ICalculation *calc = dynamic_cast<ICalculation*>(p_itemData->getResource()))
    p_progressBox->setSearch(JobProgress::searchOf(calc->runtype().name()));
  if (TaskJob *task = dynamic_cast<TaskJob*>(p_itemData->getResource()))
    if (task->application() && task->application()->missingPack().empty())
      p_progressBox->setDescriptor(Ecce::codeFile(Ecce::CodeParsers,
                                   task->application()->parseDescriptor()));
  const bool resized = p_progressBox->set(text, received, finished,
                                          state == ResourceDescriptor::STATE_COMPLETED,
                                          lost ? lastHeard : 0,
                                          lost && p_calcMgr
                                          ? p_calcMgr->machineCheckLines(getUrl())
                                          : vector<string>());
  placeProgress(state >= ResourceDescriptor::STATE_COMPLETED);
  const bool show = p_progressBox->wanted();
  if (show != GetSizer()->IsShown(p_progressSizer)) {
    GetSizer()->Show(p_progressSizer, show);
    p_progressBox->Show(true);
    if (!show) p_progressBox->SetSize(0, 0, 0, 0);
    Layout();
    FitInside();
  } else if (show && resized) {
    Layout();
    FitInside();
  }
}


/**
 * Progress stands above the Viewer while the job runs.  Once it has ended the
 * results come first, or the Viewer button is out of sight on a small screen.
 */
void CalculationContextPanel::placeProgress(bool ended)
{
  wxSizer *anchor = ended ? p_lastToolRow : p_launcherRow;
  if (!anchor || p_progressAfter == anchor) return;
  p_progressAfter = anchor;
  wxSizer *top = GetSizer();
  const bool shown = top->IsShown(p_progressSizer);
  top->Detach(p_progressSizer);
  size_t at = 0;
  while (at < top->GetItemCount() && top->GetItem(at)->GetSizer() != anchor) at++;
  top->Insert(at + 1, p_progressSizer, wxSizerFlags().Expand().Border());
  top->Show(p_progressSizer, shown);
  p_progressBox->Show(true);
  if (!shown) p_progressBox->SetSize(0, 0, 0, 0);
  Layout();
  FitInside();
}


std::pair<int, int> CalculationContextPanel::rowOrder() const
{
  return std::make_pair(
      p_lastToolRow ? p_lastToolRow->GetPosition().y + p_lastToolRow->GetSize().y : -1,
      p_progressBox ? p_progressBox->GetPosition().y : -1);
}


/**
 * Generates the tools and their corresponding data displays.
 */
void CalculationContextPanel::createControls()
{
  // The tools, their properties, and their views are defined in the 
  // ResourceDescriptor class.
  ResourceDescriptor &rd = ResourceDescriptor::getResourceDescriptor();

  // Define and initialize the toolPropertyViews multimap, as well as an
  // iterator to traverse it.
  multimap<int, pair<ResourceTool*,ToolPropertyView*> > toolPropertyViews;
  multimap<int, pair<ResourceTool*,ToolPropertyView*> >::iterator tpvIt;
  toolPropertyViews = rd.getToolPropertyViews(
      p_itemData->getResource()->getDescriptor());

  // generate the main sizer for this panel
  this->SetSizer(new wxBoxSizer(wxVERTICAL));

  // Now generate, for each tool/properties set, a sizer and populate it with
  // a button to represent the tool and a grid of the Resource's metadata
  // associated with the tool.
  wxBoxSizer *sizer;
  vector<EcceTool*> toolButtons;
  for (tpvIt = toolPropertyViews.begin();
       tpvIt != toolPropertyViews.end();
       tpvIt++) {
    if (noBasisView(p_itemData->getResource(), tpvIt->second.first))
      continue;
    if (tpvIt->second.first->getName() == BASISTOOL) p_basisRows = true;
    pair<ResourceTool*,ToolPropertyView*> pairRT_TPV = tpvIt->second;

    // create the sizer for this tool
    sizer = new wxBoxSizer(wxHORIZONTAL);

    // create the button for this tool and add it to its sizer
    EcceTool *toolButton = createToolButton(pairRT_TPV.first);
    toolButtons.push_back(toolButton);
    if (basisToolOff(p_itemData->getResource(), pairRT_TPV.first)) {
      toolButton->Enable(false);
      toolButton->SetToolTip("This code picks its basis set in the "
                             "Calculation Editor, not in the Basis Set Tool.");
    }
    // these variables help format the grid used to display the data
    int rows = 4;       // max number of rows to use in the grid
    const bool isLauncher = pairRT_TPV.first->getName() == "Launcher";
    if (isLauncher) p_launchTool = toolButton;
    // The Launch Info block grows and shrinks with the rows it has; the
    // button stays level with its first row (#753).
    sizer->Add(toolButton,
          0,                        // do not stretch horizontally
          (isLauncher ? wxALIGN_TOP : wxALIGN_CENTER_VERTICAL)|
          wxALL,                    // make border all around
          1);                       // set border width to 1

    int cols = 2;       // max number of columns to use in the grid
    int vgap = 0;       // size of vertical gap between children in the grid
    int hgap = 5;       // size of horizontal gap between children in the grid
    int currentRow = 0; // current row in grid being filled with children
    wxFlexGridSizer *grid = new wxFlexGridSizer(
        rows,   // number of rows to use
        cols,   // number of coluns to use
        vgap,   // size of vertical gap between children
        hgap);  // size of horizontal gap between children
    if (!isLauncher) p_firstGrids.push_back(grid);

    // get the ResourceProperties for this tool and iterate through them
    multimap<int, ResourceProperty*> properties;
    multimap<int, ResourceProperty*>::iterator propIt;
    if (!isLauncher)
      properties = pairRT_TPV.second->getProperties();

    for (propIt = properties.begin(); propIt != properties.end(); propIt++) {
      // For the properties grid, increment current row so we know which row we 
      // are currently writing on.
      currentRow++;

      // add the property label to the grid
      grid->Add(createPropLabel(propIt->second),
          0,            // do not stretch,
          wxALIGN_LEFT| // place in left
          wxALIGN_TOP|  //    upper area of grid cell,
          wxALL,        // and make border all around
          1);           // of border with 1

      // add the property container to the grid
      grid->Add(createPropHolder(propIt->second),
          0,            // do not stretch,
          wxALIGN_LEFT| // place in left
          wxALIGN_TOP|  //    upper area of grid cell,
          wxALL,        // and make border all around
          1);           // of border width 1

      // If the current grid sizer is full (reached max number of rows), create
      // a new grid sizer after adding the full one to the current tool/prop
      // sizer
      if (currentRow % rows == 0)
      {
        sizer->Add(grid, 
            0,            // do not stretch,
            wxALIGN_LEFT| // place in left
            wxALIGN_TOP|  //    upper area of tool/prop sizer
            wxALL,        // and make border all around
            1);           // of border width 1

        sizer->Add(30,0); // spacer only in width

        grid = new wxFlexGridSizer(
            rows,   // number of rows to use (see above)
            cols,   // number of coluns to use (see above)
            vgap,   // size of vertical gap between children (see above)
            hgap);  // size of horizontal gap between children (see above)
      }
    } // end of ResourceProperties for loop

    // The Launcher rows are two columns of their own (#648), filled by
    // refreshLaunchInfo() from what is known.
    if (isLauncher) {
      p_launchHolder = new wxBoxSizer(wxVERTICAL);
      sizer->Add(p_launchHolder, 0, wxALIGN_LEFT | wxALIGN_TOP | wxALL, 1);
      delete grid;
      grid = NULL;
    }

    // add the grid sizer we were last filling when we ran out of properties to
    // display in it
    if (grid)
      sizer->Add(grid,
        0,            // do not stretch,
        wxALIGN_LEFT| // place in left
        wxALIGN_TOP|  //    upper area of tool/prop sizer
        wxALL,        // and make border all around
        1);           // of border width 1

    // finally, add the completely generated button and metadata grid (contained
    // in their own sizer, remember) to the main panel sizer
    GetSizer()->Add(sizer,
        0,                        // do not stretch,
        wxALIGN_LEFT|             // place as far left as possible,
        wxALIGN_CENTER_VERTICAL|  // center vertically,
        wxALL,                    // and make border all around
        5);                       // of border width 5
    if (isLauncher) p_launcherRow = sizer;
    p_lastToolRow = sizer;

    // A running job's progress goes between the launcher and the viewer
    // rows; hidden until there is some (#284).
    if (pairRT_TPV.first->getName() == "Launcher" && !p_progressBox) {
      // The box draws its own heading, which folds it.
      p_progressSizer = new wxBoxSizer(wxVERTICAL);
      p_progressBox = new ProgressBox(this);
      p_progressAfter = sizer;
      p_progressBox->setActionHandler([this](int action) {
        if (p_calcMgr) p_calcMgr->progressAction(action, p_itemData);
      });
      p_progressBox->setRelayout([this]() { Layout(); FitInside(); });
      p_progressBox->setRecheck([this]() { updateProgress(); });
      p_progressSizer->Add(p_progressBox, wxSizerFlags(1).Expand().Border());
      GetSizer()->Add(p_progressSizer, wxSizerFlags().Expand().Border());
      GetSizer()->Hide(p_progressSizer);
      p_progressBox->Show(true);
      p_progressBox->SetSize(0, 0, 0, 0);
    }
  } // end of ToolPropertyView for loop

  // One width for every button, the widest label's, so that the property
  // columns beside them line up.
  int buttonWidth = 0;
  for (EcceTool *b : toolButtons)
    buttonWidth = wxMax(buttonWidth, b->GetMinSize().x);
  for (EcceTool *b : toolButtons)
    b->SetMinSize(wxSize(buttonWidth, b->GetMinSize().y));

  // the annotation is added last
  // we used to check for blank annotations, but we wanted to emphasize the use
  // of annotations so now they always appear

  // fill all the space between the tool/prop sizers and the annotation
  GetSizer()->AddStretchSpacer();

  // create the button which launches the edit session
  ewxButton *button = new ewxButton(this,
      // unique id given to connect event handling later
      CalcMgrGUI::wxID_ANNOTATION,    
      "Annotation:",      // button label
      wxDefaultPosition,  // default only because I want to use
      wxDefaultSize,      //    a non-default style next
      wxBU_EXACTFIT);     // size of button is just bigger than label

  // add the button to the main panel sizer
  GetSizer()->Add(button, 
      0,                // do not stretch,
      wxALIGN_LEFT|     // place as far left as possible,
      wxLEFT|           // make a border to the left
      wxTOP,            //    and at the top
      5);               // of border width 5

  // attach an event handler to the button click
  Connect( CalcMgrGUI::wxID_ANNOTATION, 
           wxEVT_COMMAND_BUTTON_CLICKED,
           wxCommandEventHandler( CalculationContextPanel::OnButtonClick) );

  // the text control to display the annotation in
  ewxTextCtrl *anno = new ewxTextCtrl(this, 
      wxID_ANY,           // don't care what id it has,
      "",                 // don't put any default text inside
      wxDefaultPosition,  // default only because I want to use
      wxDefaultSize,      //    a non-default style next
      wxTE_MULTILINE|     // text will display on multiple lines with scrollbar,
      wxTE_READONLY|      // text cannot be edited,
      wxTE_WORDWRAP,      // and wrap long lines at word boundaries
      wxDefaultValidator, // default only because I want non-default name next
      "annotation");      // the name of the control, should be unique
  // the text control employs its own generic validator internally if one is not
  // used at creation time.  Reset validator to the one we wanted.
  anno->SetValidator(wxDefaultValidator);
  // Without a small minimum the control's best size (the whole line) widens
  // the panel instead of wrapping.
  anno->SetMinSize(wxSize(anno->FromDIP(60), anno->FromDIP(60)));

  // add the text control to the main sizer
  GetSizer()->Add(anno, 
      0,        // do not stretch vertically,
      wxEXPAND| // but stretch horizontally
      wxALL,    // make a border all around
      5);       // of border width 5
}



/**
 * Given a ResourceTool, create and return a button for the tool app.
 *
 * @param resTool   the ResourceTool to create a button for
 * @return          the wxBitmapButton of the new button
 */
EcceTool* CalculationContextPanel::createToolButton(ResourceTool *resTool)
{
  // The MD editors are registered once, as NWChem's, and also edit the
  // GROMACS tasks: name the code of the task shown.
  wxString label = resTool->getLabel();
  if (label.StartsWith("NWChem MD ")) {
    string app = p_itemData->getResource()->getProp(
                     VDoc::getEcceNamespace() + ":application");
    if (!app.empty() && app.compare(0, 6, "NWChem") != 0)
      label = wxString::FromUTF8(app.c_str()) + label.Mid(6);
  }
  EcceTool * tool = new EcceTool(this, resTool, label);
  Connect( resTool->getId(),
           wxEVT_COMMAND_BUTTON_CLICKED,
           wxCommandEventHandler( CalculationContextPanel::OnButtonClick) );

  return tool;
}



/**
 * Given a ResourceProperty, create a named label inside a wxBoxSizer and
 * return it.
 *
 * @param resProp   the ResourceProperty to create a label for
 * @return          the wxBoxSizer containing the new label
 */
wxBoxSizer* CalculationContextPanel::createPropLabel(ResourceProperty *resProp)
{
  // the sizer to return, containing the controls we need
  wxBoxSizer* box = new wxBoxSizer(wxHORIZONTAL);

  // the type of property doesn't matter, all properties have labels
 
  // create the label
  ewxNonBoldLabel *text = new ewxNonBoldLabel(this, 
      wxID_STATIC,              // don't care about the id
      resProp->getLabel(),  // text for use in label
      wxDefaultPosition,        // default only because I want to use a
      wxDefaultSize,            //    unique name next
      0,                        // no special styles set (default)
      resProp->getLabel()); // how we will refer to this window later
  ewxMakeSelectable(text);  // names can be selected and copied too (#408)

  // add label to sizer to return
  box->Add(text,
      0,                        // make horizontally unstretchable
      wxALIGN_LEFT|             // no border, but align left and
      wxALIGN_CENTER_VERTICAL); // center it up/down

  return box;
}



/**
 * Given a ResourceProperty, create a property field (wxBoxSizer) and return it.
 *
 * @param resProp   the ResourceProperty to create property windows for
 * @return          the wxBoxSizer containing the new property windows
 */
wxBoxSizer* CalculationContextPanel::createPropHolder(ResourceProperty *resProp)
{
  // get the type of the property, which determines what controls to create
  GridProperty::PropertyType type = resProp->getType();

  // the sizer to return, containing the controls we need
  wxBoxSizer* box = new wxBoxSizer(wxHORIZONTAL);

  // all property fields contain at least a text portion which occurs last in
  // sizer, so handle all special property cases first
  if (type == GridProperty::PT_RESOURCE_ICON)
  {
    // create bitmap from image list
    wxBitmap codeBitmap(WxResourceImageList::getCodeBitmap(
                        p_itemData->getResource()));

    // create the static bitmap from the above bitmap
    wxStaticBitmap *code = new wxStaticBitmap(this, 
        wxID_STATIC,        // don't really care about the id
        codeBitmap,         // bitmap image to show
        wxDefaultPosition,  // position required explicitly, but we default
        wxDefaultSize,      // default so we can get to "name"
        0,                  // default style
        "codeBitmap");      // so we can find this window later

    // add static bitmap to sizer to return
    box->Add(code,
        0,
        wxALIGN_LEFT|
        wxALIGN_CENTER_VERTICAL);

    box->AddSpacer(5); // spacer
  }
  else if (type == GridProperty::PT_RUNSTATE_ICON)
  {
    p_state = new WxState(this);
    box->Add(p_state,
        0,                        // do not stretch
        wxALIGN_LEFT|             // place in left
        wxALIGN_CENTER_VERTICAL); //    upper corner of sizer

    box->AddSpacer(5); // spacer
  }


  // create the text portion of the property
  ewxStaticText *text = new ewxStaticText(this, 
      wxID_STATIC,              // don't really care about the id
      "",                       // temporary place-holder for real value
      wxDefaultPosition,        // default only because I want to give a
      wxDefaultSize,            //      unique name next
      0,                        // no special styles set (default)
      resProp->getName());  // how we will refer to this window later
  ewxMakeSelectable(text);  // values can be selected and copied (#408)

  // add text portion of the property to sizer to return
  box->Add(text,
      0,                        // make horizontally unstretchable
      wxALIGN_LEFT|             // no border, but align left and
      wxALIGN_CENTER_VERTICAL); // center it up/down

  return box;
}



/**
 * Given the ResourceProperty, find both the label and the property windows and
 * update their values if needed.
 *
 * @param resProp   the ResourceProperty to update the display for
 */
void CalculationContextPanel::setPropValue(ResourceProperty* resProp)
{
  // get the type of the property, which determines what controls to create
  GridProperty::PropertyType type = resProp->getType();

  // get the label for this property
  wxWindow *labelWin = FindWindow(resProp->getLabel());
  ewxNonBoldLabel *label = dynamic_cast<ewxNonBoldLabel*>(labelWin);
  NULLPOINTEREXCEPTION(label, "failed to relocate label window");

  // get the text field associated with the property
  wxWindow *propWin = FindWindow(resProp->getName());
  ewxStaticText *prop = dynamic_cast<ewxStaticText*>(propWin);
  NULLPOINTEREXCEPTION(prop, "failed to relocate property window");

  // get the property value string for this property from either the 
  // calculation's own set of properties or its input providers, depending on 
  // its setting
  string valuestr = "";
  if (resProp->getReadOnly()) { // use own properties
    p_properties->findValue(resProp->getQName(), valuestr);
  } else {
    p_inpProvProps->findValue(resProp->getQName(), valuestr);
  }

  // Calculations not set up in the Calculation Editor (script, recipe,
  // series) store no open-shell count or ORCA RI auxiliary basis; show what
  // the editor would have stored rather than a blank.
  ICalculation *icalc = dynamic_cast<ICalculation*>(p_itemData->getResource());
  const string pname = resProp->getName();
  if (icalc && pname == "openshells" && valuestr.empty()) {
    const SpinMult::SpinMultEnum sm = icalc->spinMultiplicity();
    if (sm != SpinMult::unknown) valuestr = std::to_string((int)sm - 1);
  }
  if (icalc && pname == "chargeFittingName" &&
      (valuestr.empty() || valuestr == "None")) {
    GUIValues *params = icalc->guiparams();
    const string auxiliary = OrcaRIFitting::resolve(icalc, params).auxiliary;
    if (!auxiliary.empty()) valuestr = auxiliary;
    delete params;
  }

  // Empty metadata fields take no sizer space, while their GTK widgets remain
  // visible at zero size so scrolling cannot allocate a hidden child.
  const bool show = !valuestr.empty() || resProp->getDisplay();
  setSizerChildVisible(label, show);
  setSizerChildVisible(prop, show);

  // the property might need special formatting or other considerations based
  // on its type
  if (type == GridProperty::PT_CDATA)
  {
    if (resProp->getName() == "empiricalFormula")
      valuestr = TFormula::hillOrder(valuestr);
    //  "DFT/RDFT" alone does not say which functional ran (#611); the ORCA
    //  RI mode changes the result too (#894).
    wxString theoryTip;
    if (resProp->getName() == "theory") {
      ICalculation *calc = dynamic_cast<ICalculation*>(p_itemData->getResource());
      GUIValues *params = calc ? calc->guiparams() : 0;
      const bool dft = valuestr.compare(0, 4, "DFT/") == 0;
      valuestr = theoryReference(valuestr, calc, params, theoryTip);
      if (dft) {
        GUIValue *value = params ? params->get("ES.Theory.DFT.XCFunctionals") : 0;
        string functional = value ? value->getValueAsString() : string();
        const size_t paren = functional.find(" (");
        if (paren != string::npos) functional.erase(paren);
        if (!functional.empty()) valuestr += " \xc2\xb7 " + functional;
      }
      const string ri = OrcaRIFitting::resolve(calc, params).mode;
      if (!ri.empty()) valuestr += " \xc2\xb7 " + ri;
      delete params;
    }
    // The middle dot above is UTF-8; plain conversion reads it as the
    // locale's charset (Latin-1 on Windows).
    wxString label = wxString::FromUTF8(valuestr.c_str());
    if (label.empty() && !valuestr.empty()) label = valuestr;
    prop->SetLabel(label);
    if (resProp->getName() == "theory") prop->SetToolTip(theoryTip);
  }
  else if (type == GridProperty::PT_DATE_TIME)
  {
    valuestr = formatDateTime(valuestr);
    prop->SetLabel(valuestr);
  }
  else if (type == GridProperty::PT_CHECK)
  {
    if (valuestr == "true")
    {
      prop->SetLabel("Yes");
    }
    else if (valuestr == "false")
    {
      prop->SetLabel("No");
    }
    else if (valuestr == "Y")
    {
      prop->SetLabel("Spherical");
    }
    else if (valuestr == "N")
    {
      prop->SetLabel("Cartesian");
    }
    else
    {
      prop->SetLabel("");
    }

  }
  else if (type == GridProperty::PT_ICON)
  {
  }
  else if (type == GridProperty::PT_RESOURCE_ICON)
  {
    prop->SetLabel(valuestr);
    // update the resource icon, too
    // needed for ES calc application type changes
    wxWindow *codeWin = FindWindowByName("codeBitmap");
    wxStaticBitmap *codeBitmapWin = dynamic_cast<wxStaticBitmap*>(codeWin);
    wxBitmap codeBitmap(WxResourceImageList::getCodeBitmap(
                        p_itemData->getResource()));
    codeBitmapWin->SetBitmap(codeBitmap);
  }
  else if (type == GridProperty::PT_RUNSTATE_ICON)
  {
    p_state->setRunState(ResourceUtils::stringToState(valuestr));
    prop->SetLabel(p_itemData->getName());
  }
  else if (type == GridProperty::PT_UNDEFINED)
  {
  }
}



/**
 * Event handler for button clicks.
 * The panel contains buttons which are clicked.  These buttons have the same
 * integer ID as the tools envoked from the Tools menu.  This would usually
 * cause some serious errors if these button events were to propagate up to its
 * parent, the Organizer, since the buttons generate a 
 * wxEVT_COMMAND_BUTTON_CLICKED which is not entirely compatible with 
 * wxEVT_COMMAND_MENU_SELECTED. In that case, the event's type needs to change.
 */
void CalculationContextPanel::OnButtonClick(wxCommandEvent &event)
{
  event.SetEventType(wxEVT_COMMAND_MENU_SELECTED);
  event.Skip(); // continue processing up the event ladder (go to Organizer)
}

