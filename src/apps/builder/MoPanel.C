#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
   using std::fill;
   using std::reverse;
#include <cmath>
#include <wx/tooltip.h>
#include <cstdio>
#include <limits>
#include <utility>
  using std::make_pair;

#include <wx/link.h>
#include <wx/msgdlg.h>
#include <wx/stopwatch.h>
#include <wx/settings.h>
#include <wx/textctrl.h>

#include "PointNote.H"
#include "MoDiagramPanel.H"
#include "util/EnergyUnitChoice.H"
#include "util/EventDispatcher.H"
#include "util/InternalException.H"
#include "util/PreferenceLabels.H"
#include "util/NullPointerException.H"

#include "dsm/ICalcUtils.H"
#include "tdat/FrontierLevels.H"
#include "tdat/MoAoBasis.H"
#include "tdat/ShellLabel.H"
#include "tdat/SpinTables.H"
#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "inv/ChemKit/ChemColor.H"
#include "viz/SGFragment.H"
#include <wx/dcclient.h>
#include <wx/checkbox.h>
#include <wx/gauge.h>
#include "tdat/DensityPlane.H"
#include "tdat/Fukui.H"
#include "tdat/PropTable.H"
#include "tdat/PropVector.H"
#include "tdat/PropVecString.H"
#include "tdat/RadialDist.H"
#include "tdat/SingleGrid.H"

#include "dsm/TGBSConfig.H"
#include "dsm/IPropCalculation.H"
#include "dsm/ICalculation.H"
#include "dsm/PropFactory.H"

#include "wxgui/ewxConfig.H"
#include "SurfaceStyle.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxNumericValidator.H"
#include "wxgui/ewxMessageDialog.H"
#include "XYPlotCanvas.H"
#include "wxgui/ewxProgressDialog.H"
#include "util/ProgressMonitor.H"
#include "wxgui/ewxCheckBox.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/SliderCombo.H"
#include "wxgui/WindowEvent.H"
#include "wxgui/WxColorSchemeButton.H"

#include "viz/ComputeMoCmd.H"
#include "viz/DotCloudNode.H"
#include "viz/IsoSurfaceCmd.H"
#include "viz/IsoValueCmd.H"
#include "viz/SurfDisplayTypeCmd.H"

#include "wxviz/WxVizToolFW.H"

#include "Builder.H"
#include "MolSurfaceView.H"
#include "MoPanel.H"
#include "DensityMapPanel.H"
#include "GridDlg.H"
#include "MoCoeffs.H"

//  The MO diagram is always canonical; it labels itself while the table
//  lists the localised set.
static void tellDiagrams(IPropCalculation *calc, bool localised,
                         const wxWindow *owner)
{
   if (calc == 0) return;
   for (PropertyPanel *p : PropertyPanel::getPanels(calc->getURL().toString(), "", owner))
      if (MoDiagramPanel *d = dynamic_cast<MoDiagramPanel*>(p))
         d->orbitalSetChanged(localised);
}

namespace {
//  Height of a label's text as drawn, all its lines.
int multiLineHeight(wxStaticText *t)
{
   wxClientDC dc(t);
   dc.SetFont(t->GetFont());
   return dc.GetMultiLineTextExtent(t->GetLabel()).y;
}
}



namespace {
struct FieldLabel { const char *key; const char *label; const char *description; };
const FieldLabel surfaceFields[] = {
   {"Density", "Density", "Total electron density ρ(r). The surface encloses the region where ρ exceeds the isovalue (au)."},
   {"Spin Density", "Spin Density", "ρ_α - ρ_β: where the unpaired electrons are; the two colours mark alpha and beta excess."},
   {ESP_FIELD_TYPE, "ESP on Density", "Electrostatic potential on a density surface: red negative (electron-rich), blue positive."},
   {ELF_FIELD_TYPE, "ELF", "Electron localisation function, 0 to 1; values near 1 mark localised pairs: bonds, lone pairs, core shells."},
   {LOL_FIELD_TYPE, "LOL", "Localised orbital locator, 0 to 1; as ELF, with sharper separation between basins."},
   {NCI_FIELD_TYPE, "NCI", "Reduced density gradient at low density, coloured by sign(λ2)ρ: blue hydrogen bonds and other attraction, green weak contacts with little density overlap, red steric repulsion."},
   {"Molecular surface", "Molecular surface", "The molecule as a ball of the probe radius touches it (solvent-excluded, Connolly). From the atoms alone."},
   {"Solvent-accessible surface", "Solvent-accessible surface", "Where the centre of a ball of the probe radius can go: a probe radius outside the molecular surface. From the atoms alone."},
   {DEFORMATION_FIELD_TYPE, DensityPlane::DEFORMATION_NAME, "What bonding does to the density: blue where the molecule has more than its free atoms (bonds, lone pairs), red where it has less."},
   {Fukui::nameOf(Fukui::PLUS_LUMO), "Fukui f+ (from the LUMO)", "Where the molecule takes up an electron, estimated from this calculation alone: the density of the lowest empty orbital (frontier orbital approximation)."},
   {Fukui::nameOf(Fukui::MINUS_HOMO), "Fukui f- (from the HOMO)", "Where the molecule gives an electron away, estimated from this calculation alone: the density of the highest occupied orbital (frontier orbital approximation)."},
   {Fukui::nameOf(Fukui::PLUS), "Fukui f+", "Where the molecule takes up an electron: the density with one electron more, minus this one. Blue gains, red loses."},
   {Fukui::nameOf(Fukui::MINUS), "Fukui f-", "Where the molecule gives an electron away: this density minus the one with one electron fewer. Blue loses density when the electron goes, red gains."},
   {Fukui::nameOf(Fukui::DUAL), "Dual descriptor", "Fukui f+ minus f-. Blue: takes up an electron rather than giving one away (attacked by nucleophiles). Red: the opposite (attacked by electrophiles)."}
};
const FieldLabel chargeField = {ESP_CHARGES_FIELD_TYPE,
   "ESP on Density (atomic charges)", ""};

string fieldKey(const string& label)
{
   for (const auto& field : surfaceFields)
      if (label == field.label) return field.key;
   return label == chargeField.label ? chargeField.key : label;
}

string fieldLabel(const string& key)
{
   for (const auto& field : surfaceFields)
      if (key == field.key) return field.label;
   return key == chargeField.key ? chargeField.label : key;
}
}

std::vector<MoPanel::SurfaceEntry> MoPanel::surfaceEntries() const
{
   IPropCalculation *calc = getCalculation();
   const bool density = calc->getProperty("MO") && calc->getProperty("ORBOCC") &&
      (!calc->getProperty("MOBETA") || calc->getProperty("ORBOCCBETA"));
   bool spin = density && calc->getProperty("MOBETA");
   if (density && !spin) {
      if (auto *occ = dynamic_cast<PropVector*>(calc->getProperty("ORBOCC")))
         for (double o : occ->values())
            if (o > 1e-6 && fabs(o - 2.0) > 1e-6) spin = true;
   }
   //  The ions are looked for once per calculation: the list is asked for
   //  often, and each look is a round trip on a data server.
   if (density && !p_ionsLooked) {
      p_ionsLooked = true;
      p_hasAdded = Fukui::addedOf(calc) != 0;
      p_hasRemoved = Fukui::removedOf(calc) != 0;
   }
   std::vector<SurfaceEntry> entries;
   for (const auto& field : surfaceFields) {
      Fukui::Kind kind;
      if (Fukui::kindOf(field.key, kind) &&
          ((Fukui::needsAdded(kind) && !p_hasAdded) ||
           (Fukui::needsRemoved(kind) && !p_hasRemoved)))
         continue;
      if (MolSurfaceView::isKind(field.key) ||
          (density && (string(field.key) != "Spin Density" || spin)))
         entries.push_back({field.label, field.description});
   }
   return entries;
}

string MoPanel::selectedFieldKey() const
{
   auto *choice = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   return !choice || choice->GetSelection() == wxNOT_FOUND ? string() :
      fieldKey(choice->GetStringSelection().ToStdString());
}

string MoPanel::selectedSurface() const
{
   return p_surfaceMode ? "Surfaces" : "MOs";
}

/** Whether two signed lobes in fixed colours, blue and red, are drawn. */
static bool signedView(const string& key)
{
   Fukui::Kind kind;
   return key == DEFORMATION_FIELD_TYPE || Fukui::kindOf(key, kind);
}

/** What the note says besides the description: the atoms' share, a fact or
 *  the reason why the view could not be computed. */
wxString MoPanel::fieldFacts(const string& key)
{
   wxString text;
   Fukui::Kind kind;
   if (key == DEFORMATION_FIELD_TYPE)
      text = wxString::FromUTF8(DensityPlane::DEFORMATION_ATOMS);
   if (Fukui::kindOf(key, kind) &&
       (Fukui::needsAdded(kind) || Fukui::needsRemoved(kind))) {
      auto line = p_atomLines.find(key);
      if (line == p_atomLines.end()) {
         string s;
         IPropCalculation *calc = getCalculation();
         const auto all = Fukui::condensed(calc,
            Fukui::needsAdded(kind) ? Fukui::addedOf(calc) : 0,
            Fukui::needsRemoved(kind) ? Fukui::removedOf(calc) : 0);
         if (!all.empty())
            s = "Per atom (" + all[0].charges + " charges, electrons): " +
                Fukui::atomLine(all[0], kind) + ".";
         line = p_atomLines.insert({key, s}).first;
      }
      text = wxString::FromUTF8(line->second.c_str());
   }
   auto told = p_fieldTold.find(key);
   if (told != p_fieldTold.end())
      text += (text.IsEmpty() ? "" : "\n") + wxString::FromUTF8(told->second.c_str());
   return text;
}

void MoPanel::updateFieldNote()
{
   p_fieldDescription.clear();
   const string key = selectedFieldKey();
   for (const auto& field : surfaceFields)
      if (key == field.key) p_fieldDescription = wxString::FromUTF8(field.description);
   if ((key == "MO" || key == "Localised MO") && p_drawnType.empty())
      p_fieldDescription = _("Click an orbital to draw it.");
   const wxString facts = signedView(key) ? fieldFacts(key) : wxString();
   if (!facts.IsEmpty()) p_fieldDescription += "\n" + facts;
   auto *choice = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   wxString tip = p_fieldDescription;
   if (p_surfaceMode) {
      bool haveDensity = false, haveSpin = false;
      for (const auto& entry : surfaceEntries()) {
         if (fieldKey(entry.label) == "Density") haveDensity = true;
         if (fieldKey(entry.label) == "Spin Density") haveSpin = true;
      }
      if (haveDensity && !haveSpin)
         tip += (tip.IsEmpty() ? "" : "\n") +
            _("Spin density is offered for open-shell calculations (UHF, ROHF, UKS).");
   }
   choice->SetToolTip(tip);
   p_fieldNote->SetLabel(p_fieldDescription);
   p_fieldNote->SetToolTip(p_fieldDescription);
   p_fieldNote->Wrap(std::max(80, GetClientSize().x - 12));
   p_fieldNote->Show(!p_fieldDescription.IsEmpty());
   reflow();
}

static const char *INIFILE = "wxbuilder.ini";

const wxWindowID MoPanel::ID_SLIDER = wxNewId();


// TODO
// . The slice related code (find KLS) should be handled by the slicer tool (if
//    implemented) via our lightweight events.
// . fix transparency style
// . If you change transparency, it doesn't update until you spin the viewer
//   or perhaps change the scale.


// ----------------------------------------------------------------------------


BEGIN_EVENT_TABLE( MoPanel, MoGUI )

    EVT_MENU_RANGE(SOLID, DOTS, MoPanel::OnMenuClick)
    EVT_GRID_SELECT_CELL(MoPanel::OnMoSelection)
    EVT_GRID_LABEL_LEFT_CLICK(MoPanel::OnMoLabelClick)
    EVT_SCROLL(MoPanel::OnEndSliderMotion)
    EVT_TEXT_ENTER(ID_SLIDER, MoPanel::OnSliderTextEnter)

END_EVENT_TABLE()


wxFORCE_LINK_THIS_MODULE(MoPanel)


IMPLEMENT_DYNAMIC_CLASS(MoPanel, VizPropertyPanel)


//  Everything the threads read or write is in here, so the calculation, the
//  scene and the panel may go away while they run.
struct MoPanel::DrawJob
{
   std::shared_ptr<const DensityPlane::Evaluator> ev;
   string key;
   int mo = 0;
   bool beta = false;
   int round = 0;
   int dim[3];
   double box[6];
   std::shared_ptr<std::vector<float> > field;
   std::atomic<int> next{0}, done{0};
   std::atomic<bool> stop{false};
   std::vector<std::thread> pool;

   ~DrawJob()
   {
      stop = true;
      for (std::thread& t : pool) t.join();
   }

   void start()
   {
      field = std::make_shared<std::vector<float> >(
            (size_t)dim[0] * dim[1] * dim[2]);
      unsigned threads = std::thread::hardware_concurrency();
      if (const char *env = getenv("ECCE_FIELD_THREADS"))
         if (atoi(env) > 0) threads = atoi(env);
      threads = std::max(1u, std::min(threads, (unsigned)dim[2]));
      const char *slow = getenv("ECCE_TEST_MO_PLANE_MS");
      const int planeMs = slow ? atoi(slow) : 0;
      for (unsigned t = 0; t < threads; t++)
         pool.emplace_back([this, planeMs] { work(planeMs); });
   }

   void work(int planeMs)
   {
      //  The same points as ComputeMoCmd's grid.
      float d[3];
      for (int k = 0; k < 3; k++)
         d[k] = (box[2*k+1] - box[2*k]) / (dim[k] - 1);
      for (int k; (k = next.fetch_add(1)) < dim[2]; done.fetch_add(1)) {
         size_t idx = (size_t)k * dim[0] * dim[1];
         for (int j = 0; j < dim[1]; j++) {
            if (stop.load()) return;
            for (int i = 0; i < dim[0]; i++, idx++)
               (*field)[idx] = (float)ev->orbital(mo, beta,
                     box[0] + i*d[0], box[2] + j*d[1], box[4] + k*d[2]);
         }
         for (int ms = 0; ms < planeMs && !stop.load(); ms += 5)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
      }
   }
};


MoPanel::MoPanel()
  : MoGUI(),
    TearableContentProvider(),
    p_mogrid(NULL),
    p_isValid(false),
    p_interrupt(false),
    p_griddlg(NULL),
    p_coeffsDlg(NULL),
    p_slider(NULL),
    p_espSizer(NULL),
    p_espAuto(NULL),
    p_espMin(NULL),
    p_espMax(NULL),
    p_selectedRow(0),
    p_plotReg(NULL),
    p_plotSym(NULL),
    p_pointToRowReg(),
    p_pointToRowSym()
{
}


MoPanel::MoPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
  : MoGUI(),
    TearableContentProvider(),
    p_mogrid(NULL),
    p_isValid(false),
    p_interrupt(false),
    p_griddlg(NULL),
    p_coeffsDlg(NULL),
    p_slider(NULL),
    p_espSizer(NULL),
    p_espAuto(NULL),
    p_espMin(NULL),
    p_espMax(NULL),
    p_selectedRow(0),
    p_plotReg(NULL),
    p_plotSym(NULL),
    p_pointToRowReg(),
    p_pointToRowSym()
{
   Create(calculation, parent, id, pos, size, style, name);
}


MoPanel::~MoPanel()
{
   p_drawTimer.Stop();
   p_job.reset();
   delete p_aoBasis;
}





bool MoPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id, const wxPoint& pos,
        const wxSize& size, long style, const wxString& name)
{
   if (!MoGUI::Create(calculation, parent, id, pos, size, style )) {
      wxFAIL_MSG( wxT("MoPanel creation failed") );
      return false;
   }

   wxSize minSize(200,175);
   // Customizations of DB code
   p_mogrid = (wxGrid*)FindWindow(ID_GRID_MO);
   p_mogrid->SetRowLabelSize(0);
   p_mogrid->SetMinSize(minSize);
   p_mogrid->GetGridWindow()->Bind(wxEVT_SIZE, &MoPanel::onGridWindowSize,
                                   this);
   p_mogrid->GetGridWindow()->Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
      e.Skip();
      const int col = p_mogrid->XToCol(
            p_mogrid->CalcUnscrolledPosition(e.GetPosition()).x);
      wxString tip;
      if (col >= 0 && p_mogrid->GetColLabelValue(col) == "Main atoms") {
         const int row = p_mogrid->YToRow(
               p_mogrid->CalcUnscrolledPosition(e.GetPosition()).y);
         if (row >= 0 && !p_mogrid->GetCellValue(row, col).empty())
            tip = p_mogrid->GetCellValue(row, col) + "\n\n";
         tip += _("The largest shares of the orbital (Mulliken population). In "
                 "an empty orbital they can add up to more than 100 %, "
                 "because other shares are negative.");
      }
      if (p_mogrid->GetGridWindow()->GetToolTipText() != tip)
         p_mogrid->GetGridWindow()->SetToolTip(tip);
   });
   //  A small molecule's grid gets its final size while the pane is still
   //  hidden and is then shown with no further size event, so the pending
   //  scroll is also retried when the panel is idle.
   Bind(wxEVT_IDLE, &MoPanel::onIdle, this);
   wxSizer *sizer = p_mogrid->GetContainingSizer();

   //  A click on the cell that already has the cursor sends no select event.
   p_mogrid->Bind(wxEVT_GRID_CELL_LEFT_CLICK, [this](wxGridEvent& e) {
      e.Skip();
      if (e.GetRow() == p_mogrid->GetGridCursorRow() &&
          e.GetCol() == p_mogrid->GetGridCursorCol())
         rowPicked(e.GetRow());
   });

   //  In the Compute button's place, its room kept so that the table does
   //  not move under the mouse when the bar appears.
   wxWindow *compute = FindWindow(ID_BUTTON_MO_COMPUTE);
   p_drawGauge = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition,
                             wxSize(80, -1));
   p_drawGauge->SetToolTip(_("Computing the selected orbital.  Choose "
         "another one, or untick Show surface, to leave it."));
   compute->GetContainingSizer()->Add(p_drawGauge, 0,
         wxALIGN_CENTER_VERTICAL|wxALL|wxRESERVE_SPACE_EVEN_IF_HIDDEN, 5);
   p_drawGauge->Hide();
   p_drawTimer.SetOwner(this);
   Bind(wxEVT_TIMER, &MoPanel::onDrawTimer, this, p_drawTimer.GetId());

   FindWindow(ID_TEXTCTRL_MO_CUTOFF)->Bind(wxEVT_TEXT_ENTER,
      [this](wxCommandEvent&) {
         if (!p_drawnType.empty() && !p_surfaceMode) requestDraw(true);
      });

   // Create our two plots
   XYPlotCanvas* plot[] = {p_plotReg, p_plotSym};
   for (int idx=0; idx<2; ++idx) {
      plot[idx] = new XYPlotCanvas(this);
      plot[idx]->SetMinSize(minSize);
      plot[idx]->setShowKey(true);
      plot[idx]->setShowXAxis(false);
      plot[idx]->setXPadding(0.75);
      plot[idx]->setYAxisLabel("Energy (Hartree)");
      plot[idx]->setPointHandler([this, idx](int curve, int index) {
         OnGraphSelection(idx == 0, curve, index);
      });
      sizer->Insert(1, plot[idx], 1, wxGROW);
   }
   p_plotReg = plot[0];
   p_plotSym = plot[1];

   // Hide/Show table or plots
   ewxConfig *config = ewxConfig::getConfig(INIFILE);
   int which;
   config->Read("MO/Which", &which, TABLE);
   p_mogrid->Show(which == TABLE);
   p_plotReg->Show(which == PLOT);
   p_plotSym->Show(which == PLOTSYM);
   sizer->Layout();

   //  The composition of the selected MO, under the table or plot, in a
   //  thin-bordered box that takes as many lines as the wrapped text needs
   //  (a fixed height clipped it).  The full per-function list is in View
   //  Coeff.
   p_compBox = new wxPanel(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                           wxBORDER_SIMPLE);
   p_compBox->SetBackgroundColour(GetBackgroundColour().ChangeLightness(106));
   p_compText = new wxStaticText(p_compBox, wxID_ANY, wxEmptyString);
   p_compText->SetMinSize(wxSize(50, p_compText->GetCharHeight() + 2));
   wxBoxSizer *compSizer = new wxBoxSizer(wxVERTICAL);
   compSizer->Add(p_compText, 1, wxEXPAND|wxALL, 4);
   p_compBox->SetSizer(compSizer);
   p_compBox->SetToolTip(_("Which atoms and shells the selected orbital "
         "is made of, as a percentage of the orbital (Mulliken population).\n"
         "The overlap between two atoms is split equally between them. In "
         "an antibonding orbital the overlap is negative, so one share can "
         "be above 100 % and another below zero; all of them together make "
         "100 %."));
   p_compBox->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
      e.Skip();
      fitComposition();
   });
   sizer->Insert(3, p_compBox, 0, wxGROW|wxLEFT|wxRIGHT, 5);

   //  What the spin density is made of; replaces the table while the Spin
   //  Density type is chosen.
   p_spinView = new wxScrolledWindow(this, wxID_ANY, wxDefaultPosition,
                                     minSize, wxVSCROLL);
   p_spinView->SetScrollRate(0, 10);
   wxBoxSizer *spinSizer = new wxBoxSizer(wxVERTICAL);
   p_spinNote = new wxStaticText(p_spinView, wxID_ANY, wxEmptyString);
   p_spinPopHead = new wxStaticText(p_spinView, wxID_ANY, wxEmptyString);
   p_spinLargest = new wxStaticText(p_spinView, wxID_ANY, wxEmptyString);
   p_spinElemHead = new wxStaticText(p_spinView, wxID_ANY, wxEmptyString);
   auto makeGrid = [this]() {
      wxGrid *g = new wxGrid(p_spinView, wxID_ANY, wxDefaultPosition,
                             wxDefaultSize, wxBORDER_SUNKEN);
      //  A selection in these tables means nothing, so none is kept.
      g->CreateGrid(0, 0, wxGrid::wxGridSelectNone);
      g->SetCellHighlightPenWidth(0);
      g->SetCellHighlightROPenWidth(0);
      g->EnableEditing(false);
      g->SetRowLabelSize(0);
      g->DisableDragColSize();
      g->DisableDragRowSize();
      //  The panel's own handlers are for the orbital table; grid events
      //  of these tables must not reach them.
      g->Bind(wxEVT_GRID_SELECT_CELL, [](wxGridEvent&) {});
      g->Bind(wxEVT_GRID_LABEL_LEFT_CLICK, [](wxGridEvent&) {});
      return g;
   };
   p_spinSomo = makeGrid();
   p_spinPop = makeGrid();
   p_spinElem = makeGrid();
   //  Colour each atom by its spin; the legend is the scale itself.
   p_spinPaint = new wxCheckBox(p_spinView, wxID_ANY, "Show on structure");
   p_spinPaint->SetToolTip(_("Colour each atom by its spin: blue negative, "
                             "white zero, red positive. Off restores the "
                             "normal colours."));
   p_spinPaint->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent& e) {
      paintSpin(e.IsChecked()); });
   p_spinBar = new wxPanel(p_spinView, wxID_ANY, wxDefaultPosition,
                           wxSize(120, 14));
   p_spinBar->Bind(wxEVT_PAINT, [this](wxPaintEvent&) {
      wxPaintDC dc(p_spinBar);
      const wxSize sz = p_spinBar->GetClientSize();
      for (int x = 0; x < sz.x; x++) {
         float rgb[3];
         SpinTables::colour(sz.x > 1 ? 2.0*x/(sz.x - 1) - 1.0 : 0.0, 1.0, rgb);
         dc.SetPen(wxPen(wxColour((unsigned char)(255*rgb[0]),
                                  (unsigned char)(255*rgb[1]),
                                  (unsigned char)(255*rgb[2]))));
         dc.DrawLine(x, 0, x, sz.y);
      }
   });
   p_spinLegend = new wxStaticText(p_spinView, wxID_ANY, wxEmptyString);
   wxBoxSizer *paintRow = new wxBoxSizer(wxHORIZONTAL);
   paintRow->Add(p_spinPaint, 0, wxALIGN_CENTER_VERTICAL);
   paintRow->Add(p_spinBar, 0, wxALIGN_CENTER_VERTICAL|wxLEFT, 8);
   paintRow->Add(p_spinLegend, 0, wxALIGN_CENTER_VERTICAL|wxLEFT, 6);
   //  A composition cell shows the leading atoms; the tooltip has them all.
   p_spinSomo->GetGridWindow()->Bind(wxEVT_MOTION, [this](wxMouseEvent& e) {
      e.Skip();
      wxGrid *g = p_spinSomo;
      int row = g->YToRow(g->CalcUnscrolledPosition(e.GetPosition()).y);
      wxString tip;
      if (row >= 0 && row < (int)p_spinSomoFull.size())
         tip = wxString::FromUTF8(p_spinSomoFull[row].c_str());
      g->GetGridWindow()->SetToolTip(tip);
   });
   spinSizer->Add(p_spinNote, 0, wxGROW|wxALL, 8);
   //  At the top, not below the tables: at the bottom it was scrolled out of sight.
   spinSizer->Add(paintRow, 0, wxLEFT|wxRIGHT|wxBOTTOM, 8);
   spinSizer->Add(p_spinSomo, 0, wxGROW|wxLEFT|wxRIGHT, 5);
   spinSizer->Add(p_spinPopHead, 0, wxGROW|wxLEFT|wxRIGHT|wxTOP|wxBOTTOM, 8);
   spinSizer->Add(p_spinPop, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 5);
   spinSizer->Add(p_spinLargest, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 8);
   spinSizer->Add(p_spinElemHead, 0, wxGROW|wxLEFT|wxRIGHT, 8);
   spinSizer->Add(p_spinElem, 0, wxGROW|wxLEFT|wxRIGHT|wxBOTTOM, 5);
   p_spinView->SetSizer(spinSizer);
   p_spinView->Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
      e.Skip();
      layoutSpinView();
   });
   p_spinView->Hide();
   sizer->Insert(1, p_spinView, 1, wxGROW);

   wxTextCtrl *txt = (wxTextCtrl*)FindWindow(ID_TEXTCTRL_MO_CUTOFF);
   //  The cutoff row needs no frame of its own; the frame and its margins
   //  cost table rows on a laptop (#379).
   wxWindow *cutoffRow = txt->GetParent();
   cutoffRow->SetWindowStyleFlag(
         (cutoffRow->GetWindowStyleFlag() & ~wxBORDER_MASK) | wxBORDER_NONE);
   if (wxSizerItem *item = GetSizer()->GetItem(cutoffRow))
      item->SetFlag((item->GetFlag() & ~wxALL) | wxLEFT | wxRIGHT);
   const wxString cutoffTip = _("When Compute draws an orbital, atomic-orbital "
         "shells whose largest coefficient is below this value are left out. "
         "Raise it for a faster, rougher surface.");
   txt->SetToolTip(cutoffTip);
   if (wxWindow *label = cutoffRow->GetChildren().GetFirst()->GetData())
      label->SetToolTip(cutoffTip);
   ewxNumericValidator validator(0.,100.,0.001);
   validator.setHardRange("(0.,100.)");
   validator.setValue(0.001);
   txt->SetValidator(validator);

   // Add the slider
   ewxPanel *p = new ewxPanel(this);
   p_sliderSizer->Add(p, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);
   p_slider = new SliderCombo(p, ID_SLIDER);
   p_slider->SetRange((float)-5.0, (float)5.0);

   //p_slider->setRange(-5, 5);
   p_slider->SetLogarithmic();
   p_slider->SetValue(-1.3);
   const wxString isoTip = _("The surface is drawn where the orbital (or the "
      "density) has this value, in atomic units. A smaller number gives a "
      "larger surface. Type a number and press Enter, or use the slider.");
   p_slider->SetToolTip(isoTip);
   wxStaticText *isoLabel = new ewxStaticText(p, wxID_STATIC, _("Isovalue")),
                *isoUnit = new ewxStaticText(p, wxID_STATIC, _("au"));
   isoLabel->SetToolTip(isoTip);
   isoUnit->SetToolTip(isoTip);
   wxBoxSizer *isoRow = new wxBoxSizer(wxHORIZONTAL);
   isoRow->Add(isoLabel, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 5);
   isoRow->Add(p_slider, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 3);
   isoRow->Add(isoUnit, 0, wxALIGN_CENTER_VERTICAL);
   //  The box's own drop-down holds the slider, so the starting values are
   //  a list of their own; only orbitals have them (onFieldTypeChanged).
   //  On the cutoff row, which has width to spare: a row of its own cost the
   //  MO table its eighth row on a 1366x768 screen (apps_panel_layouts).
   p_isoPreset = new ewxChoice(cutoffRow, wxID_ANY);
   p_isoPreset->Append(_("90 %"));
   p_isoPreset->Append(_("0.05 au"));
   p_isoPreset->SetSelection(p_isoPresetIndex);
   p_isoPreset->SetToolTip(_("Where each orbital's surface starts. 90 %: the "
      "surface that encloses 90 % of the orbital's probability; 0.05 au: a "
      "fixed value. Typing a number or the slider still sets the drawn one."));
   p_isoPreset->Bind(wxEVT_CHOICE, &MoPanel::onIsoPreset, this);
   wxBoxSizer *presetRow = new wxBoxSizer(wxHORIZONTAL);
   presetRow->Add(new ewxStaticText(cutoffRow, wxID_STATIC, _("Start at")), 0,
                  wxALIGN_CENTER_VERTICAL|wxRIGHT, 5);
   presetRow->Add(p_isoPreset, 0, wxALIGN_CENTER_VERTICAL);
   cutoffRow->GetSizer()->Add(presetRow, 0, wxALIGN_CENTER_VERTICAL|wxLEFT, 12);
   p->SetSizer(isoRow);

   buildEspRangeControls();
   buildFieldViewControls();
   buildBasisWarning();
   p_fieldNote = new wxStaticText(this, wxID_ANY, wxEmptyString);
   p_fieldNote->SetMinSize(wxSize(1, -1));
   GetSizer()->Add(p_fieldNote, 0, wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM, 5);
   p_fieldNote->Hide();
   Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
      e.Skip();
      //  The children are moved while GTK allocates the panel, and GTK
      //  drops what they queue then: hosted in the Organizer's tab they
      //  were drawn at an old layout, over the spin tables (#1598).
      CallAfter([this]() { ewxWindowUtils::applyChildRects(this); });
      if (p_fieldNote && !p_fieldDescription.IsEmpty()) {
         p_fieldNote->SetLabel(p_fieldDescription);
         p_fieldNote->Wrap(std::max(80, GetClientSize().x - 12));
      }
   });

   //  Dynamically, for the reason given in buildEspRangeControls().
   ((ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE))->Bind(
      wxEVT_CHOICE, &MoPanel::onFieldTypeChanged, this);

   //  The table and graph are filled when the panel is first shown
   //  (initialize()); most opens never show it.  The grids of the
   //  calculation the panel was made for are cleared now, as before.
   getFW().getSceneGraph().clearGrids();

   GetSizer()->Fit(this);
   GetSizer()->SetSizeHints(this);

   // Have to do in here rather than in constructor to force a call
   // when the default constructor is used.  Can't be called before 
   // Create though.
   (void)getGridDlg();  // Force creation

   return true;
}

void MoPanel::initialize()
{
   initialize(false);
}


void MoPanel::initialize(bool cleargrids)
{
   SGContainer& sg = getFW().getSceneGraph();

   cancelDraw();
   p_evaluator.reset();
   p_shownOrbital.clear();

   // Delete any existing 3D gridded field.
   // Only delete it if this is a new experiment.  Otherwise, we
   // probably got a property update and don't want to delete the
   // data.  If we were to delete it, there is currently no way to
   // tell the interface that there is no longer grid data.
   if (cleargrids) sg.clearGrids();

   updateUIOptions();

   fillUI();
}

int MoPanel::getSelectedMo() const
{
   /* Couldn't get these methods to work so keep a variable 
   wxArrayInt selections = p_mogrid->GetSelectedRows();
   int sel = 0;
   if (selections.size() > 0) 
      sel = selections[0];
   */

   wxString col1 = p_mogrid->GetColLabelValue(0);
   bool haveTypes = col1 == "Type";
   int offset = haveTypes ? 1: 0;
   long mo;
   p_mogrid->GetCellValue(p_selectedRow,offset).ToLong(&mo);
   return mo;
}


int MoPanel::selectedAlphaIndex() const
{
   if (p_mogrid == 0 || p_localised || p_selectedRow < 0 ||
       p_selectedRow >= p_mogrid->GetNumberRows() ||
       getSelectedType() != "alpha")
      return -1;
   return getSelectedMo() - 1;
}


string MoPanel::getSelectedType() const
{
   wxString col1 = p_mogrid->GetColLabelValue(0);
   bool haveTypes = col1 == "Type";
   if (haveTypes) {
      return p_mogrid->GetCellValue(p_selectedRow,0).ToStdString();
   }
   return "alpha";
}


/** The drop-down lists orbital quantities in the MOs entry, density surfaces in Surfaces. */
void MoPanel::populateTypeChoice()
{
   IPropCalculation *expt = getCalculation();
   ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   typewin->Clear();
   if (p_surfaceMode) {
      const auto surfaces = surfaceEntries();
      bool densityOk = false;
      for (const auto& entry : surfaces) {
         if (fieldKey(entry.label) == "Density") densityOk = true;
         typewin->Append(wxString::FromUTF8(entry.label.c_str()));
      }
      if (densityOk && (expt->getProperty("ESPCHARGE") ||
            expt->getProperty("ESPFIT") || expt->getProperty("MULLIKEN")))
         typewin->Append(chargeField.label);
   } else {
      typewin->Append(_("MO"));
      if (expt->getProperty("LOCMO") && expt->getProperty("LOCMOENG"))
         typewin->Append("Localised MO");
   }

   //  A choice is as wide as its longest entry, and "Density (ESP from
   //  atomic charges)" made the MOs panel, and with it the whole column,
   //  wider than every other property.  The open list still shows it all.
   //  After every filling: GTK's Append sets the full width as the minimum.
   typewin->InvalidateBestSize();
   int longest = 0;
   for (unsigned i = 0; i < typewin->GetCount(); i++)
      longest = std::max(longest,
                         typewin->GetTextExtent(typewin->GetString(i)).x);
   const int pad = typewin->GetBestSize().x - longest;
   typewin->SetMinSize(wxSize(pad + typewin->GetTextExtent("Spin Density").x,
                              -1));
   //  The surfaces' long names get the row's room beside Compute.
   if (wxSizerItem *item = typewin->GetContainingSizer()->GetItem(typewin))
      item->SetProportion(p_surfaceMode ? 1 : 0);
}

/** The table, plots, composition and coefficient controls are for orbitals only. */
void MoPanel::showOrbitalControls()
{
   //  An orbital is drawn when it is chosen; only the surfaces wait for
   //  Compute.
   FindWindow(ID_BUTTON_MO_COMPUTE)->Show(p_surfaceMode);
   if (wxSizerItem *room = GetSizer()->GetItem(p_drawGauge, true)) {
      const int flag = room->GetFlag();
      room->SetFlag(p_surfaceMode ? flag & ~wxRESERVE_SPACE_EVEN_IF_HIDDEN
                                  : flag | wxRESERVE_SPACE_EVEN_IF_HIDDEN);
   }
   if (wxWindow *cut = FindWindow(ID_TEXTCTRL_MO_CUTOFF))
      cut->GetParent()->Show(!p_surfaceMode);
   if (p_compBox != 0)
      GetSizer()->Show(p_compBox, !p_surfaceMode &&
                       (p_drawnType == "MO" || p_drawnType == "Localised MO"));
   showMainView();
}

void MoPanel::setSurfaceMode(bool on)
{
   if (on == p_surfaceMode) return;
   ensureInitialized();
   p_fromStep = false;
   cancelDraw();
   p_surfaceMode = on;
   //  A surface from the other mode would sit under the wrong controls.
   dropDrawnSurface();
   if (auto *builder = PropertyPanel::builder())
      builder->setPaneCaption(this, on ? "Surfaces" : "MOs");
   populateTypeChoice();
   ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   typewin->SetSelection(typewin->GetCount() ? 0 : wxNOT_FOUND);
   showOrbitalControls();
   wxCommandEvent changed(wxEVT_CHOICE);
   onFieldTypeChanged(changed);
}

/**
 * Examine data to see what options can be performed (if any) and update
 * the ui accordingly.
 */
void MoPanel::updateUIOptions()
{
   IPropCalculation *expt = getCalculation();
   ICalculation *escalc = dynamic_cast<ICalculation*>(expt);
   INTERNALEXCEPTION(escalc, "Cannot down cast to ICalucation");

   p_ionsLooked = p_hasAdded = p_hasRemoved = false;
   p_atomLines.clear();
   p_fieldTold.clear();
   ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   if (p_localised) tellDiagrams(getCalculation(), false, getOwner());
   p_localised = false;
   populateTypeChoice();
   if (!(expt->getProperty("LOCMO") && expt->getProperty("LOCMOENG")) &&
       !p_surfaceMode) {
      if (PropVecString *why = (PropVecString*) expt->getProperty("LOCMONOTE")) {
      //  The engine tried and could not; say so rather than omit the type silently.
      if (why->rows() > 0) {
         string text = why->values()[0];
         std::replace(text.begin(), text.end(), '_', ' ');
         getFW().showMessage("No localised orbitals: " + text + ".", false/*warning*/);
      }
      }
   }
   typewin->SetSelection(0);
   p_virtNote.clear();
   //  An improved-virtuals run says so; the table alone looks canonical.
   if (PropVecString *vn = dynamic_cast<PropVecString*>(expt->getProperty("MOVIRTNOTE"))) {
      if (vn->rows() > 0) {
         string text = vn->values()[0];
         std::replace(text.begin(), text.end(), '_', ' ');
         p_virtNote = text == "ivo" ? "Virtual orbitals: improved (IVO)"
                                    : "Virtual orbitals: canonical (" + text + ")";
         getFW().showMessage(p_virtNote, false);
      }
   }
   //  The range controls belong to the ESP types alone.  Shown when one
   //  is chosen, which OnTypeSelected below keeps in step.
   showEspRangeControls(false);
   updateFieldNote();
   showFieldViewControls(false, false);
   showOrbitalControls();

   // Make sure we have a GBSConfig.  If not we'll crash when
   // we try to compute.
   TGBSConfig *config = escalc->gbsConfig();

   //  A semiempirical code never writes a basis set -- the valence basis
   //  is implied by the Hamiltonian -- so rebuild one from the Slater
   //  exponents it did report.  ComputeMoCmd does the same, because the
   //  two fetch the config independently.
   if (config == 0 || config->empty()) {
      TGBSConfig *slater = ICalcUtils::slaterBasisConfig(expt);
      if (slater == 0) slater = MoAoBasis::printedBasis(escalc);
      if (slater != 0) {
         delete config;
         config = slater;
      }
   }

   p_isValid = (config && !config->empty());

   ((ewxButton*)FindWindow(ID_BUTTON_MO_COMPUTE))->Enable(p_isValid);
   ((ewxButton*)FindWindow(ID_BUTTON_MO_VIEWCOEF))->Enable(p_isValid);

   if (!p_isValid) {
       //  Distinguish "the basis set is missing" from "this code does
       //  not use basis sets at all".  For a semiempirical code like
       //  MOPAC, or a plane-wave one like Quantum ESPRESSO, there is
       //  nothing missing and nothing the user can do -- orbitals are
       //  simply not renderable, because rendering one means evaluating
       //  its basis functions on a grid and ECCE has no representation
       //  of that code's basis.  Saying "does not have a valid basis
       //  set" there reads as a fault to be fixed and sends people
       //  looking for the Basis Set Tool, which is correctly greyed out
       //  for exactly the same reason.
       //
       //  The MO TABLE is unaffected either way: energies, occupancies
       //  and symmetries are filled in below regardless, and it is only
       //  the 3-D Compute that cannot work.
       const JCode* app = escalc->application();
       //  ICalculation::theory() hands back an owned pointer, as
       //  CalcEd::doSave() also has to remember.
       TTheory* theory = escalc->theory();
       bool needsBasis = (app && theory) ? app->theoryNeedsBasis(*theory)
                                         : true;
       if (theory) delete theory;
       if (!needsBasis) {
          //  Reaching here means the Slater rebuild above found
          //  nothing to work from either, so this really is a code
          //  whose orbitals cannot be drawn -- a plane-wave code, or a
          //  semiempirical job run before its exponents were captured.
          getFW().showMessage("This code does not use basis sets, so "
                              "orbitals cannot be computed and displayed "
                              "in 3-D.  The orbital table below is still "
                              "filled in.", false);
       } else {
          getFW().showMessage("This calculation does not have a valid "
                              "basis set.  Orbitals cannot be computed.",
                              false);
       }
   } else {
      const JCode* cap = escalc->application();
      TGBSAngFunc *angfunc = cap->getAngFunc(config->coordsys());
      int maxShell = angfunc->maxShells()-1;
      int maxl = config->max_l_value();
      if (maxl > maxShell) {
         if (maxShell == TGaussianBasisSet::p_shell) {
            getFW().showMessage(
                  "Only contributions from s and p functions are considered. "
                  "This calculation contains d or higher functions.",
                   false);
         }  else if (maxShell == TGaussianBasisSet::d_shell) {
            getFW().showMessage(
                  "Only contributions from s, p, and d functions are considered. "
                  "This calculation contains f or higher functions.",
                  false);
         }  else if (maxShell == TGaussianBasisSet::f_shell) {
            getFW().showMessage(
                  "Only contributions up to f functions are considered. "
                  "This calculation contains g or higher functions.",
                  false);
         }  else if (maxShell == TGaussianBasisSet::g_shell) {
            getFW().showMessage(
                  "Only contributions up to g functions are considered. "
                  "This calculation contains h or higher functions.",
                  false);
         }

      }

   }
}



/**
 * Fill the table and initialize the UI.
 * This code copied from motool_cdlg.
 */
bool MoPanel::rebuildTable()
{
   IPropCalculation *expt = getCalculation();
   p_aoBasis = nullptr;
   p_aoTried = false;
   p_coreDone[0] = p_coreDone[1] = false;
   p_aoRows[0].clear();
   p_aoRows[1].clear();

   //  An emptied grid that gets rows again selects row 0 and sends the event
   //  of a click there, which would draw an orbital nobody asked for.
   const bool placing = p_placingCursor;
   p_placingCursor = true;
   struct Restore {
      bool &flag; const bool was;
      ~Restore() { flag = was; }
   } restore{p_placingCursor, placing};

   // Clear table
   p_mogrid->UnsetSortingColumn();
   p_sortCol = -1;
   if (p_spinShown) {
      paintSpin(false);
      p_spinShown = false;
      showMainView();
   }
   p_mogrid->ClearGrid();
   p_mogrid->DeleteCols(0,p_mogrid->GetNumberCols());
   p_mogrid->DeleteRows(0,p_mogrid->GetNumberRows());
   // Clear plots
   p_plotReg->clearCurves();
   p_plotSym->clearCurves();
   p_pointToRowReg.clear();
   p_pointToRowSym.clear();

   // Get the required properties; an open-shell localised set has a beta part
   const bool loc = p_localised;
   PropVector    *orbEnergy = (PropVector*) expt->getProperty(loc ? "LOCMOENG" : "ORBENG");
   PropVector    *orbOcc = (PropVector*) expt->getProperty(loc ? "LOCMOOCC" : "ORBOCC");
   PropVecString *orbSym = (PropVecString*) expt->getProperty(loc ? "LOCMOLABEL" : "ORBSYM");
   // betas if any
   PropVector    *orbEnergyBeta = (PropVector*) expt->getProperty(loc ? "LOCMOENGBETA" : "ORBENGBETA");
   PropVector    *orbOccBeta = (PropVector*) expt->getProperty(loc ? "LOCMOOCCBETA" : "ORBOCCBETA");
   PropVecString *orbSymBeta = (PropVecString*) expt->getProperty(loc ? "LOCMOLABELBETA" : "ORBSYMBETA");

   if (!orbEnergy) {
      //  Missing or unreadable (a stored vector whose length is not its
      //  row count reads as null): say so in the panel.  No
      //  INTERNALEXCEPTION here: INSTALL is never defined, so it threw,
      //  and nothing above a panel catches it.  An ORCA IRC has orbitals
      //  at some points only: with none of them selected the panel's point
      //  note says which to pick, and "no orbital energies" would be false.
      if (!(expt->hasPointOrbitals() && expt->orbitalsAtSomePointsOnly()))
         getFW().showMessage("This calculation has no orbital energies, so "
               "orbitals cannot be computed.", false/*warning*/);
      p_isValid = false;
      return false;
   }

   int col = 0;
   bool showType = false;
   if (orbEnergyBeta) {
      p_mogrid->InsertCols(col, 1);
      p_mogrid->SetColLabelValue(col++, "Type");
      showType = true;
   }
   if (orbEnergy) {
      p_mogrid->InsertCols(col, 1);
      p_mogrid->SetColLabelValue(col++, "MO");
      p_mogrid->InsertCols(col, 1);
      p_mogrid->SetColLabelValue(col++, "E (Hartree)");
   }
   if (orbOcc) {
      p_mogrid->InsertCols(col, 1);
      p_mogrid->SetColLabelValue(col++, "Occ #");
   }
   //  A localised label ("sigma C1-C2 (sp1.6/sp1.6)") is shown as three
   //  columns; the canonical symmetry label stays one.
   p_atomLabels[0].clear();
   p_atomLabels[1].clear();
   if (!loc && orbEnergy) {
      p_atomLabels[0] = RadialDist::atomOrbitalLabels(expt, false);
      if (!p_atomLabels[0].empty() && orbEnergyBeta)
         p_atomLabels[1] = RadialDist::atomOrbitalLabels(expt, true);
   }
   if (!p_atomLabels[0].empty() && !orbSym) {
      p_mogrid->InsertCols(col, 1);
      p_mogrid->SetColLabelValue(col++, "Orbital");
   } else if (orbSym) {
      const char *heads[] = { p_atomLabels[0].empty() ? "Sym" : "Orbital" };
      const char *locHeads[] = { "Bond type", "Atoms", "Hybrids" };
      for (int h = 0; h < (loc ? 3 : 1); h++) {
         p_mogrid->InsertCols(col, 1);
         p_mogrid->SetColLabelValue(col++, loc ? locHeads[h] : heads[0]);
      }
   }

   int alphaRows = orbEnergy->rows();
   int idxHOMO = fillTable("alpha", orbEnergy, orbOcc, orbSym, 0, showType);
   (void)fillTable("beta", orbEnergyBeta, orbOccBeta, orbSymBeta, alphaRows, showType);
   if (!loc) {
      fillGraph(showType);
      fillCharacterColumn(showType);
   }

   //  HOMO and LUMO stand before their rows; without occupations, or for
   //  localised orbitals, that column stays away.
   bool named = false;
   for (int r = 0; r < p_mogrid->GetNumberRows(); r++)
      named = named || !p_mogrid->GetRowLabelValue(r).empty();
   p_mogrid->SetRowLabelSize(named ? p_mogrid->GetTextExtent("HOMO").x + 14 : 0);

   p_mogrid->AutoSize();
   //  Low rows, so that a small screen shows the orbitals around the gap.
   int textW = 0, textH = 0;
   const wxFont cellFont = p_mogrid->GetDefaultCellFont();
   p_mogrid->GetTextExtent("Ey", &textW, &textH, 0, 0, &cellFont);
   p_mogrid->SetDefaultRowSize(textH + 4, true);
   //  One line of text plus a margin; the default label height wraps.
   p_mogrid->SetColLabelSize(p_mogrid->GetTextExtent("Ey").y + 10);

   //  Wide enough for every column and the vertical scroll bar, so the
   //  table is never cut off at the right.  The "Main atoms" text is the one
   //  column allowed to scroll: counting it widened the whole panel column.
   int tableWidth = p_mogrid->GetRowLabelSize() +
      wxSystemSettings::GetMetric(wxSYS_VSCROLL_X, p_mogrid) + 4;
   for (int c = 0; c < p_mogrid->GetNumberCols(); c++)
      if (p_mogrid->GetColLabelValue(c) != "Main atoms")
         tableWidth += p_mogrid->GetColSize(c);
   p_mogrid->SetMinSize(wxSize(std::max(200, tableWidth),
                               p_mogrid->GetMinSize().y));
   fitMainAtoms();

   // Select the alpha HOMO by default.
   int chosen = idxHOMO;
   if (p_keepRow && !loc && p_keepMo > 0) {
      const int first = p_keepBeta ? alphaRows : 0;
      const int count = !p_keepBeta ? alphaRows
                        : orbEnergyBeta ? orbEnergyBeta->rows() : 0;
      //  Rows run from the highest orbital down; see fillTable().
      if (p_keepMo <= count) chosen = first + count - p_keepMo;
   }
   selectMo(chosen);
   //  Ask the pane for the height the table needs; see reflow().
   reflow();
   return true;
}

void MoPanel::fillUI()
{
   //static char *shells[] = {"s","p","d","f","g","h","i"};

   IPropCalculation *expt = getCalculation();

   //  New data, so the basis and coefficients behind the composition
   //  are rebuilt on the next selection.
   delete p_aoBasis;
   PropTable *moCoefs = (PropTable*) expt->getProperty("MO");
   if (!rebuildTable()) return;

   // ------------------------------------------------------------

   if (moCoefs) {
      // If the Coeffs Table is displayed, undisplay it.
      // (Better yet, display the HOMO coefs by default)
   } else {
      WxVizToolFW& fw = getFW();
      fw.showMessage("This calculation does not have any MO "
            "coefficients.", false/*warning*/);
      p_isValid = false;
   }
}


int  MoPanel::fillTable(const string& type,
      PropVector *propOrbEnergy,
      PropVector *propOrbOcc,
      PropVecString *propOrbSym,
      int startRow,
      bool showType)
{
   // Declare all local variables here.
   vector<double> energy;
   vector<double> occ;
   vector<string> sym;

   // Parallel arrays.  Rows run highest orbital first, so orbital 1 (lowest
   // energy; core for the localised set) is at the bottom as in an MO
   // diagram, for the canonical and the localised set alike.
   const bool keep = p_localised;
   if (propOrbEnergy) {
      energy = propOrbEnergy->values();
   }
   if (propOrbOcc) {
      occ = propOrbOcc->values();
      //  Same hazard as the symmetry vector below, but worse: occ[idx] is
      //  indexed over the ENERGY vector's range, so a shorter occupancy
      //  vector reads past its end rather than merely mislabelling.  Drop
      //  it unless the lengths agree.
      if (occ.size() != energy.size()) {
         occ.clear();
      }
   }
   if (propOrbSym) {
      sym = propOrbSym->values();
      //  These vectors are reversed INDEPENDENTLY and then indexed by the
      //  same row below, so a symmetry vector of a different length does
      //  not merely run out at the end -- it shifts, and puts the wrong
      //  label on every row.  A code that truncates its orbital listing
      //  (ORCA prints only the first ten virtuals unless asked for more)
      //  produces exactly that.  Silently wrong labels are worse than no
      //  column, so drop it unless it lines up exactly.
      if (sym.size() != energy.size()) {
         sym.clear();
      } else if (keep) {
         for (string& t : sym) std::replace(t.begin(), t.end(), '_', ' ');
      }
   }

   //  An atom's orbital is named by its shell, where that is clear.
   const vector<string>& shells = p_atomLabels[type == "beta" ? 1 : 0];
   if (!keep && shells.size() == energy.size() && !shells.empty()) {
      if (sym.size() != energy.size()) sym.assign(energy.size(), string());
      for (size_t i = 0; i < shells.size(); i++)
         if (!shells[i].empty()) sym[i] = shells[i];
   }

   //  Row r shows orbital order[r].  The canonical set is already in energy
   //  order; the localised one is numbered core first, bonds atom by atom, so
   //  it is put in energy order here.
   vector<size_t> order(energy.size());
   for (size_t i = 0; i < order.size(); i++) order[i] = order.size() - 1 - i;
   if (keep)
      std::stable_sort(order.begin(), order.end(),
          [&energy](size_t a, size_t b) { return energy[a] > energy[b]; });

   for (int row=startRow, rows=energy.size()+startRow; row<rows; ++row) {
      int col = 0;
      unsigned long idx = order[row - startRow];
      p_mogrid->InsertRows(row,1);

      // Optional Column 0 - type 
      if (showType) {
         p_mogrid->SetCellValue(row, col++, type);
      }

      // Column 1 - MO # (start counting from 1 (=min energy))
      p_mogrid->SetCellValue(row, col++, wxString::Format(_T("%lu"), idx + 1));

      // Column 2 - Energy
      if (!energy.empty()) {
         p_mogrid->SetCellValue(row, col++,
               wxString::Format(PrefLabels::DOUBLEFORMAT, energy[idx]));
      }

      // Col 3 - Occ # (might not have them)
      if (!occ.empty()) {
         p_mogrid->SetCellValue(row, col++,
               wxString::Format(_T("%.1f"), occ[idx]));
      }

      // Col 4 - Symmetry label, or the localised label in three parts
      if (!sym.empty()) {
         if (keep) {
            string kind = sym[idx], atoms, hybrids;
            const size_t paren = kind.find(" (");
            if (paren != string::npos) {
               hybrids = kind.substr(paren + 2);
               if (!hybrids.empty() && hybrids.back() == ')') hybrids.pop_back();
               kind.erase(paren);
            }
            const size_t sp = kind.rfind(' ');
            if (sp != string::npos) {
               atoms = kind.substr(sp + 1);
               kind.erase(sp);
            }
            //  The engine writes ASCII names; the table shows the Greek letters.
            if (kind == "sigma") kind = "\u03c3";
            else if (kind == "pi") kind = "\u03c0";
            p_mogrid->SetCellValue(row, col++, wxString::FromUTF8(kind.c_str()));
            p_mogrid->SetCellValue(row, col++, atoms);
            p_mogrid->SetCellValue(row, col++, hybrids);
         } else {
            p_mogrid->SetCellValue(row, col++, sym[idx]);
         }
      }
   }

   vector<double> upward;                    // occupations from the lowest energy
   if (!occ.empty())
      for (size_t r = order.size(); r-- > 0;) upward.push_back(occ[order[r]]);
   int homo, lumo;
   frontierLevels(upward, homo, lumo);
   const int last = startRow + (int)order.size() - 1;
   for (int row = startRow; row <= last; row++)
      p_mogrid->SetRowLabelValue(row, keep ? "" : last - row == homo ? "HOMO" :
            last - row == lumo ? "LUMO" : "");
   const int idxHOMO = homo < 0 ? -1 : last - homo;

   return idxHOMO;
}


/**
 * Adds a "Main atoms" column to the canonical table: the (atom, shell type)
 * parts of each orbital carrying at least 10% of it, largest first.  Left
 * out when the composition cannot be computed.
 */
void MoPanel::fillCharacterColumn(bool haveTypes)
{
   if (!ensureAoBasis()) return;
   const int col = p_mogrid->GetNumberCols();
   p_mogrid->InsertCols(col, 1);
   p_mogrid->SetColLabelValue(col, "Main atoms");
   wxGridCellAttr *attr = new wxGridCellAttr;   // the grid owns it
   attr->SetAlignment(wxALIGN_LEFT, wxALIGN_CENTRE);
   attr->SetFitMode(wxGridFitMode::Ellipsize());
   p_mogrid->SetColAttr(col, attr);
   const int moCol = haveTypes ? 1 : 0;
   for (int row = 0; row < p_mogrid->GetNumberRows(); row++) {
      long mo = 0;
      p_mogrid->GetCellValue(row, moCol).ToLong(&mo);
      const bool beta = haveTypes && p_mogrid->GetCellValue(row, 0) == "beta";
      const vector< vector<double> >& rows = p_aoRows[beta ? 1 : 0];
      MoAoBasis::Composition comp;
      if (mo < 1 || mo > (long)rows.size() ||
          !p_aoBasis->analyse(rows[mo-1], MoAoBasis::MULLIKEN, comp))
         continue;
      vector<MoAoBasis::Share> parts = namedTypes(comp.types, (int)mo, beta);
      std::stable_sort(parts.begin(), parts.end(),
          [](const MoAoBasis::Share& a, const MoAoBasis::Share& b) {
            return a.share > b.share; });
      wxString text;
      for (size_t k = 0; k < parts.size() && k < 3; k++) {
         if (parts[k].share < 0.10) break;
         text += wxString::Format("%s%s %.0f%%", k ? ", " : "",
               parts[k].label, 100.0*parts[k].share);
      }
      p_mogrid->SetCellValue(row, col, text);
   }
}


void MoPanel::fillGraph(bool haveTypes)
{
   // We have two different graphs to fill, one grouped by symmetries.
   // Each graph is split into three different data plots
   // 1) Unoccupied,
   // 2) Singly Occupied,
   // 3) Doubly Occupied
   // The Y-axis values (Energy) are shared between the two graphs, but the
   // X-axis values depend on the occ#.

   //  Needs MO, energy and occupation.  Runs without symmetry labels (ORCA)
   //  have no fourth column yet; their levels go in one column, labelled by
   //  MO number.
   if (p_mogrid->GetNumberCols() < 3 + (haveTypes ? 1 : 0)) {
      return;
   }

   int col = 0;
   int typeColumn = -1;
   if (haveTypes) typeColumn = col++;
   const int moColumn = col++;
   int energyColumn = col++;
   int occColumn = col++;
   const int symColumn = col < p_mogrid->GetNumberCols() ? col : -1;
   auto symOf = [&](int row) {
      return symColumn >= 0 ? p_mogrid->GetCellValue(row, symColumn)
                            : p_mogrid->GetCellValue(row, moColumn);
   };

   map<wxString,double> regXValueMap; // "[alpha/beta]" to X-axis values
   map<wxString,double> symXValueMap; // "<sym>[ - alpha/beta]" to X-axis value
   for (int row=0, rows=p_mogrid->GetNumberRows(); row<rows; ++row) {
      wxString regValue;
      wxString symValue = symColumn >= 0 ? p_mogrid->GetCellValue(row, symColumn)
                                         : wxString();
      if (haveTypes) {
         wxString type = p_mogrid->GetCellValue(row, typeColumn);
         regValue << type;
         symValue << " - " << type;
      }
      regXValueMap[regValue] = 1;
      symXValueMap[symValue] = 1;
   }
   // renumber the above mappings
   map<wxString,double>::iterator it;
   col = 1;
   for (it = regXValueMap.begin(); it != regXValueMap.end(); ++it) {
      it->second = col++;
   }
   col = 1;
   for (it = symXValueMap.begin(); it != symXValueMap.end(); ++it) {
      it->second = col++;
   }

   // The logic is easier if we iterate over the table 3 times, one for each
   // of the occupation numbers.
   double occs[] = {0, 1, 2};
   string names[] = {"Unoccupied", "Singly Occupied", "Doubly Occupied"};
   //  Unoccupied levels in the axis grey, then the first two series colours.
   const PlotPalette& palette = p_plotReg->palette();
   const wxColour levelColours[] = {palette.axis, palette.series(1),
                                    palette.series(0)};
   for (int occIdx=0; occIdx<3; ++occIdx) {
      vector<double> values;
      vector<double> regXValues;
      vector<double> symXValues;
      vector<int> rows;
      vector<wxString> regLabels, symLabels;
      for (int row=0, rows_=p_mogrid->GetNumberRows(); row<rows_; ++row) {
         double occ;
         p_mogrid->GetCellValue(row, occColumn).ToDouble(&occ);
         if (occ == occs[occIdx]) {
            double energy;
            p_mogrid->GetCellValue(row, energyColumn).ToDouble(&energy);
            wxString sym = symOf(row);
            //  The column a level goes in comes from the symmetry alone.
            wxString symKey = symColumn >= 0 ? sym : wxString();
            wxString regXValueString = sym;
            wxString symXValueString = symKey;
            wxString type;
            if (haveTypes) {
               type = p_mogrid->GetCellValue(row, typeColumn);
               regXValueString << " - " << type;
               symXValueString << " - " << type;
            }
            regXValues.push_back(regXValueMap[type]);
            symXValues.push_back(symXValueMap[symXValueString]);
            regLabels.push_back(regXValueString);
            symLabels.push_back(symColumn >= 0 ? symXValueString : regXValueString);
            values.push_back(energy);
            rows.push_back(row);
         }
      }
      if (values.empty()) continue;
      XYPlotCanvas *plot[] = {p_plotReg, p_plotSym};
      for (int plotIdx=0; plotIdx<2; ++plotIdx) {
         const bool reg = plotIdx == 0;
         const int curve = plot[plotIdx]->addCurve(
             reg ? regXValues : symXValues, values, names[occIdx], 0,
             XYPlotCanvas::LEVELS);
         plot[plotIdx]->setCurveColour(curve, levelColours[occIdx]);
         for (size_t i = 0; i < rows.size(); ++i) {
            plot[plotIdx]->setPointLabel(curve, (int)i,
                                         reg ? regLabels[i] : symLabels[i]);
            (reg ? p_pointToRowReg : p_pointToRowSym)[
                std::make_pair(curve, (int)i)] = rows[i];
         }
      }
   }
   // fix the plot titles
   wxString regTitle;
   wxString symTitle;
   for (it = regXValueMap.begin(); it != regXValueMap.end(); ++it) {
      regTitle << it->first << " : ";
   }
   regTitle = regTitle.Left(regTitle.Len()-3);
   for (it = symXValueMap.begin(); it != symXValueMap.end(); ++it) {
      symTitle << it->first << " : ";
   }
   symTitle = symTitle.Left(symTitle.Len()-3);
   p_plotReg->setTitle(regTitle);
   p_plotSym->setTitle(symTitle);
}


//  Select the row of MO `number` (1-based, alpha) as a click on it does.
bool MoPanel::selectRowForMo(int number)
{
   ensureInitialized();
   if (p_mogrid == 0) return false;
   const int offset = p_mogrid->GetColLabelValue(0) == "Type" ? 1 : 0;
   for (int row = 0; row < p_mogrid->GetNumberRows(); row++) {
      if (offset == 1 && p_mogrid->GetCellValue(row, 0) != "alpha") continue;
      long n = 0;
      if (p_mogrid->GetCellValue(row, offset).ToLong(&n) && n == number) {
         selectMo(row);
         return true;
      }
   }
   return false;
}


bool MoPanel::clickMo(int number)
{
   ensureInitialized();
   const int offset = p_mogrid->GetColLabelValue(0) == "Type" ? 1 : 0;
   for (int row = 0; row < p_mogrid->GetNumberRows(); row++) {
      long n = 0;
      if (offset == 1 && p_mogrid->GetCellValue(row, 0) != "alpha") continue;
      if (!p_mogrid->GetCellValue(row, offset).ToLong(&n) || n != number)
         continue;
      p_mogrid->SetFocus();      // as a click gives it
      p_mogrid->SetGridCursor(row, offset);
      return true;
   }
   return false;
}


//  The Density Map panel follows the orbital chosen here (#215).
void MoPanel::tellDensityMap()
{
   IPropCalculation *calc = getCalculation();
   if (calc == 0 || p_mogrid == 0 || p_selectedRow < 0 || p_localised ||
       p_selectedRow >= p_mogrid->GetNumberRows())
      return;
   std::set<PropertyPanel*> panels = PropertyPanel::getPanels(calc->getURL().toString(), "", getOwner());
   for (std::set<PropertyPanel*>::iterator it = panels.begin();
        it != panels.end(); ++it) {
      DensityMapPanel *dm = dynamic_cast<DensityMapPanel*>(*it);
      if (dm) dm->followMo(getSelectedMo(), getSelectedType() == "beta");
   }
}


void MoPanel::selectMo(int index)
{
   p_selectedRow = index;
   placeCursor(index);
   p_mogrid->SelectRow(index);
   tellDensityMap();

   //  Scrolling now would be a no-op: the table is filled while the panel
   //  is still off screen, and AutoSize() has just made the grid tall
   //  enough to hold every row, so MakeCellVisible() finds the row already
   //  "visible".  The pane then cuts the grid down to a few rows at scroll
   //  position 0, which shows the highest virtuals.  Scroll once the grid
   //  has the size it will be seen at.
   p_scrollPending = true;
   CallAfter(&MoPanel::scrollToSelection);

   showComposition();
}


//  The "Main atoms" column takes the room the others leave, and never less
//  than its heading; the cells end with an ellipsis, the tooltip is whole.
void MoPanel::fitMainAtoms()
{
   const int col = p_mogrid->GetNumberCols() - 1;
   if (col < 1 || p_mogrid->GetColLabelValue(col) != "Main atoms") return;
   int used = 0, headW = 0, headH = 0;
   for (int c = 0; c < col; c++) used += p_mogrid->GetColSize(c);
   const wxFont font = p_mogrid->GetLabelFont();
   p_mogrid->GetTextExtent("Main atoms", &headW, &headH, 0, 0, &font);
   const int width = std::max(headW + 12,
         p_mogrid->GetGridWindow()->GetClientSize().x - used - 1);
   if (width != p_mogrid->GetColSize(col)) p_mogrid->SetColSize(col, width);
}


void MoPanel::onGridWindowSize(wxSizeEvent& event)
{
   event.Skip();
   fitMainAtoms();
   if (p_scrollPending) CallAfter(&MoPanel::scrollToSelection);
}


void MoPanel::onIdle(wxIdleEvent& event)
{
   event.Skip();
   if (p_scrollPending) scrollToSelection();
   if (p_drawOnShow && hasFocus()) drawAtNewPoint();
}


/**
 * The orbital that was drawn, at the point now selected.  In idle time, so
 * that Play (whose timer runs between its steps) draws only where it stops,
 * and "Show MO while playing" has put its own orbital here first.
 */
void MoPanel::drawAtNewPoint()
{
   if (p_surfaceMode || p_computing > 0 || p_mogrid->GetNumberRows() == 0)
      return;
   for (VizPropertyPanel *p : VizPropertyPanel::getPanels(
            getCalculation()->getURL().toString(), "", getOwner()))
      if (p->isPlaying()) return;
   requestDraw();
}


void MoPanel::scrollToSelection()
{
   if (!p_scrollPending || p_mogrid == NULL) return;
   const int row = p_selectedRow;
   if (row < 0 || row >= p_mogrid->GetNumberRows()) {
      p_scrollPending = false;
      return;
   }
   //  Not laid out yet, or still the unconstrained AutoSize() height:
   //  wait for the next size event.
   int cw, ch;
   p_mogrid->GetGridWindow()->GetClientSize(&cw, &ch);
   const wxRect last = p_mogrid->CellToRect(p_mogrid->GetNumberRows() - 1, 0);
   if (!p_mogrid->IsShownOnScreen() || ch <= 0 || ch >= last.GetBottom())
      return;

   int ux, uy;
   p_mogrid->GetScrollPixelsPerUnit(&ux, &uy);
   if (uy > 0) {
      const wxRect r = p_mogrid->CellToRect(row, 0);
      const int y = std::max(0, r.y + r.height / 2 - ch / 2);
      //  Scroll units are coarser than a row's edge in a short grid: try the
      //  neighbouring units until the whole row is in view.
      const int units[] = { y / uy, y / uy - 1, y / uy + 1, y / uy - 2,
                            y / uy + 2 };
      for (int u : units) {
         if (u < 0) continue;
         p_mogrid->Scroll(-1, u);
         if (p_mogrid->IsVisible(row, 0, true)) break;
      }
   }
   if (!p_mogrid->IsVisible(row, 0, true)) p_mogrid->MakeCellVisible(row, 0);
   p_scrollPending = false;
}


string MoPanel::tableState() const
{
   wxString s;
   wxArrayInt sel = p_mogrid->GetSelectedRows();
   int vx, vy;
   p_mogrid->GetViewStart(&vx, &vy);
   int ux, uy;
   p_mogrid->GetScrollPixelsPerUnit(&ux, &uy);
   wxSize cs = p_mogrid->GetGridWindow()->GetClientSize();
   const int offset = p_mogrid->GetColLabelValue(0) == "Type" ? 1 : 0;
   s << "rows " << p_mogrid->GetNumberRows() << "\n";
   if (ewxChoice *tw = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE)) {
      s << "fieldTypes";
      for (unsigned i = 0; i < tw->GetCount(); i++) s << (i ? " | " : " ") << tw->GetString(i);
      s << "\nfieldSelected " << tw->GetStringSelection()
        << "\nfieldNote " << p_fieldDescription
        << "\nfieldNoteShown " << (p_fieldNote && p_fieldNote->IsShownOnScreen() ? 1 : 0);
      s << "\n" << "fieldTypeTip " << (tw->GetToolTip() ? tw->GetToolTip()->GetTip() : wxString()) << "\n";
   }
   //  Whole buttons, and none past the panel's edge.
   for (int id : { ID_CHOICE_MO_TYPE, ID_BUTTON_MO_COMPUTE, ID_BUTTON_MO_VIEWCOEF })
      if (wxWindow *w = FindWindow(id))
         s << "control " << (id == ID_CHOICE_MO_TYPE ? "view" : id == ID_BUTTON_MO_COMPUTE ? "compute" : "coeff")
           << " shown " << w->IsShownOnScreen() << " left " << w->GetPosition().x << " width " << w->GetSize().x
           << " best " << w->GetBestSize().x << " min " << w->GetMinSize().x << " panel " << GetClientSize().x << "\n";
   s << "surfaceMode " << p_surfaceMode << "\n";
   s << "tableShown " << (p_mogrid->IsShownOnScreen() ? 1 : 0) << "\n";
   //  The two energy-level graphs: shown, size and what they hold.
   for (XYPlotCanvas *plot : { p_plotReg, p_plotSym }) {
      int points = 0;
      for (int c = 0; c < plot->curveCount(); c++) points += plot->pointCount(c);
      s << (plot == p_plotReg ? "graphReg" : "graphSym") << " shown "
        << (plot->IsShownOnScreen() ? 1 : 0) << " size " << plot->GetSize().x
        << "x" << plot->GetSize().y << " at " << plot->GetPosition().x << "," << plot->GetPosition().y << " curves " << plot->curveCount()
        << " levels " << points << "\n";
   }
   if (wxWindow *cut = FindWindow(ID_TEXTCTRL_MO_CUTOFF))
      s << "coefControlsShown " << (cut->IsShownOnScreen() ? 1 : 0) << "\n";
   s << "virtNote " << p_virtNote << "\n";
   s << "headerHeight " << p_mogrid->GetColLabelSize() << "\n";
   if (const int c = p_mogrid->GetNumberCols() - 1;
       c > 0 && p_mogrid->GetNumberRows() > 0 &&
       p_mogrid->GetColLabelValue(c) == "Main atoms") {
      int h = 0, v = 0, right = 0;
      p_mogrid->GetCellAlignment(0, c, &h, &v);
      for (int k = 0; k <= c; k++) right += p_mogrid->GetColSize(k);
      s << "mainAtomsLeft " << (h == wxALIGN_LEFT ? 1 : 0) << "\n";
      s << "mainAtomsWidth " << p_mogrid->GetColSize(c) << "\n";
      s << "mainAtomsPastEdge " << right - cs.x << "\n";
   }
   s << "gridRect " << p_mogrid->GetRect().y << " " << p_mogrid->GetRect().height << "\n";
   s << "panelHeight " << GetSize().y << "\n";
   s << "header";
   for (int c = 0; c < p_mogrid->GetNumberCols(); c++)
      s << (c ? " | " : " ") << p_mogrid->GetColLabelValue(c);
   s << "\n";
   for (int r = 0; r < p_mogrid->GetNumberRows(); r++)
      if (p_mogrid->GetRowLabelSize() > 0 && !p_mogrid->GetRowLabelValue(r).empty())
         s << "named " << p_mogrid->GetRowLabelValue(r) << " " << r << "\n";
   s << "isoText " << p_slider->GetValue() << " " << p_slider->GetFloatValue() << "\n";
   for (int r = 0; r < p_mogrid->GetNumberRows(); r++) {
      s << "row";
      for (int c = 0; c < p_mogrid->GetNumberCols(); c++)
         s << (c ? " | " : " ") << p_mogrid->GetCellValue(r, c);
      s << "\n";
   }
   //  Controls laid over one another (the sizer was given less height than
   //  its contents need) are the "overlap" this reports.
   int overlaps = 0;
   const wxWindowList& kids = p_mogrid->GetParent()->GetChildren();
   for (wxWindowList::const_iterator a = kids.begin(); a != kids.end(); ++a) {
      if (!(*a)->IsShown()) continue;
      s << "child " << (*a)->GetClassInfo()->GetClassName() << " y="
        << (*a)->GetRect().y << " h=" << (*a)->GetRect().height << "\n";
      for (wxWindowList::const_iterator b = a; b != kids.end(); ++b) {
         if (b == a || !(*b)->IsShown()) continue;
         const wxRect x = (*a)->GetRect().Intersect((*b)->GetRect());
         if (x.width > 0 && x.height > 0) overlaps++;
      }
   }
   s << "overlaps " << overlaps << "\n";
   s << "selectedRow " << p_selectedRow << "\n";
   s << "selectedRows";
   for (size_t i = 0; i < sel.size(); i++) s << " " << sel[i];
   s << "\n";
   if (p_selectedRow >= 0 && p_selectedRow < p_mogrid->GetNumberRows()) {
      s << "selectedMo " << p_mogrid->GetCellValue(p_selectedRow, offset) << "\n";
      s << "selectedType " << (offset ? p_mogrid->GetCellValue(p_selectedRow, 0)
                                       : wxString("alpha")) << "\n";
      s << "selectedVisible " << p_mogrid->IsVisible(p_selectedRow, 0, true) << "\n";
      s << "aboveSelectedVisible " << (p_selectedRow > 0 &&
                                          p_mogrid->IsVisible(p_selectedRow - 1, 0, true)) << "\n";
   }
   s << "composition " << p_compSummary << "\n";
   {
      //  The box text as shown, its line breaks written \n, for the tests.
      wxString full = p_compFull;
      full.Replace("\n", "\\n");
      s << "compfull " << full.utf8_str().data() << "\n";
   }
   if (p_compBox && p_compText)
      s << "compbox border " << ((p_compBox->GetWindowStyleFlag() & wxBORDER_SIMPLE) ? 1 : 0)
        << " shown " << (p_compBox->IsShownOnScreen() ? 1 : 0)
        << " textheight " << multiLineHeight(p_compText)
        << " boxheight " << p_compBox->GetSize().y
        << " y " << p_compBox->GetPosition().y
        << " aboveBottom " << ((p_spinShown ? p_spinView->GetRect() : p_mogrid->GetRect()).GetBottom()) << "\n";
   s << "gridWindow " << cs.x << "x" << cs.y << "\n";
   s << "scrollY " << vy * uy << "\n";
   int first = -1, last = -1;
   for (int r = 0; r < p_mogrid->GetNumberRows(); r++) {
      if (p_mogrid->IsVisible(r, 0, true)) {
         if (first < 0) first = r;
         last = r;
      }
   }
   s << "visibleRows " << first << " " << last << "\n";
   if (p_spinShown) {
      wxString text = p_spinNote->GetLabel() + "\n";
      for (wxGrid *g : { p_spinSomo, p_spinPop, p_spinElem }) {
         if (g == p_spinPop) text += p_spinPopHead->GetLabel() + "\n";
         if (g == p_spinElem)
            text += p_spinLargest->GetLabel() + "\n" +
                    p_spinElemHead->GetLabel() + "\n";
         if (g->GetNumberRows() == 0) continue;
         for (int col = 0; col < g->GetNumberCols(); col++)
            text += (col ? " | " : "") + g->GetColLabelValue(col);
         text += "\n";
         for (int r = 0; r < g->GetNumberRows(); r++) {
            for (int col = 0; col < g->GetNumberCols(); col++)
               text += (col ? " | " : "") + g->GetCellValue(r, col);
            text += "\n";
         }
      }
      text.Replace("\n", "\\n");
      s << "spinView " << text << "\n";
      //  A click on a row must leave nothing selected: try it.
      int selected = 0;
      for (wxGrid *g : { p_spinSomo, p_spinPop }) {
         if (g->GetNumberRows() == 0) continue;
         g->SelectRow(0);
         g->SetGridCursor(0, 0);
         selected += (int)g->GetSelectedRows().size() + (g->IsInSelection(0, 0) ? 1 : 0);
      }
      s << "spinSelected " << selected << "\n";
      s << "spinViewWidth " << p_spinView->GetClientSize().x;
      for (wxGrid *g : { p_spinSomo, p_spinPop })
         s << " grid " << g->GetSize().x << " cols";
      for (wxGrid *g : { p_spinSomo, p_spinPop }) {
         int cols = 0;
         for (int c = 0; c < g->GetNumberCols(); c++) cols += g->GetColSize(c);
         s << " " << cols;
      }
      s << "\n";
   }
   return s.ToStdString();
}


/**
 * This is the callback for user selection from the MO menu.
 */
void MoPanel::OnMenuClick( wxCommandEvent& event )
{
   if (event.GetId() == DEFINEGRID) {
      showGridDlg();
   } else if (event.GetId() == TABLE ||
              event.GetId() == PLOT ||
              event.GetId() == PLOTSYM) {
      ewxConfig *config = ewxConfig::getConfig(INIFILE);
      config->Write("MO/Which", event.GetId());
      showMainView();
   } else if (event.GetId() == SOLID  ||
              event.GetId() == MESH ||
              event.GetId() == CONTOUR ||
              event.GetId() == DOTS) {
      SurfaceStyle::setSurfaceType(event.GetId() == DOTS ? 3
                                   : event.GetId() - SOLID);
      updateSurface();
   } else if (event.GetId() == REDGREEN  ||
              event.GetId() == REDBLUE ||
              event.GetId() == BLUEYELLOW ||
              event.GetId() == LIGHTDARK) {
      ewxConfig *config = ewxConfig::getConfig(INIFILE);
      SurfaceStyle::setPreset(event.GetId() - REDGREEN);
      updateIsoValue();
   } else if (event.GetId() == OPAQUE  ||
              event.GetId() == SEMITRANSPARENT) {
      ewxConfig *config = ewxConfig::getConfig(INIFILE);
      config->Write("MO/Transparency", event.GetId());
      SurfaceStyle::clearOpacity();
      updateIsoValue();
   }
}

void MoPanel::surfaceStyleChanged()
{
   updateSurface();
   updateIsoValue();
}

void MoPanel::resetColorMap()
{
//KLS TODO 
/*
   double fieldMin = cvsg()->getCurrentGrid()->fieldMin();
   double fieldMax = cvsg()->getCurrentGrid()->fieldMax();

   //  - update the Slicer gui (TODO: need access to the gui)

   //  - update necessary cmds' params
   UCommand *cmd = cmdMgr()->getCommand("CmdXYSlice");
   cmd->setParam("CMapMin",fieldMin);
   cmd->setParam("CMapMax",fieldMax);

   cmd = cmdMgr()->getCommand("CmdXZSlice");
   cmd->setParam("CMapMin",fieldMin);
   cmd->setParam("CMapMax",fieldMax);

   cmd = cmdMgr()->getCommand("CmdYZSlice");
   cmd->setParam("CMapMin",fieldMin);
   cmd->setParam("CMapMax",fieldMax);
*/

}

wxWindow* MoPanel::GetTearableContent()
{
  wxToolBar *tb = new wxToolBar(this, wxID_ANY,
          wxDefaultPosition, wxDefaultSize,
          wxTB_VERTICAL|wxTB_TEXT|wxTB_NOICONS,
          "MoPanel Menu");
 
  tb->AddRadioTool(TABLE,"Table", wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(PLOT,"Graph",wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(PLOTSYM,"Graph by Symmetries",wxNullBitmap,wxNullBitmap,"");

  tb->AddSeparator();

  tb->AddRadioTool(SOLID,"Solid", wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(MESH,"Mesh",wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(CONTOUR,"Contour",wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(DOTS,SurfaceStyle::surfaceTypeName(3),wxNullBitmap, wxNullBitmap, "");

  tb->AddSeparator();

  tb->AddRadioTool(REDGREEN,"Red/Green", wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(REDBLUE,"Red/Blue",wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(BLUEYELLOW,"Blue/Yellow",wxNullBitmap, wxNullBitmap, "");
  tb->AddRadioTool(LIGHTDARK,"Light/Dark",wxNullBitmap, wxNullBitmap, "");

  tb->AddSeparator();
  tb->AddTool(DEFINEGRID,"Define Grid...",wxNullBitmap, "");
//   tb->AddCheckTool(HIDE,"Hide Surface...",wxNullBitmap, "");
// Decided this was kinda lame anyway so remove it
  tb->AddSeparator();
  tb->AddRadioTool(SEMITRANSPARENT,"Semi-Transparent",wxNullBitmap,wxNullBitmap,  "");
  tb->AddRadioTool(OPAQUE,"Opaque",wxNullBitmap, wxNullBitmap, "");

  tb->Realize();

  ewxConfig *config = ewxConfig::getConfig(INIFILE);
  int id;
  config->Read("MO/Which", &id, TABLE);
  tb->ToggleTool(id,true);
  config->Read("MO/Colors", &id, REDGREEN);
  tb->ToggleTool(id,true);
  config->Read("MO/Surface", &id, SOLID);
  tb->ToggleTool(id,true);
  config->Read("MO/Transparency", &id, SEMITRANSPARENT);
  tb->ToggleTool(id,true);

  return tb;
}

void MoPanel::OnButtonMoViewcoefClick( wxCommandEvent& event )
{
   showCoeffs(true);

}

void MoPanel::showCoeffs(bool force)
{
   if (p_coeffsDlg == 0) {
      p_coeffsDlg = new MoCoeffs(this);
   }
   if (force || p_coeffsDlg->IsShownOnScreen()) {
      //  The per-function percentages are the alpha ones; the dialog
      //  itself only reads the alpha coefficients.
      MoAoBasis::Composition comp;
      const MoAoBasis::Composition *shown = 0;
      const int mo = getSelectedMo();
      if (getSelectedType() == "alpha" && ensureAoBasis() && mo >= 1 &&
          mo <= (int)p_aoRows[0].size() &&
          p_aoBasis->analyse(p_aoRows[0][mo-1], MoAoBasis::MULLIKEN, comp))
         shown = &comp;
      try {
         p_coeffsDlg->showCoeffs(
               dynamic_cast<ICalculation*>(getCalculation()), mo,
               shown ? &comp.perFunction : 0);
      } catch (const std::exception& ex) {
         p_coeffsDlg->Hide();
         if (p_fromStep) {
            getFW().showMessage(string("The coefficients of this orbital "
                                       "cannot be shown: ") + ex.what(), false);
            return;
         }
         wxMessageBox(wxString::Format("The coefficients of this orbital "
                                       "cannot be shown: %s", ex.what()),
                      "ECCE MO Coefficients", wxOK | wxICON_WARNING, this);
         return;
      }
      if (force) p_coeffsDlg->Show();
   }
}


namespace {
//  Shown only if building the basis takes noticeable time (Cr(CO)6 does).
class CompositionProgress
{
  public:
    //  quiet: no dialog
    CompositionProgress(wxWindow *parent, bool quiet)
      : p_parent(parent), p_dlg(0), p_quiet(quiet) {}
    ~CompositionProgress() { delete p_dlg; }
    void progress(double frac)
    {
      if (p_dlg == 0) {
        if (p_quiet || p_watch.Time() < 300) return;
        p_dlg = new ewxProgressDialog(_("MO composition"),
            _("Computing overlap integrals"), 100, p_parent,
            wxPD_AUTO_HIDE|wxPD_APP_MODAL|wxPD_SMOOTH);
        p_dlg->Show();
      }
      p_dlg->Update((int)(frac*100));
    }
  private:
    wxWindow *p_parent;
    ewxProgressDialog *p_dlg;
    bool p_quiet;
    wxStopWatch p_watch;
};
}


bool MoPanel::ensureAoBasis()
{
   if (p_aoTried) return p_aoBasis != nullptr;
   p_aoTried = true;
   p_aoWhy = "no basis set or MO coefficients";

   IPropCalculation *calc = getCalculation();
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   vector<string> symbols;
   vector<double> coords;
   if (calc == 0 || !MoAoBasis::fragmentGeometry(frag, symbols, coords))
      return false;
   CompositionProgress progress(wxGetTopLevelParent(this), p_fromStep);
   MoAoBasis *basis = new MoAoBasis();
   if (!basis->buildWithOrbitals(calc, symbols, coords, p_aoRows,
                                 [&](double frac) { progress.progress(frac); })) {
      p_aoWhy = basis->complaint.empty() ? p_aoWhy : basis->complaint;
      delete basis;
      return false;
   }
   p_aoBasis = basis;
   return true;
}


/**
 * The labels of an orbital's parts with the principal quantum number.  Which
 * MOs are core orbitals is found once per spin from the deepest ones only
 * (a core orbital cannot be anywhere else).
 */
vector<MoAoBasis::Share> MoPanel::namedTypes(const vector<MoAoBasis::Share>& types,
                                             int mo, bool beta)
{
   vector<MoAoBasis::Share> out = types;
   if (p_aoBasis == nullptr) return out;
   const int set = beta ? 1 : 0;
   const vector<string>& elements = p_aoBasis->elements;
   if (!p_coreDone[set]) {
      p_coreDone[set] = true;
      const int keep = std::min((int)p_aoRows[set].size(),
                                ShellLabel::coreCapacity(elements));
      vector< vector<ShellLabel::Part> > orbitals;
      for (int i = 0; i < keep; i++) {
         MoAoBasis::Composition comp;
         vector<ShellLabel::Part> parts;
         if (p_aoBasis->analyse(p_aoRows[set][i], MoAoBasis::MULLIKEN, comp))
            for (size_t k = 0; k < comp.types.size(); k++)
               parts.push_back(ShellLabel::Part(comp.types[k].atom,
                                                comp.types[k].l,
                                                comp.types[k].share));
         orbitals.push_back(parts);
      }
      p_coreInfo[set] = ShellLabel::coreOrbitals(elements, orbitals);
   }
   const vector<string> names = ShellLabel::atomNames(elements);
   const ShellLabel::Core none;
   const ShellLabel::Core& core =
      (mo >= 1 && mo <= (int)p_coreInfo[set].size()) ? p_coreInfo[set][mo-1] : none;
   for (size_t k = 0; k < out.size(); k++)
      out[k].label = ShellLabel::partName(elements, names,
         ShellLabel::Part(out[k].atom, out[k].l, out[k].share), core);
   return out;
}


namespace {
/** Parts largest first, as "O1 p 45.2%   H2 s 10.0%   other (3) 1.1%". */
string shareList(vector<MoAoBasis::Share> parts)
{
   std::stable_sort(parts.begin(), parts.end(),
       [](const MoAoBasis::Share& a, const MoAoBasis::Share& b) {
         return a.share > b.share; });

   string list;
   double other = 0.0;
   int hidden = 0, shown = 0;
   for (size_t k = 0; k < parts.size(); k++) {
      if (shown >= 10 || fabs(parts[k].share) < 0.005) {
         other += parts[k].share;
         hidden++;
         continue;
      }
      char buf[64];
      snprintf(buf, sizeof buf, "%s %.1f%%", parts[k].label.c_str(),
               100.0*parts[k].share);
      list += (shown++ ? "   " : "") + string(buf);
   }
   if (hidden > 0) {
      char buf[64];
      snprintf(buf, sizeof buf, "   other (%d) %.1f%%", hidden, 100.0*other);
      list += buf;
   }
   return list;
}
}


/**
 * The selected orbital's composition by atom and shell type, largest
 * first.  Mulliken, as the MO diagram uses; it is not bounded, so a
 * part can be negative or the largest can exceed 100%.
 */
void MoPanel::showComposition()
{
   if (p_compText == 0) return;
   p_compSummary.clear();

   const int mo = getSelectedMo();
   const string type = getSelectedType();
   wxString text;

   if (p_localised) {
      //  The label is the composition of a localised orbital.
      const int col = p_mogrid->GetNumberCols() - 3;
      wxString label = p_mogrid->GetCellValue(p_selectedRow, col) + " " +
                       p_mogrid->GetCellValue(p_selectedRow, col + 1);
      const wxString hybrids = p_mogrid->GetCellValue(p_selectedRow, col + 2);
      if (!hybrids.empty()) label += " (" + hybrids + ")";
      text = wxString::Format(_("Localised MO %d: %s"), mo, label);
   } else if (!p_isValid && p_mogrid->GetNumberRows() == 0) {
      // Nothing selected yet.
   } else if (!ensureAoBasis()) {
      text = wxString::Format(_("Composition not available: %s."), p_aoWhy);
   } else {
      const vector< vector<double> >& rows = p_aoRows[type == "beta" ? 1 : 0];
      MoAoBasis::Composition comp;
      if (mo < 1 || mo > (int)rows.size() ||
          !p_aoBasis->analyse(rows[mo-1], MoAoBasis::MULLIKEN, comp)) {
         text = _("Composition not available for this orbital.");
      } else {
         const string list = shareList(namedTypes(comp.types, mo, type == "beta"));
         p_compSummary = list;
         //  Whole atoms first: the shell list hides small parts under
         //  "other", so adding its shells up would fall short of an atom's share.
         vector<MoAoBasis::Share> atoms = comp.atoms;
         const vector<string> names = ShellLabel::atomNames(p_aoBasis->elements);
         for (size_t k = 0; k < atoms.size(); k++)
            if (atoms[k].atom >= 0 && atoms[k].atom < (int)names.size())
               atoms[k].label = names[atoms[k].atom];
         text = wxString::Format(_("MO %d%s, composition (%s population):\n"),
                  mo, type == "beta" ? " beta" : "",
                  MoAoBasis::methodName(MoAoBasis::MULLIKEN)) +
                _("By atom: ") + shareList(atoms) + "\n" + _("By shell: ") + list;
         if (MoAoBasis::sharesExceedWhole(comp.types))
            text += _("\nSome shares are negative, so the others add up to "
                      "more than 100 %.");
         if (fabs(comp.norm - 1.0) > 0.02)
            text += wxString::Format(_("\nOrbital norm %.3f, not 1: the "
                  "coefficients may not match the basis."), comp.norm);
      }
   }
   p_compFull = text;
   fitComposition();
}

/** Wraps the composition text to its box and gives the box the height it needs. */
void MoPanel::fitComposition()
{
   if (p_compText == 0 || p_compBox == 0) return;
   const int width = p_compBox->GetClientSize().x - 10;
   if (width < 60) return;   // not laid out yet
   wxString text = p_compFull;
   p_compText->SetLabel(text);
   if (!text.empty()) p_compText->Wrap(width);
   int h = multiLineHeight(p_compText) + 2;
   if (text.empty()) h = 0;
   if (p_compText->GetMinSize().y != h) {
      p_compText->SetMinSize(wxSize(50, h));
      //  Not inside this size event: the sizer would be mid-layout.
      CallAfter(&MoPanel::reflow);
   }
}

namespace {
//  The grid computation reports through this; the dialog, with Cancel, only
//  appears once the computation has run long enough to need it.
class ComputeProgress : public ProgressMonitor
{
  public:
    //  quiet: no dialog
    ComputeProgress(wxWindow *parent, bool quiet)
      : p_parent(parent), p_dlg(0), p_quiet(quiet) {}
    ~ComputeProgress() { delete p_dlg; }
    bool isInterrupted(const string& msg, int pct)
    {
      if (p_dlg == 0) {
        if (p_quiet || p_watch.Time() < 500) return false;
        p_dlg = new ewxProgressDialog("ECCE Compute MOs", msg, 100, p_parent,
            wxPD_AUTO_HIDE|wxPD_CAN_ABORT|wxPD_ELAPSED_TIME|wxPD_SMOOTH);
        p_dlg->Show();
      }
      return p_dlg->isInterrupted(msg, pct);
    }
  private:
    wxWindow *p_parent;
    ewxProgressDialog *p_dlg;
    bool p_quiet;
    wxStopWatch p_watch;
};
}


//  The |psi| whose surface encloses `share` of the integral of psi^2 over
//  the grid, from a histogram over log10|psi| weighted by psi^2 (2 million
//  points sort too slowly for a click).  `inBox` gets that integral in
//  bohr^-3: about 1 when the box holds the whole orbital.  0 for an empty
//  field.
static double enclosingIsovalue(SingleGrid *grid, double share, double &inBox)
{
   inBox = 0;
   const int *dim = grid->dimensions();
   const float *f = grid->fieldData();
   if (!f) return 0;
   const size_t n = (size_t)dim[0] * dim[1] * dim[2];
   double top = 0;
   for (size_t i = 0; i < n; i++) top = std::max(top, (double)fabs(f[i]));
   if (!(top > 0)) return 0;
   //  12 decades in 6000 bins: a bin is 0.5 % wide, below the 1 % at which
   //  a surface visibly moves; what lies under the floor weighs nothing.
   const int s_bins = 6000;
   const double s_decades = 12.0, lt = log10(top);
   std::vector<double> w(s_bins, 0.0);
   double total = 0;
   for (size_t i = 0; i < n; i++) {
      const double v = fabs(f[i]);
      if (v <= 0) continue;
      int b = (int)((lt - log10(v)) / s_decades * s_bins);
      if (b >= s_bins) continue;
      w[std::max(0, b)] += v * v;
      total += v * v;
   }
   double dv = 1.0;
   for (int k = 0; k < 3; k++)
      dv *= fabs(grid->corner()[k] - grid->origin()[k]) /
            std::max(1, dim[k] - 1) / 0.52917724924;
   inBox = total * dv;
   double acc = 0;
   for (int b = 0; b < s_bins; b++) {
      if (acc + w[b] >= share * total) {
         //  Interpolate inside the bin, linearly in log|psi|.
         const double t = w[b] > 0 ? (share * total - acc) / w[b] : 0.0;
         return pow(10.0, lt - (b + t) * s_decades / s_bins);
      }
      acc += w[b];
   }
   return pow(10.0, lt - s_decades);
}


//  Points per axis and the box (x0 x1 y0 y1 z0 z1) of the next compute.
//  The points follow a spacing in Angstrom, not a fixed count per axis: 30
//  points over a padded box left a Li2 core density about three cells
//  across, drawn as a polyhedron (#1557).  The total is capped, so a large
//  molecule gets a coarser spacing instead of an unbounded compute.  The
//  Grid dialog's numbers are a minimum.
void MoPanel::requestedGrid(int dim[3], double box[6], int factor)
{
   //  0.1 A puts ~10 points across a 1 A lobe; 2 million points is a few
   //  seconds of density for a 50-atom molecule on a laptop.  A saved image
   //  (factor > 1) is finer by the factor, up to 160^3.
   const double s_maxPoints = 2.0e6, s_maxFinePoints = 160.0 * 160.0 * 160.0;
   //  The per-atom walk is several times slower per point (37 s for benzene
   //  at 2 million): it gets a coarser grid instead of a minute's wait.
   const double s_maxWalkPoints = 3.0e5, s_maxWalkFinePoints = 1.0e6;
   // Could not do this at create time becaus fragment is not yet set
   updateGridDlg();
   bool uniform;
   float b[6];
   int asked[3];
   p_griddlg->getResolution(asked[0], asked[1], asked[2], uniform);
   p_griddlg->getExtent(b[0], b[1], b[2], b[3], b[4], b[5]);
   std::copy(b, b + 6, box);
   factor = std::max(1, factor);
   const bool walk = computesByWalk();
   const double cap = factor > 1 ? (walk ? s_maxWalkFinePoints : s_maxFinePoints)
                                 : (walk ? s_maxWalkPoints : s_maxPoints);
   //  The minimum takes part in the cap: raised afterwards, a long chain's
   //  short axes would multiply a grid that had just met it.
   int least[3];
   for (int k = 0; k < 3; k++)
      least[k] = std::max(2, std::min(factor > 1 ? 160 : asked[k],
                                      asked[k] * factor));
   double h = std::max(1.0e-4, p_gridSpacing / factor);
   for (int tries = 0; tries < 2000; tries++, h *= 1.02) {
      double total = 1.0;
      bool atLeast = true;
      for (int k = 0; k < 3; k++) {
         //  Counted in double: a huge box or a tiny spacing overflows an int.
         const double n =
            std::min(1.0e6, ceil(fabs(box[2*k+1] - box[2*k]) / h) + 1);
         dim[k] = std::max(least[k], (int)n);
         atLeast = atLeast && dim[k] == least[k];
         total *= dim[k];
      }
      //  Only an explicit request above the cap is drawn above it.
      if (total <= cap || atLeast) break;
   }
}


void MoPanel::OnButtonMoComputeClick( wxCommandEvent& event )
{
   if (MolSurfaceView::isKind(selectedFieldKey())) return;   // draws itself
   //  The newest request wins, also over an orbital still being computed.
   if (!p_fromClick) {
      cancelDraw();
      p_fromStep = false;
   }
   struct Computing {
      MoPanel *panel;
      explicit Computing(MoPanel *p) : panel(p) { panel->p_computing++; }
      ~Computing()
      {
         if (--panel->p_computing == 0 && panel->p_drawPending)
            panel->CallAfter(&MoPanel::drawSelected);
      }
   } computing(this);

   WxVizToolFW& fw = getFW();
   IPropCalculation *expt = getCalculation();
   ICalculation *escalc = dynamic_cast<ICalculation*>(expt);
   INTERNALEXCEPTION(escalc, "Cannot down cast to ICalucation");
   SGContainer& sg = fw.getSceneGraph();

   // p_isValid can go false after this button was last enabled --
   // updateUIOptions() enables/disables it based only on whether the
   // calculation has a valid basis set, but fillUI() can separately mark
   // p_isValid false afterward (e.g. "no MO coefficients", a calculation
   // that never finished/failed) without ever re-touching the button's
   // enabled state. Building and executing ComputeMoCmd against missing
   // coefficient data crashed; guard here directly rather than relying
   // on the button's enabled state always being kept in sync.
   if (!p_isValid) {
      fw.showMessage("This calculation does not have the data needed to "
            "compute orbitals.", false);
      return;
   }

   // Take the focus
   setFocus(true);

   ComputeProgress progress(this, p_fromStep);
   std::unique_ptr<wxBusyCursor> busy(p_fromStep ? new wxBusyCursor : nullptr);

   Command *cmd = new ComputeMoCmd("Compute Mo", &sg, expt, &progress);

   string fieldtype = "MO";
   fieldtype = selectedFieldKey();
   cmd->getParameter("FieldType")->setString(fieldtype);
   ewxTextCtrl *cutoff = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_MO_CUTOFF);
   cmd->getParameter("CoefCutoff")->setDouble(cutoff->getValueAsDouble());
   cmd->getParameter("SelectedMO")->setInteger(getSelectedMo()); // starts at 1
   cmd->getParameter("Type")->setString(getSelectedType());
   const JCode* cap = escalc->application();
   cmd->getParameter("Code")->setString(cap->name());

   //  A click starts from the default box; the recomputes of the face
   //  check (p_gridRound > 0) keep the growth.
   if (p_gridRound == 0) {
      for (int k = 0; k < 6; k++) p_gridGrow[k] = 0;
      p_computeMs = 0;
   }

   int dim[3];
   double box[6];
   requestedGrid(dim, box, p_gridFactor);
   if (p_finished && p_finished->key == orbitalKey() &&
       std::equal(dim, dim + 3, p_finished->dim) &&
       std::equal(box, box + 6, p_finished->box))
      static_cast<ComputeMoCmd*>(cmd)->setField(p_finished->field);
   cmd->getParameter("resX")->setInteger(dim[0]);
   cmd->getParameter("resY")->setInteger(dim[1]);
   cmd->getParameter("resZ")->setInteger(dim[2]);
   cmd->getParameter("fromX")->setDouble(box[0]);
   cmd->getParameter("toX")->setDouble(box[1]);
   cmd->getParameter("fromY")->setDouble(box[2]);
   cmd->getParameter("toY")->setDouble(box[3]);
   cmd->getParameter("fromZ")->setDouble(box[4]);
   cmd->getParameter("toZ")->setDouble(box[5]);
   wxStopWatch computeWatch;
   fw.execute(cmd);
   p_computeMs += computeWatch.Time();

   if (signedView(fieldtype)) {
      const string why = cmd->getParameter("FieldComplaint")->getString(),
                   fact = cmd->getParameter("FieldFact")->getString();
      if (!why.empty()) p_fieldTold[fieldtype] = "Not drawn: " + why;
      else if (!fact.empty()) p_fieldTold[fieldtype] = "Drawn from " + fact + ".";
      else if (cmd->getParameter("FieldFailed")->getInteger() == 0) {
         auto told = p_fieldTold.find(fieldtype);
         if (told != p_fieldTold.end() && told->second.compare(0, 10, "Not drawn:") == 0)
            p_fieldTold.erase(told);
      }
      updateFieldNote();
   }

   //  A cancelled or failed compute: nothing new to draw, and what is in
   //  the scene is not the orbital now selected.
   if (cmd->getParameter("FieldFailed")->getInteger() > 0) {
      if (p_fromClick) dropDrawnSurface();
      event.Skip();
      return;
   }

   //  Coefficients that do not fit the basis are not a zero grid, and the
   //  grid still holds the previous orbital: say what is wrong and stop.
   const int usedWidth = cmd->getParameter("FallbackWidth")->getInteger();
   if (usedWidth > 0) {
      reportBasisFallback(cmd->getParameter("FallbackFrom")->getInteger(),
                          usedWidth);
   } else if (p_basisWarning != 0 && p_basisWarning->IsShown()) {
      //  This orbital came from the basis ECCE holds: nothing to warn of.
      GetSizer()->Show(p_basisWarning, false, true);
      GetSizer()->Layout();
   }

   const int coefWidth = cmd->getParameter("CoefWidth")->getInteger();
   if (coefWidth > 0) {
      reportBasisMismatch(coefWidth,
                          cmd->getParameter("BasisWidth")->getInteger(),
                          cap->name());
      if (p_fromClick) dropDrawnSurface();
      event.Skip();
      return;
   }

   // Get min,max of computed field
   double fieldMin = 0.;
   double fieldMax = 0.;

   SingleGrid *grid = sg.getCurrentGrid();
   if (grid) {
      fieldMin = grid->fieldMin();
      fieldMax = grid->fieldMax();
   }

   bool validField = true;
   if (fieldMax > fieldMin) {

      // Once the MO field is computed, we need to decide what, if anything,
      // to display.  It would seem strange to not have anything displayed,
      // however if Surface/Hide is toggled on and the Slicer planes are
      // toggled off then nothing should be displayed.
      // (I don't currently have access to the Hide toggle, I can't change it.)

      // (Need a way to get params of any cmd)
      //      char *displayType = cmdMgr()->getParam(s_cmdLibName,
      //                                "SurfDisplayType","IsosurfStyle",

      // --- Isosurface  (TODO: what if Surface/Hide is toggled on?)
      double posR, posG, posB, negR, negG, negB;
      getSurfaceColors(posR, posG, posB, negR, negG, negB);

      // Determine max abs value of field for the (abs value) slider
      // Bruce says that for spin density, its better to hardwire the max
      // scale to no omre than 1.0 but probably even less.
      // Edo suggests we use a log scale instead.
      // Now we decided to hardwire the density max to 1.0.
      float absIsovalMax = 0.2; // default for spin density
      bool espSurface = (fieldtype == ESP_FIELD_TYPE ||
                         fieldtype == ESP_CHARGES_FIELD_TYPE);
      if (fieldtype == "Density" || espSurface) {
         absIsovalMax = 0.2; // default for density
      } else if (fieldtype == "MO" || fieldtype == "Localised MO") {
         absIsovalMax = fabs(fieldMin) > fabs(fieldMax) ?
            fabs(fieldMin) : fabs(fieldMax);

      }

      // Pct of computed field's (absolute) range for initial isovalue
      // Was class static before
      const double s_isovalPct = 0.25;

      // set the initial slider value and the corresponding Cmd parameter:
      double isovalue = log10(s_isovalPct * absIsovalMax);

      //  AN ESP MAP IS READ ON A DIFFERENT SURFACE FROM A DENSITY BLOB.
      //
      //  The density default above works out at 0.05 e/bohr^3, which is
      //  deep inside the molecule: in the bonding region the potential
      //  is dominated by the electron cloud and is negative almost
      //  everywhere, so the map comes out uniformly red however well the
      //  colour scale is chosen.  That was mistaken for a colour bug
      //  three times over.
      //
      //  The convention for an electrostatic potential map is the 0.002
      //  isosurface -- the molecular surface, roughly where van der
      //  Waals contact happens -- and that is where the familiar
      //  red-negative/blue-positive pattern lives.  The slider still
      //  moves it, and the colour scale now follows the slider.
      if (espSurface) {
         isovalue = log10(0.002);
      }
      //  At 0.05 a d electron's spin lies inside the atom spheres;
      //  10^-2.5 shows it around the atom.
      if (fieldtype == "Spin Density") {
         isovalue = -2.5;
      }
      Fukui::Kind fukuiKind;
      if (fieldtype == DEFORMATION_FIELD_TYPE) isovalue = log10(DEFORMATION_ISOVALUE);
      if (Fukui::kindOf(fieldtype, fukuiKind)) isovalue = log10(Fukui::ISOVALUE);
      //  An orbital starts at the surface enclosing 90 % of its probability:
      //  a share of the orbital, unlike a share of max|psi|, which follows how
      //  close the grid comes to the peak (0.1 A moved it 40 %).
      if (fieldtype == "MO" || fieldtype == "Localised MO")
         isovalue = orbitalStartIsoLog(grid, true);
      //  The total density starts where every drawn bond is still joined.
      if (fieldtype == "Density")
         isovalue = densityStartIsoLog(grid, isovalue);
      //  ELF and LOL run 0..1, s of an NCI surface about 0..2: the slider
      //  is a log10 one, and these views are driven from the row's boxes.
      bool nciView = false;
      const bool fieldView = fieldViewSelected(&nciView);
      if (p_keepIso) isovalue = p_keepIsoLog;
      if (fieldView) {
         isovalue = log10(fieldViewIsovalue(fieldtype));
         absIsovalMax = fieldtype == ELF_FIELD_TYPE || fieldtype == LOL_FIELD_TYPE ? 1.0 : 2.0;
      }

      cmd = new IsoSurfaceCmd("Iso Surface", &sg, expt);
      applyEspRange(cmd);
      cmd->getParameter("isovalue")->setDouble(pow(10.0, isovalue));
      cmd->getParameter("rhoCutoff")->setDouble(fieldViewCutoff());
      cmd->getParameter("transparency")->setDouble(getTransparency());
      cmd->getParameter("positiveRed")->setDouble(posR);
      cmd->getParameter("positiveGreen")->setDouble(posG);
      cmd->getParameter("positiveBlue")->setDouble(posB);
      cmd->getParameter("negativeRed")->setDouble(negR);
      cmd->getParameter("negativeGreen")->setDouble(negG);
      cmd->getParameter("negativeBlue")->setDouble(negB);
      fw.execute(cmd);

      updateSurface();


      p_slider->SetValue(isovalue);
      updateIsoValue(isovalue);
      p_facesCheckedIso = pow(10.0, isovalue);

      //  A surface cut at the grid faces is not the orbital's: enlarge the
      //  box on those sides and compute again, within a size limit.
      if (!fieldView) {
         double faceMax[6];
         const int cut = gridFacesCut(p_facesCheckedIso, faceMax);
         if (cut) {
            //  The tail falls off at least ~e-fold per Angstrom, so the
            //  step follows how far above the isovalue the face still is
            //  instead of a fixed 2 A that ran out after three rounds.
            const float s_maxEdge = 40.0;
            const double *o = grid->origin(), *cr = grid->corner();
            bool grown = false;
            for (int k = 0; k < 6 && p_gridRound < 6; k++) {
               if (!(cut & (1 << k))) continue;
               const double step = std::min(8.0, std::max(2.0,
                  log(faceMax[k] / p_facesCheckedIso) + 1.0));
               if (fabs(cr[k/2] - o[k/2]) + step > s_maxEdge) continue;
               p_gridGrow[k] += step;
               grown = true;
            }
            if (grown) {
               p_gridRound++;
               if (p_fromClick && startBackground(p_gridRound)) {
                  p_drawnType = fieldtype;
                  p_shownOrbital.clear();
                  p_gridRound--;
                  return;
               }
               OnButtonMoComputeClick(event);
               p_gridRound--;
               return;
            }
            fw.showMessage("The surface reaches beyond the grid; raise the "
                           "isovalue or enlarge the grid (Grid...)", false);
         }
      }

      p_espDrawnType = (espSurface || nciView) ? fieldtype : string();
      p_drawnType = fieldtype;
      if (p_fieldDescription == _("Click an orbital to draw it.")) updateFieldNote();
      //  The composition describes the selected MO, not a density or ESP
      //  surface.
      const bool moDrawn = fieldtype == "MO" || fieldtype == "Localised MO";
      p_shownOrbital = moDrawn ? orbitalKey() : string();
      if (moDrawn) p_drawCount++;
      if (p_compBox != 0 && GetSizer()->IsShown(p_compBox) != moDrawn) {
         GetSizer()->Show(p_compBox, moDrawn);
         reflow();
      }
      refreshEspBar();

      // --- Deal with orthogonal slices (Slicer gui)
      // We need to update the max values of all 3 ortho slice sliders and
      // reset the current values if, for example, we have reduced the
      // resolution along one axis and the previous ortho slice on that axis
      // is invalid.

      // Update any displayed orthogonal slicing planes:
      /* KLS
         if (slicer() != (SlicerGUI*)0 ) {
      // Update the max values of the slices
      slicer()->updateSlicesMax();
      // Update the min & max values of the colormap
      slicer()->updateCMapMinMax();
      slicer()->displaySlices(cvsg());
      }
       */
   } else if (p_fromClick) {
      //  No dialog in the way of stepping through the table.
      validField = false;
      dropDrawnSurface();
      fw.showMessage("This orbital is zero on the grid: the output does not "
                     "hold it, or only in shells that cannot be drawn.");
   } else {
      validField = false;
      ewxMessageDialog dlg(this, 
            "The grid value for this MO is 0.  This may be \n"
            "because this MO was NOT provided by the code or it \n"
            "may be that there was no contribution from any of \n"
            "shells currently supported by the compute algorithm.\n",
            "ECCE Error", wxOK|wxICON_EXCLAMATION);
      (void)dlg.ShowModal();
      dlg.Destroy();
      fw.showMessage("Display is unchanged.");
   }

   // --- Make this available only if we really have a valid field
   p_slider->Enable(validField);
   //fw.getSceneGraph().getMORoot()->whichChild.setValue(SO_SWITCH_ALL);


   resetColorMap();

   event.Skip();
}



/**
 * The output's MO coefficients and the basis ECCE holds for the calculation
 * have different numbers of functions.  Said once per calculation in a
 * dialog (ECCE_TEST_DIALOG_CLOSE logs it), then only in the status line.
 */
void MoPanel::reportBasisMismatch(int coefWidth, int basisWidth,
                                  const string& code)
{
   WxVizToolFW& fw = getFW();
   const string url = getCalculation()->getURL().toString();
   const wxString shortText = wxString::Format(
         "Orbital not drawn: the output has %d basis functions, ECCE's "
         "basis set for this calculation has %d.", coefWidth, basisWidth);
   if (p_fromStep || p_mismatchReported.count(url)) {
      fw.showMessage(shortText.ToStdString(), false);
      return;
   }
   p_mismatchReported.insert(url);

   wxString text = basisWidth > 0 ?
      wxString::Format("ECCE cannot draw this orbital: the output has %d "
            "basis functions, but the basis set ECCE has for this "
            "calculation has %d.\n\nThe calculation probably used a "
            "different basis set than ECCE expects.",
            coefWidth, basisWidth) :
      wxString::Format("ECCE cannot draw this orbital: the output has %d "
            "basis functions, and ECCE could not build the basis set it "
            "has for this calculation.", coefWidth);
   if (code == "ORCA") {
      text += "\n\nCalculations made with ORCA input from ECCE before "
              "9.0.0-alpha.7 have this problem -- rerun them.";
   }
   ewxMessageDialog dlg(this, text, "ECCE Error", wxOK|wxICON_EXCLAMATION);
   (void)dlg.ShowModal();
   dlg.Destroy();
   fw.showMessage(shortText.ToStdString(), false);
}


/** The warning's row, empty and hidden until a Compute needs it. */
void MoPanel::buildBasisWarning()
{
   p_basisWarning = new ewxStaticText(this, wxID_STATIC, wxEmptyString);
   p_basisWarning->SetForegroundColour(wxColour(160, 40, 0));
   GetSizer()->Add(p_basisWarning, 0, wxEXPAND|wxALL, 5);
   GetSizer()->Show(p_basisWarning, false, true);
   addOrbitalPointNote(this, GetSizer(), getCalculation());
}


/**
 * The calculation's stored basis set lost part of itself when an older
 * ECCE saved it, and ECCE now completes it from the library; this output
 * was made without that part.  The orbital is drawn with the basis the
 * output used.  Said in the panel for as long as it shows such an orbital,
 * and once per calculation in a dialog.
 */
void MoPanel::reportBasisFallback(int repairedWidth, int usedWidth)
{
   const wxString text = wxString::Format(
         "Warning: drawn with the %d-function basis the output used; the "
         "complete basis has %d (stored basis lacks a part).",
         usedWidth, repairedWidth);
   const wxString detail = wxString::Format(
         "The output has %d basis functions, but the complete basis set "
         "for this calculation has %d. Its stored basis set is missing a "
         "part (saved by an older ECCE) and the run used it that way, so "
         "orbitals are drawn with the %d-function basis the output used.",
         usedWidth, repairedWidth, usedWidth);
   p_basisWarning->SetLabel(text);
   p_basisWarning->Wrap(280);
   GetSizer()->Show(p_basisWarning, true, true);
   GetSizer()->Layout();

   WxVizToolFW& fw = getFW();
   fw.showMessage("Orbital drawn with the basis set the output used "
                  "(it differs from ECCE's complete basis set).", false);
   const string url = getCalculation()->getURL().toString();
   if (p_fromStep || !p_fallbackReported.insert(url).second) return;
   ewxMessageDialog dlg(this, detail + "\n\nThe orbital is drawn, and a "
         "warning stays in the MOs panel.", "ECCE Warning",
         wxOK|wxICON_EXCLAMATION);
   (void)dlg.ShowModal();
   dlg.Destroy();
}


GridDlg *MoPanel::getGridDlg()
{
   if (p_griddlg == 0) {
      p_griddlg = new GridDlg(this);
      ewxConfig *config = ewxConfig::getConfig(INIFILE);
      int x,y,z;
      bool uniform;
      config->Read("Grid/x",&x,30);
      config->Read("Grid/y",&y,30);
      config->Read("Grid/z",&z,30);
      config->Read("Grid/uniform",&uniform,true);
      p_griddlg->setResolution(x,y,z,uniform);


      p_griddlg->Connect(wxID_OK, wxEVT_COMMAND_BUTTON_CLICKED,
            (wxObjectEventFunction) (wxEventFunction)
            &MoPanel::OnGridOkButton, 0, this);
      p_griddlg->Connect(wxID_APPLY, wxEVT_COMMAND_BUTTON_CLICKED,
            (wxObjectEventFunction) (wxEventFunction)
            &MoPanel::OnGridOkButton, 0, this);

   }
   wxPoint pos = wxGetMousePosition();
   p_griddlg->SetSize(pos.x, pos.y, -1, -1);
   return p_griddlg;
}

void MoPanel::updateGridDlg()
{
   GridDlg *grid = getGridDlg();

   SGFragment *frag = getFW().getSceneGraph().getFragment() ;
   if (frag) {
      //  Diffuse orbitals of a linear molecule reach far across the bond
      //  axis; the face check in OnButtonMoComputeClick grows the box
      //  from here where the surface is still cut.
      const float s_boundingBoxExtra = 4.0;
      //  Every atom, not getBoundBox(): that one covers only the selected
      //  atoms when there is a selection (#892).
      float xmin = 0, ymin = 0, zmin = 0, xmax = 0, ymax = 0, zmax = 0;
      for (int i = 0; i < (int)frag->numAtoms(); i++) {
         const double *x = frag->atomRef(i)->coordinates();
         if (i == 0 || x[0] < xmin) xmin = x[0];
         if (i == 0 || x[1] < ymin) ymin = x[1];
         if (i == 0 || x[2] < zmin) zmin = x[2];
         if (i == 0 || x[0] > xmax) xmax = x[0];
         if (i == 0 || x[1] > ymax) ymax = x[1];
         if (i == 0 || x[2] > zmax) zmax = x[2];
      }

      xmin -= s_boundingBoxExtra + p_gridGrow[0];
      xmax += s_boundingBoxExtra + p_gridGrow[1];
      ymin -= s_boundingBoxExtra + p_gridGrow[2];
      ymax += s_boundingBoxExtra + p_gridGrow[3];
      zmin -= s_boundingBoxExtra + p_gridGrow[4];
      zmax += s_boundingBoxExtra + p_gridGrow[5];
      grid->setExtent(xmin,xmax,ymin,ymax,zmin,zmax);

   }
}


/**
 * Popup the Grid Dialog and make sure its initialized.
 */
void MoPanel::showGridDlg()
{
   updateGridDlg();
   getGridDlg()->Show();
}




void MoPanel::OnGridOkButton(wxCommandEvent& evt)
{
   ewxConfig *config = ewxConfig::getConfig(INIFILE);
   int x,y,z;
   bool uniform;
   p_griddlg->getResolution(x,y,z,uniform);

   config->Write("Grid/x",x);
   config->Write("Grid/y",y);
   config->Write("Grid/z",z);
   config->Write("Grid/uniform",uniform);
   evt.Skip();
   //  No Compute button to press for an orbital.
   if (!p_surfaceMode && !p_drawnType.empty()) requestDraw(true);
}

void MoPanel::OnMoSelection(wxGridEvent& event)
{
   event.Skip();
   if (!p_placingCursor) rowPicked(event.GetRow());
}


void MoPanel::rowPicked(int row)
{
   p_selectedRow = row;
   p_fromStep = false;
   tellDensityMap();
   chooseMoFieldType();
   showComposition();
   showCoeffs(false);
   requestDraw();
}


//  Keep the grid's cursor on the selected row: the arrow keys start there.
void MoPanel::placeCursor(int row)
{
   if (row < 0 || row >= p_mogrid->GetNumberRows()) return;
   const bool placing = p_placingCursor;
   p_placingCursor = true;
   p_mogrid->SetGridCursor(row, std::max(0, p_mogrid->GetGridCursorCol()));
   p_placingCursor = placing;
}


string MoPanel::orbitalKey() const
{
   if (p_selectedRow < 0 || p_selectedRow >= p_mogrid->GetNumberRows())
      return string();
   return selectedFieldKey() + " " + getSelectedType() + " " +
          std::to_string(getSelectedMo());
}


/**
 * Draw the selected orbital once the events already waiting are handled, so
 * that a run of clicks or a held arrow key draws only where it ends.
 */
void MoPanel::requestDraw(bool force)
{
   p_drawForced = p_drawForced || force;
   p_drawOnShow = false;
   if (p_drawPending) return;
   p_drawPending = true;
   CallAfter(&MoPanel::drawSelected);
}


void MoPanel::drawSelected()
{
   //  In a compute's progress dialog: it asks again when it is through.
   if (!p_drawPending || p_computing > 0) return;
   const bool force = p_drawForced;
   p_drawPending = p_drawForced = false;
   if (p_surfaceMode || p_mogrid == 0 || p_selectedRow < 0 ||
       p_selectedRow >= p_mogrid->GetNumberRows())
      return;
   //  The arrow keys move the cursor without the row's highlight.
   if (!p_mogrid->IsInSelection(p_selectedRow, 0))
      p_mogrid->SelectRow(p_selectedRow);
   if (!p_isValid) return;

   p_job.reset();
   showDrawProgress(-1);
   //  The cached grids do not say which cutoff they were made with, and a
   //  value typed without Enter counts for the next orbital too.
   const wxString cutoff =
      ((wxTextCtrl*)FindWindow(ID_TEXTCTRL_MO_CUTOFF))->GetValue();
   if (cutoff != p_drawCutoff) {
      if (!p_drawnType.empty()) dropDrawnSurface();
      p_drawCutoff = cutoff;
   }
   const bool shown = !force && orbitalKey() == p_shownOrbital;
   if (hiddenByUser()) {
      if (shown) return;
      //  Ticking the box must not bring back another orbital's surface.
      dropDrawnSurface();
      p_drawOnShow = true;
      return;
   }
   if (shown) {
      if (!hasFocus()) setFocus(true);
      return;
   }
   p_drawWatch.Start();
   if (!startBackground(0)) drawNow(0, nullptr);
}


//  The orbitals from results.h5 for the shown geometry, built once per
//  geometry; false without a usable file.
bool MoPanel::evaluatorFromResults()
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   vector<string> symbols;
   vector<double> coords;
   if (!frag || !MoAoBasis::fragmentGeometry(frag, symbols, coords))
      return false;
   if (!p_evaluator || p_evaluator->symbols != symbols ||
       p_evaluator->coordsAng != coords) {
      p_evaluator = std::make_shared<DensityPlane::Evaluator>();
      if (!p_evaluator->build(getCalculation(), frag))
         p_evaluator->fromResults = false;
   }
   return p_evaluator->fromResults;
}


//  ComputeMoCmd walks the basis atom by atom for localised orbitals, without
//  results.h5, or under ECCE_SURFACE_PROPS=1 (its own condition).
bool MoPanel::computesByWalk()
{
   return getenv("ECCE_SURFACE_PROPS") ||
          selectedFieldKey() == "Localised MO" || !evaluatorFromResults();
}


/**
 * Compute the selected orbital in threads, from results.h5.  False when that
 * cannot be done (no such file, a localised orbital) or is not needed (the
 * grid is cached): the caller then draws it directly.
 */
bool MoPanel::startBackground(int round)
{
   if (selectedFieldKey() != "MO" || getenv("ECCE_SURFACE_PROPS")) return false;
   //  First: taking the viewer may change the geometry step shown.
   if (!hasFocus()) setFocus(true);
   SGContainer& sg = getFW().getSceneGraph();

   if (round == 0) std::fill(p_gridGrow, p_gridGrow + 6, 0.f);
   std::unique_ptr<DrawJob> job(new DrawJob);
   requestedGrid(job->dim, job->box, p_gridFactor);
   for (int k = 0; k < 3; k++) if (job->dim[k] < 2) return false;
   job->key = orbitalKey();
   SingleGrid *cached = sg.getMOGrid(job->key);
   SingleGrid wanted;
   wanted.dimensions(job->dim[0], job->dim[1], job->dim[2]);
   wanted.origin(job->box[0], job->box[2], job->box[4]);
   wanted.corner(job->box[1], job->box[3], job->box[5]);
   if (cached && cached->compare(&wanted)) return false;

   if (!evaluatorFromResults()) return false;

   job->ev = p_evaluator;
   job->mo = getSelectedMo();
   job->beta = getSelectedType() == "beta";
   job->round = round;
   job->start();
   p_job = std::move(job);
   p_backgroundCount++;
   p_drawTimer.Start(15);
   return true;
}


void MoPanel::onDrawTimer(wxTimerEvent& WXUNUSED(event))
{
   if (!p_job) {
      p_drawTimer.Stop();
      return;
   }
   if (p_computing > 0) return;
   const int planes = p_job->dim[2], done = p_job->done.load();
   if (done < planes) {
      if (p_drawWatch.Time() > 500) showDrawProgress(done * 100 / planes);
      return;
   }
   p_drawTimer.Stop();
   std::unique_ptr<DrawJob> job(std::move(p_job));
   //  Another panel has the viewer, or another row was chosen: not wanted.
   if (hasFocus() && !p_surfaceMode && !p_drawPending &&
       job->key == orbitalKey())
      drawNow(job->round, job.get());
   if (!p_job) showDrawProgress(-1);
}


/** Through the Compute button's path, the one place that builds a surface. */
void MoPanel::drawNow(int round, const DrawJob *finished)
{
   const int savedRound = p_gridRound;
   p_gridRound = round;
   p_finished = finished;
   p_fromClick = true;
   wxCommandEvent unused;
   OnButtonMoComputeClick(unused);
   p_fromClick = false;
   p_finished = nullptr;
   p_gridRound = savedRound;
}


void MoPanel::cancelDraw()
{
   p_drawPending = p_drawForced = p_drawOnShow = false;
   p_drawTimer.Stop();
   p_job.reset();
   showDrawProgress(-1);
}


bool MoPanel::drawProgressShown() const
{
   return p_drawGauge && p_drawGauge->IsShown();
}


void MoPanel::showDrawProgress(int percent)
{
   if (p_drawGauge == 0) return;
   if (percent >= 0) p_drawGauge->SetValue(std::min(percent, 100));
   if (p_drawGauge->IsShown() != (percent >= 0))
      p_drawGauge->Show(percent >= 0);
}

//  A click on a column heading of the localised table sorts its rows by that
//  column (again: the other way).  Alpha and beta stay separate blocks.
void MoPanel::OnMoLabelClick(wxGridEvent& event)
{
   const int col = event.GetCol();
   if (!p_localised || col < 0 || p_mogrid->GetNumberRows() == 0) {
      event.Skip();
      return;
   }
   sortTable(col, col == p_sortCol ? !p_sortAscending : true);
}


//  The same as a click on the heading; for scripts and tests.
bool MoPanel::sortByHeading(const string& heading, bool ascending)
{
   for (int c = 0; p_mogrid && c < p_mogrid->GetNumberCols(); c++)
      if (p_mogrid->GetColLabelValue(c) == wxString::FromUTF8(heading.c_str()) &&
          p_mogrid->GetNumberRows() > 0) {
         sortTable(c, ascending);
         return true;
      }
   return false;
}


void MoPanel::sortTable(int col, bool ascending)
{
   const int nrows = p_mogrid->GetNumberRows();
   const int ncols = p_mogrid->GetNumberCols();
   const bool haveTypes = p_mogrid->GetColLabelValue(0) == "Type";
   const int offset = haveTypes ? 1 : 0;
   const wxString heading = p_mogrid->GetColLabelValue(col);
   const bool numeric = heading == "MO" || heading == "E (Hartree)" ||
                        heading == "Occ #";

   // The orbital being shown, to select it again where it lands.
   const int mo = nrows > 0 && p_selectedRow >= 0 && p_selectedRow < nrows
      ? (int) getSelectedMo() : -1;
   const string type = mo >= 0 ? getSelectedType() : string();

   vector< vector<wxString> > cells(nrows, vector<wxString>(ncols));
   for (int r = 0; r < nrows; r++)
      for (int c = 0; c < ncols; c++)
         cells[r][c] = p_mogrid->GetCellValue(r, c);

   auto less = [&](const vector<wxString>& a, const vector<wxString>& b) {
      if (haveTypes && col != 0 && a[0] != b[0]) return a[0] < b[0];
      if (numeric) {
         double x = 0, y = 0;
         a[col].ToDouble(&x);
         b[col].ToDouble(&y);
         return ascending ? x < y : x > y;
      }
      const int cmp = a[col].Cmp(b[col]);
      return ascending ? cmp < 0 : cmp > 0;
   };
   std::stable_sort(cells.begin(), cells.end(), less);

   int again = -1;
   for (int r = 0; r < nrows; r++) {
      for (int c = 0; c < ncols; c++)
         p_mogrid->SetCellValue(r, c, cells[r][c]);
      long n = 0;
      if (mo >= 0 && cells[r][offset].ToLong(&n) && n == mo &&
          (!haveTypes || cells[r][0] == type))
         again = r;
   }
   p_sortCol = col;
   p_sortAscending = ascending;
   p_mogrid->SetSortingColumn(col, ascending);
   if (again >= 0) {
      p_selectedRow = again;
      placeCursor(again);
      p_mogrid->SelectRow(again);
   }
}


void MoPanel::OnGraphSelection(bool regular, int curve, int index)
{
   std::map<std::pair<int,int>,int>& rows =
      regular ? p_pointToRowReg : p_pointToRowSym;
   std::map<std::pair<int,int>,int>::iterator it =
      rows.find(std::make_pair(curve, index));
   if (it != rows.end()) {
      p_fromStep = false;
      selectMo(it->second);
      chooseMoFieldType();
      requestDraw();
   }
}

void MoPanel::updateSurface()
{
   WxVizToolFW& fw = getFW();
   SGContainer& sg = fw.getSceneGraph();
   IPropCalculation *expt = getCalculation();

   Command *cmd = new SurfDisplayTypeCmd("Surface Type", &sg, expt);
   cmd->getParameter("IsosurfStyle")->setString(
         SurfaceStyle::surfaceTypeName(SurfaceStyle::surfaceType()));
   cmd->getParameter("dots")->setInteger(SurfaceStyle::cloudDots());
   fw.execute(cmd);
}

void MoPanel::OnEndSliderMotion(wxScrollEvent& event)
{
   updateIsoValue();
   recheckGridFaces(static_cast<double>(p_slider->GetFloatValue()));
   event.Skip();
}

void MoPanel::OnSliderTextEnter(wxCommandEvent& event)
{
   updateIsoValue();
   recheckGridFaces(static_cast<double>(p_slider->GetFloatValue()));
   event.Skip();
}

/** Sides (bit 0..5: -x +x -y +y -z +z) where |field| on the grid's outer faces exceeds iso; faceMax gets the largest |field| per side. */
int MoPanel::gridFacesCut(double iso, double *faceMax) const
{
   if (faceMax) for (int k = 0; k < 6; k++) faceMax[k] = 0;
   SingleGrid *grid = const_cast<MoPanel*>(this)->getFW().getSceneGraph().getCurrentGrid();
   if (!grid || !grid->fieldData()) return 0;
   const int *d = grid->dimensions();
   const float *f = grid->fieldData();
   int cut = 0;
   for (int iz = 0; iz < d[2]; iz++) {
      for (int iy = 0; iy < d[1]; iy++) {
         for (int ix = 0; ix < d[0]; ix++) {
            if (ix > 0 && ix < d[0]-1 && iy > 0 && iy < d[1]-1 &&
                iz > 0 && iz < d[2]-1) {
               ix = d[0] - 2;        // the interior: jump to the +x face
               continue;
            }
            const double v = fabs(f[ix + (size_t)d[0] * (iy + (size_t)d[1] * iz)]);
            if (v <= iso) continue;
            const int side[6] = {ix == 0, ix == d[0]-1, iy == 0, iy == d[1]-1,
                                 iz == 0, iz == d[2]-1};
            for (int k = 0; k < 6; k++) {
               if (!side[k]) continue;
               cut |= 1 << k;
               if (faceMax) faceMax[k] = std::max(faceMax[k], v);
            }
         }
      }
   }
   return cut;
}


/**
 * The slider went below the isovalue the faces were checked at: the same
 * check on the grid held, and a recompute at the slider's value when cut.
 */
void MoPanel::recheckGridFaces(double isoLog)
{
   const double iso = pow(10.0, isoLog);
   if (p_drawnType.empty() || p_facesCheckedIso <= 0 ||
       iso >= p_facesCheckedIso * 0.9999)
      return;
   if (gridFacesCut(iso) == 0) {
      p_facesCheckedIso = iso;
      return;
   }
   p_keepIso = true;
   p_keepIsoLog = isoLog;
   wxCommandEvent ev(wxEVT_BUTTON, MoGUI::ID_BUTTON_MO_COMPUTE);
   //  Keep the growth so far: the compute resets it only on a fresh click.
   p_gridRound = 1;
   OnButtonMoComputeClick(ev);
   p_gridRound = 0;
   p_keepIso = false;
}


/**
 * A larger Save Image needs a finer surface than the on-screen grid, or the
 * lobes show facets.  The finer grid is for the render only: the on-screen
 * surface is computed again afterwards at the same isovalue and box.
 */
bool MoPanel::renderOnFineGrid(int factor, const std::function<bool()>& render)
{
   if (factor <= 1 || p_drawnType.empty() || p_surfaceMode || !p_isValid ||
       p_griddlg == 0)
      return render();
   int screen[3], fine[3];
   double box[6];
   requestedGrid(screen, box, 1);
   requestedGrid(fine, box, factor);
   if ((double)fine[0] * fine[1] * fine[2] <=
       (double)screen[0] * screen[1] * screen[2])
      return render();

   const double isoLog = p_shownIsoLog;
   const int savedRound = p_gridRound;
   const bool savedKeep = p_keepIso;
   const double savedKeepLog = p_keepIsoLog;
   wxCommandEvent ev(wxEVT_BUTTON, MoGUI::ID_BUTTON_MO_COMPUTE);
   p_keepIso = true;
   p_keepIsoLog = isoLog;
   p_gridRound = 1;          // keep the box the face check grew
   p_gridFactor = factor;
   OnButtonMoComputeClick(ev);
   fprintf(stderr, "MOPANEL: fine grid %dx%dx%d (screen %dx%dx%d) for the "
           "saved image\n", fine[0], fine[1], fine[2], screen[0], screen[1],
           screen[2]);
   p_gridFactor = 1;
   const bool ok = render();
   OnButtonMoComputeClick(ev);
   p_gridRound = savedRound;
   p_keepIso = savedKeep;
   p_keepIsoLog = savedKeepLog;
   return ok;
}


/** Move the isovalue slider as a drag does (scene command "moiso"). */
//  log10 of an orbital's starting isovalue on `grid` for the Start at
//  choice; `report` logs a box that holds too little of the orbital.
double MoPanel::orbitalStartIsoLog(SingleGrid *grid, bool report)
{
   const double s_fixed = 0.05;
   if (p_isoPresetIndex == 1 || !grid) return log10(s_fixed);
   double inBox = 0;
   const double iso90 = enclosingIsovalue(grid, 0.90, inBox);
   if (report && inBox > 0 && inBox < 0.95)
      fprintf(stderr, "MOPANEL: the grid box holds only %.0f %% of the "
              "orbital; the surface encloses 90 %% of that part\n",
              100.0 * inBox);
   return iso90 > 0 ? log10(iso90) : log10(s_fixed);
}


//  Trilinear value of `grid` at p (Angstrom); x runs fastest, as in
//  SingleGrid.  Outside the box the nearest face counts.
static double gridValueAt(SingleGrid *grid, const double p[3])
{
   const int *dim = grid->dimensions();
   const float *f = grid->fieldData();
   int i0[3];
   double t[3];
   for (int k = 0; k < 3; k++) {
      const double span = grid->corner()[k] - grid->origin()[k];
      double u = dim[k] > 1 && span != 0.0
                 ? (p[k] - grid->origin()[k]) / span * (dim[k] - 1) : 0.0;
      u = std::min(std::max(u, 0.0), double(std::max(0, dim[k] - 1)));
      i0[k] = std::min(int(u), std::max(0, dim[k] - 2));
      t[k] = dim[k] > 1 ? u - i0[k] : 0.0;
   }
   double v = 0.0;
   for (int c = 0; c < 8; c++) {
      double w = 1.0;
      int idx[3];
      for (int k = 0; k < 3; k++) {
         const int up = (c >> k) & 1;
         idx[k] = std::min(i0[k] + up, dim[k] - 1);
         w *= up ? t[k] : 1.0 - t[k];
      }
      if (w > 0.0)
         v += w * f[idx[0] + (size_t)dim[0] * (idx[1] + (size_t)dim[1] * idx[2])];
   }
   return v;
}


//  log10 of the density's starting isovalue, "Show the bonds" (#1559):
//  0.9 x the smallest density at the midpoints of the drawn bonds, so the
//  bonded atoms are joined.  From the orbitals when results.h5 has them
//  (the grid's interpolation is off by up to ~1 % there), else from the
//  grid; `fixedLog` without a bond (one atom, He2 apart).
double MoPanel::densityStartIsoLog(SingleGrid *grid, double fixedLog)
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   if (!frag || !grid || !grid->fieldData()) return fixedLog;
   std::unique_ptr<vector<TBond*> > bonds(frag->bonds());
   if (!bonds || bonds->empty()) return fixedLog;
   const bool exact = evaluatorFromResults() && p_evaluator &&
                      !p_evaluator->isDifference();
   double lowest = -1;
   for (TBond *b : *bonds) {
      const double *a = b->atom1()->coordinates(), *c = b->atom2()->coordinates();
      const double m[3] = {0.5 * (a[0] + c[0]), 0.5 * (a[1] + c[1]),
                           0.5 * (a[2] + c[2])};
      const double rho = exact ? p_evaluator->density(m[0], m[1], m[2])
                               : gridValueAt(grid, m);
      if (rho > 0 && (lowest < 0 || rho < lowest)) lowest = rho;
   }
   return lowest > 0 ? log10(0.9 * lowest) : fixedLog;
}


//  The next orbital starts at the chosen value, and the drawn one moves to
//  it now.
void MoPanel::onIsoPreset(wxCommandEvent& event)
{
   p_isoPresetIndex = std::max(0, event.GetSelection());
   if (p_drawnType != "MO" && p_drawnType != "Localised MO") return;
   SingleGrid *grid = getFW().getSceneGraph().getCurrentGrid();
   if (!grid || !grid->fieldData()) return;
   setIsoLog(orbitalStartIsoLog(grid, false));
}


bool MoPanel::chooseIsoPreset(const string& which)
{
   const int k = which == "90" ? 0 : which == "0.05" ? 1 : -1;
   if (k < 0 || !p_isoPreset) return false;
   p_isoPreset->SetSelection(k);
   wxCommandEvent ev(wxEVT_CHOICE, p_isoPreset->GetId());
   ev.SetInt(k);
   onIsoPreset(ev);
   return true;
}


void MoPanel::setIsoLog(double isoLog)
{
   p_slider->SetValue(isoLog);
   updateIsoValue(isoLog);
   recheckGridFaces(isoLog);
}


/**
 * Re-issue isovalue command based on slider value
 */
void MoPanel::updateIsoValue()
{
   double isovalue = static_cast<double>(p_slider->GetFloatValue());
   updateIsoValue(isovalue);
}

/**
 * Recompute the iso value with appropriate color and other settings.
 * NOTE: the transparency style doesn't seem to update until some
 * secondary tweak to the UI - not sure why.
 */
void MoPanel::updateIsoValue(double isovalue)
{
   p_shownIsoLog = isovalue;   // the slider rounds it
   WxVizToolFW& fw = getFW();
   SGContainer& sg = fw.getSceneGraph();
   IPropCalculation *expt = getCalculation();

   double posR, posG, posB, negR, negG, negB;
   getSurfaceColors(posR, posG, posB, negR, negG, negB);

   if (p_espBarSizer != 0 && p_espBar->IsShown()) refreshEspBar();

   Command *cmd = new IsoValueCmd("Iso Value", &sg, expt);
   cmd->getParameter("Value")->setDouble(isovalue);
   cmd->getParameter("transparency")->setDouble(getTransparency());
   cmd->getParameter("positiveRed")->setDouble(posR);
   cmd->getParameter("positiveGreen")->setDouble(posG);
   cmd->getParameter("positiveBlue")->setDouble(posB);
   cmd->getParameter("negativeRed")->setDouble(negR);
   cmd->getParameter("negativeGreen")->setDouble(negG);
   cmd->getParameter("negativeBlue")->setDouble(negB);
   fw.execute(cmd);
}


/**
 * Apparently users required the capability to override our limited
 * set of color choices via an env variable.
 * The Light/Dark is overridden
 */
void MoPanel::getSurfaceColors(double& posR, double& posG, double& posB, 
                               double& negR, double& negG, double& negB)
{
   //  The note names these colours, as the density difference map does.
   if (signedView(selectedFieldKey())) {
      posR = 0.0; posG = 0.35; posB = 0.9;
      negR = 0.9; negG = 0.15; negB = 0.1;
      return;
   }
   double cp[3], cn[3];
   if (SurfaceStyle::customColors(cp, cn)) {
      posR = cp[0]; posG = cp[1]; posB = cp[2];
      negR = cn[0]; negG = cn[1]; negB = cn[2];
      return;
   }
   int id;
   ewxConfig *config = ewxConfig::getConfig(INIFILE);
   config->Read("MO/Colors", &id, REDGREEN);
   if (id == REDGREEN) {
      posR = 1.0; posG = 0.0; posB = 0.0;
      negR = 0.0; negG = 1.0; negB = 0.0;

   } else if (id == REDBLUE) {
      posR = 1.0; posG = 0.0; posB = 0.0;
      negR = 0.0; negG = 0.2; negB = 1.0;

   } else if (id == BLUEYELLOW) {
      posR = 0.0; posG = 0.2; posB = 1.0;
      negR = 1.0; negG = 1.0; negB = 0.0;

   } else if (id == LIGHTDARK) {
      posR = 0.95; posG = 0.95; posB = 0.95;
      negR = 0.2; negG = 0.2; negB = 0.2;


      char* clrptr;
      // first check for 0.0 to 1.0 normalized values
      char* clrstr = getenv("ECCE_SURFACE_COLOR1");
      if (clrstr) {
         clrptr = strtok(clrstr, " ,:/");
         posR = strtod(clrptr, NULL);
         clrptr = strtok(NULL, " ,:/");
         posG = strtod(clrptr, NULL);
         clrptr = strtok(NULL, " ,:/");
         posB = strtod(clrptr, NULL);
         clrptr = strtok(NULL, " ,:/");
         negR = strtod(clrptr, NULL);
         clrptr = strtok(NULL, " ,:/");
         negG = strtod(clrptr, NULL);
         clrptr = strtok(NULL, " ,:/");
         negB = strtod(clrptr, NULL);
      }

      // then check for 0 to 255 8-bit/1-byte values
      clrstr = getenv("ECCE_SURFACE_COLOR255");
      if (clrstr) {
         clrptr = strtok(clrstr, " ,:/");
         int clrval = (int)strtol(clrptr, NULL, 10);
         posR = ((double)clrval)/255.0;
         clrptr = strtok(NULL, " ,:/");
         clrval = (int)strtol(clrptr, NULL, 10);
         posG = ((double)clrval)/255.0;
         clrptr = strtok(NULL, " ,:/");
         clrval = (int)strtol(clrptr, NULL, 10);
         posB = ((double)clrval)/255.0;
         clrptr = strtok(NULL, " ,:/");
         clrval = (int)strtol(clrptr, NULL, 10);
         negR = ((double)clrval)/255.0;
         clrptr = strtok(NULL, " ,:/");
         clrval = (int)strtol(clrptr, NULL, 10);
         negG = ((double)clrval)/255.0;
         clrptr = strtok(NULL, " ,:/");
         clrval = (int)strtol(clrptr, NULL, 10);
         negB = ((double)clrval)/255.0;
      }



   }


}

/** Picking an orbital means the user wants it drawn as an orbital, so a
    leftover ESP or density choice would only show the old kind of surface. */
void MoPanel::chooseMoFieldType()
{
   ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   if (typewin == 0) return;
   if (p_surfaceMode) setSurfaceMode(false);
   //  Both orbital sets count as orbitals; the localised one must survive.
   const int sel = typewin->GetSelection();
   const wxString cur = sel == wxNOT_FOUND ? wxString() : typewin->GetString(sel);
   if (cur == _("MO") || cur == "Localised MO") return;
   const int mo = typewin->FindString(p_localised ? wxString("Localised MO") : _("MO"));
   if (mo == wxNOT_FOUND) return;
   typewin->SetSelection(mo);
   wxCommandEvent changed(wxEVT_CHOICE);
   onFieldTypeChanged(changed);
}

/** Is one of the two potential-mapped field types selected? */
bool MoPanel::espFieldSelected()
{
   ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   if (typewin == 0 || typewin->GetSelection() == wxNOT_FOUND) return false;

   const string chosen = selectedFieldKey();
   return (chosen == ESP_FIELD_TYPE || chosen == ESP_CHARGES_FIELD_TYPE);
}

/////////////////////////////////////////////////////////////////////////////
// Description
//   Select an orbital by its ORBENG index and compute it.
//
//   The grid's first column after any Type column holds the orbital's
//   1-based number, which is what getSelectedMo() reads back and what
//   ComputeMoCmd wants.  Found by searching for it rather than by
//   arithmetic on the row: the table is filled in reverse, and with
//   beta orbitals it is filled twice.
/////////////////////////////////////////////////////////////////////////////
void MoPanel::setLocalised(bool localised)
{
   p_localised = localised;
   p_fromStep = false;
   rebuildTable();
   tellDiagrams(getCalculation(), localised, getOwner());
}


//  The table row of a canonical MO (index in ORBENG, spin 1: beta), or -1.
int MoPanel::canonicalRow(int orbengIndex, int spin)
{
   //  A panel nobody has opened has not read the basis or coefficients
   //  yet (initialization is lazy), so p_isValid is still false.
   ensureInitialized();
   if (!p_isValid || p_mogrid == 0) return -1;
   if (orbengIndex < 0) return -1;

   //  The diagram's levels are canonical MOs: a localised table would
   //  match a localised orbital of the same number instead.
   if (p_localised) {
      ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
      if (typewin) typewin->SetStringSelection(_("MO"));
      setLocalised(false);
   }

   const wxString col1 = p_mogrid->GetColLabelValue(0);
   const int offset = (col1 == "Type") ? 1 : 0;
   const long wanted = orbengIndex + 1;
   if (offset == 0 && spin) return -1;

   for (int row = 0; row < p_mogrid->GetNumberRows(); row++) {
      //  Only rows of the asked spin: the diagram is built from ORBENG (the
      //  alpha set); otherwise an unrestricted calculation would match the
      //  other spin's orbital of the same number wherever it falls.
      if (offset == 1 && p_mogrid->GetCellValue(row, 0) != (spin ? "beta" : "alpha")) continue;

      long number = 0;
      if (p_mogrid->GetCellValue(row, offset).ToLong(&number) &&
          number == wanted)
         return row;
   }
   return -1;
}


bool MoPanel::showOrbital(int orbengIndex, int spin)
{
   const int row = canonicalRow(orbengIndex, spin);
   if (row < 0) return false;
   //  This orbital replaces one still waiting to be drawn.
   cancelDraw();
   selectMo(row);
   chooseMoFieldType();

   //  Compute it, through the same path the Compute button uses, so
   //  there is one place that knows how to build a surface.
   wxCommandEvent unused;
   OnButtonMoComputeClick(unused);
   return true;
}


MoPanel::StepResult MoPanel::stepTo(int number, bool beta)
{
   //  Switching back to canonical orbitals would delete a surface or a
   //  table the user chose here, and may have waited for.
   if (p_surfaceMode) return STEP_SURFACE;
   if (p_localised) return STEP_LOCALISED;
   wxBusyCursor busy;
   //  Before the table is built: that computes the composition too.
   const bool before = p_fromStep;
   p_fromStep = true;
   const int row = canonicalRow(number - 1, beta ? 1 : 0);
   if (row < 0) {
      p_fromStep = before;
      return STEP_NO_ORBITAL;
   }
   selectMo(row);
   chooseMoFieldType();
   showCoeffs(false);
   requestDraw();
   return STEPPED;
}


void MoPanel::hideStepped()
{
   //  Opening the MOs panel later still draws the selected orbital.
   const bool undrawn = p_drawOnShow || drawBusy();
   if (hasFocus()) setFocus(false);
   cancelDraw();
   p_drawOnShow = undrawn;
   p_fromStep = false;
}


bool MoPanel::coreOrbital(int orbeng, string& label, int& atom)
{
   ensureInitialized();
   if (orbeng < 0 || !ensureAoBasis() || orbeng >= (int)p_aoRows[0].size())
      return false;
   MoAoBasis::Composition comp;
   if (!p_aoBasis->analyse(p_aoRows[0][orbeng], MoAoBasis::MULLIKEN, comp))
      return false;
   const vector<MoAoBasis::Share> named = namedTypes(comp.types, orbeng + 1, false);
   if (orbeng >= (int)p_coreInfo[0].size() || !p_coreInfo[0][orbeng].core)
      return false;
   const ShellLabel::Core& core = p_coreInfo[0][orbeng];
   int best = -1;
   for (size_t k = 0; k < comp.types.size(); k++)
      if (comp.types[k].l == core.l &&
          p_aoBasis->elements[comp.types[k].atom] == core.element &&
          (best < 0 || comp.types[k].share > comp.types[best].share))
         best = (int)k;
   if (best < 0) return false;
   atom = comp.types[best].atom;
   label = named[best].label;
   return true;
}


string MoPanel::compositionText(const vector<int>& orbengIndices)
{
   ensureInitialized();
   if (orbengIndices.empty()) return "";
   if (!ensureAoBasis())
      return string("Composition not available: ") + p_aoWhy + ".";

   const vector< vector<double> >& rows = p_aoRows[0];
   vector<MoAoBasis::Share> mean;
   string numbers;
   for (size_t k = 0; k < orbengIndices.size(); k++) {
      const int mo = orbengIndices[k] + 1;
      MoAoBasis::Composition comp;
      if (mo < 1 || mo > (int)rows.size() ||
          !p_aoBasis->analyse(rows[mo-1], MoAoBasis::MULLIKEN, comp))
         return "Composition not available for this orbital.";
      if (k == 0) mean = namedTypes(comp.types, mo, false);
      else for (size_t j = 0; j < mean.size() && j < comp.types.size(); j++)
         mean[j].share += comp.types[j].share;
      numbers += (k ? ", " : "") + std::to_string(mo);
   }
   for (size_t j = 0; j < mean.size(); j++)
      mean[j].share /= orbengIndices.size();

   //  A degenerate set is averaged: how it splits between its partners
   //  depends on how the code happened to rotate them.
   const string head = orbengIndices.size() == 1
      ? "MO " + numbers
      : "MOs " + numbers + " (degenerate set, mean over its orbitals)";
   return head + ", composition (" +
          MoAoBasis::methodName(MoAoBasis::MULLIKEN) + " population):\n" +
          shareList(mean);
}


double MoPanel::getTransparency()
{
   //  AN ESP MAP IS DRAWN OPAQUE.
   //
   //  receiveFocus() puts the viewer in SCREEN_DOOR transparency, which
   //  renders a half-transparent surface as a GL stipple -- every other
   //  pixel dropped.  For an MO lobe that is the right trade: it is
   //  cheap, needs no depth sorting, and you want to see the atoms
   //  through it.  For a potential map it destroys the thing you are
   //  trying to read: the colour is carried by the surface itself, and
   //  half of it is missing, so the map reads as a dark checkerboard
   //  over the background and screenshots of it come out inconsistent.
   //
   //  Every other viewer draws an ESP map opaque for the same reason --
   //  the surface IS the object, not a shell around one -- so the
   //  configured MO transparency does not apply to it.
   if (espFieldSelected()) return 0.0;

   //  An ELF surface is a shell around the atoms: always translucent.
   ewxChoice *tw = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   if (tw != 0 && tw->GetSelection() != wxNOT_FOUND &&
       string((const char*)tw->GetString(tw->GetSelection()).mb_str()) ==
          ELF_FIELD_TYPE)
      return 0.5;

   double ret = 0.0;
   int id;
   ewxConfig *config = ewxConfig::getConfig(INIFILE);
   config->Read("MO/Transparency", &id, SEMITRANSPARENT);
   if (id == SEMITRANSPARENT)  ret = 0.5;
   return SurfaceStyle::transparency(ret);
}

void MoPanel::receiveFocus()
{
   //
   //  *************   Hack *************
   // Here is where we hardwire the geometry step number to use
   // for MO calculation and display.  For NWChem, its the initial geometry.
   // Unfortunately the MO data does not tell us this.
   // losefocus restores to the base fragment
   //
   int step = -1;
   IPropCalculation *expt = getCalculation();
   ICalculation *escalc = dynamic_cast<ICalculation*>(expt);
   NULLPOINTEREXCEPTION(escalc,"Unable to downcast to ICalcualtion");
   if (expt) {
      const JCode *code = escalc->application();
      if (code && code->name() == "NWChem") {
            step = 0;
      }
   }
   selectFragStep(step);

   //  SCREEN_DOOR is the MO lobe's mode; see getTransparency().  A
   //  potential map is opaque, and sorted blending costs nothing when
   //  there is nothing transparent to sort.
   getFW().getViewer().setTransparencyType(
      espFieldSelected() ? SoGLRenderAction::SORTED_OBJECT_BLEND
                         : SoGLRenderAction::SCREEN_DOOR);
   getFW().getSceneGraph().getMORoot()->whichChild.setValue(SO_SWITCH_ALL);

   p_mogrid->MakeCellVisible(p_selectedRow,0);

   //  Chosen while the surface was hidden, or left half computed.
   if (p_drawOnShow) drawAtNewPoint();
}

void MoPanel::loseFocus()
{
   //  The result would take the viewer back; draw it when it is ours again.
   if (p_job) {
      cancelDraw();
      p_drawOnShow = true;
   }
   selectFragStep(-1);
   getFW().getViewer().setTransparencyType(SoGLRenderAction::DELAYED_ADD);
   getFW().getSceneGraph().getMORoot()->whichChild.setValue(SO_SWITCH_NONE);
}

/**
 * The colour range controls for a potential-mapped surface.
 *
 * Built here rather than in MoGUI because they belong only to the two
 * ESP field types, and MoGUI is shared.  Hidden until one of those is
 * chosen.
 */
//  Ids for the three controls, allocated here because they are built
//  here rather than in MoGUI.
static const wxWindowID ID_ESP_AUTO = wxNewId();
static const wxWindowID ID_ESP_MIN  = wxNewId();
static const wxWindowID ID_ESP_MAX  = wxNewId();


void MoPanel::buildEspRangeControls()
{
   //  ON THEIR OWN ROW, not appended to the slider's.
   //
   //  p_sliderSizer lives inside the horizontal row that already holds
   //  the field-type combo, the Compute button and the isovalue slider,
   //  and that row fills the panel's width -- three more controls on it
   //  simply fall off the right-hand edge, which is what the first
   //  version of this did: shown, laid out, and invisible.
   p_espSizer = new wxBoxSizer(wxHORIZONTAL);
   GetSizer()->Add(p_espSizer, 0, wxALIGN_LEFT|wxLEFT|wxBOTTOM, 5);

   p_espSizer->Add(new ewxStaticText(this, wxID_STATIC, _("ESP range:")),
                   0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 5);

   p_espAuto = new ewxCheckBox(this, ID_ESP_AUTO, _("Auto"));
   p_espAuto->SetValue(true);
   p_espAuto->SetToolTip("Scale the colours to the potential on the "
                         "surface being drawn");
   p_espSizer->Add(p_espAuto, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 8);

   p_espMin = new ewxTextCtrl(this, ID_ESP_MIN, _("-0.05"),
                              wxDefaultPosition, wxSize(70, -1),
                              wxTE_PROCESS_ENTER);
   p_espMin->SetToolTip("Most negative potential, Hartree/e (red)");
   p_espSizer->Add(p_espMin, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);

   p_espMax = new ewxTextCtrl(this, ID_ESP_MAX, _("0.05"),
                              wxDefaultPosition, wxSize(70, -1),
                              wxTE_PROCESS_ENTER);
   p_espMax->SetToolTip("Most positive potential, Hartree/e (blue)");
   p_espSizer->Add(p_espMax, 0, wxALIGN_CENTER_VERTICAL, 0);

   //  Only meaningful for a coloured surface.  Hiding the whole row
   //  rather than each control, so the row collapses instead of
   //  leaving a gap.
   GetSizer()->Show(p_espSizer, false, true);

   //  Bound dynamically on each control.  The static table does not
   //  reach this panel for controls with a pushed handler chain, which
   //  is what the ewx classes install -- the same reason #81's radio
   //  box never received its event.
   p_espAuto->Bind(wxEVT_CHECKBOX, &MoPanel::onEspRangeChanged, this);
   p_espMin->Bind(wxEVT_TEXT_ENTER, &MoPanel::onEspRangeChanged, this);
   p_espMax->Bind(wxEVT_TEXT_ENTER, &MoPanel::onEspRangeChanged, this);
   p_espMin->Bind(wxEVT_KILL_FOCUS, &MoPanel::onEspRangeFocusLost, this);
   p_espMax->Bind(wxEVT_KILL_FOCUS, &MoPanel::onEspRangeFocusLost, this);

   buildEspBar();
}


/**
 * The legend.  Built hidden, on a row of its own below the range controls
 * for the same width reason as them.  The colours are the ones the surface's
 * ramp holds (IsoSurfaceCmd::potentialRampColor), laid out left to right
 * from the most negative to the most positive potential.
 */
void MoPanel::buildEspBar()
{
   p_espBarSizer = new wxBoxSizer(wxVERTICAL);
   GetSizer()->Add(p_espBarSizer, 0, wxALIGN_LEFT|wxLEFT|wxBOTTOM, 5);

   wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
   p_espBarMin = new ewxStaticText(this, wxID_STATIC, "-0.0000");
   row->Add(p_espBarMin, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 4);

   vector<wxColour> colors;
   const int steps = 64;
   for (int i = 0; i < steps; i++) {
      double r, g, b;
      IsoSurfaceCmd::potentialRampColor(2.0*i/(steps - 1) - 1.0, r, g, b);
      colors.push_back(wxColour((unsigned char)(r*255.0 + 0.5),
                                (unsigned char)(g*255.0 + 0.5),
                                (unsigned char)(b*255.0 + 0.5)));
   }
   p_espBar = new WxColorSchemeButton(this, -1, wxDefaultPosition,
                                      wxSize(200, 18));
   p_espBar->addColors(colors);
   row->Add(p_espBar, 0, wxALIGN_CENTER_VERTICAL);

   p_espBarMax = new ewxStaticText(this, wxID_STATIC, "+0.0000");
   row->Add(p_espBarMax, 0, wxALIGN_CENTER_VERTICAL|wxLEFT, 4);
   p_espBarSizer->Add(row, 0, wxBOTTOM, 2);

   p_espBarInfo = new ewxStaticText(this, wxID_STATIC, "");
   p_espBarSizer->Add(p_espBarInfo, 0);

   GetSizer()->Show(p_espBarSizer, false, true);
}


void MoPanel::hideEspBar()
{
   if (p_espBarSizer == 0) return;
   GetSizer()->Show(p_espBarSizer, false, true);
   const bool changed = p_espBarShown;
   p_espBarShown = false;
   if (changed) reflow();
}


/**
 * Fill the legend from what is on screen: the grid's colour range is the
 * one the ramp was stretched over (IsoSurfaceCmd sets it, whether measured,
 * typed in or from ECCE_ESP_RANGE), the slider is the density isovalue.
 */
void MoPanel::refreshEspBar()
{
   if (p_espBarSizer == 0) return;
   SingleGrid *grid = getFW().getSceneGraph().getCurrentGrid();
   //  Follows the surface on screen, not the drop-down: choosing a type
   //  draws nothing until Compute.
   if (!p_isValid || grid == 0 || grid->colorFieldData() == 0 ||
       p_espDrawnType.empty()) {
      hideEspBar();
      return;
   }

   float lo = grid->colorFieldMin();
   float hi = grid->colorFieldMax();
   IsoSurfaceCmd::potentialRampRange(lo, hi);
   const double toKcal = EnergyUnitChoice::KCAL_PER_HARTREE;   // 1 Hartree/e in kcal/mol per e
   const double iso = pow(10.0, static_cast<double>(p_slider->GetFloatValue()));
   if (p_espDrawnType == NCI_FIELD_TYPE) { lo = NCI_COLOR_MIN; hi = NCI_COLOR_MAX; }

   p_espBarMin->SetLabel(wxString::Format("%+.4f", lo));
   p_espBarMax->SetLabel(wxString::Format("%+.4f", hi));
   const bool nciDrawn = p_espDrawnType == NCI_FIELD_TYPE;
   //  The bar's ramp follows the surface on screen, as its legend does.
   vector<wxColour> colors;
   for (int i = 0; i < 64; i++) {
      double r, g, b;
      if (nciDrawn) IsoSurfaceCmd::nciRampColor(2.0*i/63 - 1.0, r, g, b);
      else IsoSurfaceCmd::potentialRampColor(2.0*i/63 - 1.0, r, g, b);
      colors.push_back(wxColour((unsigned char)(r*255.0 + 0.5),
                                (unsigned char)(g*255.0 + 0.5),
                                (unsigned char)(b*255.0 + 0.5)));
   }
   p_espBar->setColors(colors);
   if (nciDrawn) {
      p_espBarInfo->SetLabel(wxString::Format(
         "blue: strong attraction (hydrogen bond, ionic or dative contact)   green: weak (van der Waals)   "
         "red: repulsive (steric)\n"
         "sign(lambda2) rho in a.u.; surface s = %.2f where rho < %.3f",
         fieldViewIsovalue(NCI_FIELD_TYPE), fieldViewCutoff()));
   } else {
      p_espBarInfo->SetLabel(wxString::Format(
         "red: negative (electron-rich)   blue: positive (electron-poor)\n"
         "a.u. (Hartree/e); %+.1f to %+.1f kcal/mol per e; surface %.4f e/bohr^3",
         lo*toKcal, hi*toKcal, iso));
   }
   GetSizer()->Show(p_espBarSizer, true, true);
   const bool changed = !p_espBarShown;
   p_espBarShown = true;
   if (changed) reflow();
   else GetSizer()->Layout();
}


void MoPanel::reflow()
{
   GetSizer()->Layout();
   CallAfter([this]() { ewxWindowUtils::applyChildRects(this); });
   //  Resizing the table drops its scroll position; the selected MO has to
   //  be brought back into view once it has its new size.
   p_scrollPending = true;
   CallAfter(&MoPanel::scrollToSelection);

   //  What the panel needs with the table at four rows (the grid's own
   //  minimum is more); the pane would otherwise give the table none.
   const int tableFloor = 100;
   const int all = GetSizer()->CalcMin().y;
   const int need = p_molSurface && p_molSurface->IsShown() ? all :
                    all - p_mogrid->GetMinSize().y + tableFloor;
   //  Shown-ness is read when the call runs: the first fill happens while
   //  the pane is still being put on screen.  Queued on the panel, not the
   //  Builder, so a panel destroyed first (a closed tab) drops the call.
   CallAfter([this, need]() {
      Builder *builder = PropertyPanel::builder();
      if (builder && IsShownOnScreen()) builder->propertyPaneRoom(this, need);
   });
}


bool MoPanel::selectFieldType(const string& name)
{
   ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   const bool orbital = name == "MO" || name == "Localised MO";
   if (orbital == p_surfaceMode) setSurfaceMode(!orbital);
   const int at = typewin->FindString(wxString::FromUTF8(fieldLabel(name).c_str()));
   if (at == wxNOT_FOUND) return false;
   typewin->SetSelection(at);
   wxCommandEvent ev(wxEVT_CHOICE, typewin->GetId());
   ev.SetEventObject(typewin);
   ev.SetInt(at);
   typewin->GetEventHandler()->ProcessEvent(ev);
   return true;
}


string MoPanel::espBarState() const
{
   if (p_espBarSizer == 0) return "espbar none\n";
   const bool shown = p_espBar->IsShownOnScreen();
   string out = string("espbar_shown ") + (shown ? "1" : "0") + "\n";
   out += string("composition_shown ") +
          (p_compBox != 0 && p_compBox->IsShownOnScreen() ? "1" : "0") + "\n";
   out += "table_height " +
          std::to_string(p_mogrid->GetGridWindow()->GetClientSize().y) + "\n";
   out += string("selected_visible ") +
          (p_selectedRow >= 0 && p_mogrid->IsVisible(p_selectedRow, 0, true)
           ? "1" : "0") + "\n";
   out += "espbar_min " + p_espBarMin->GetLabel().ToStdString() + "\n";
   out += "espbar_max " + p_espBarMax->GetLabel().ToStdString() + "\n";
   out += "espbar_colors " + std::to_string(p_espBar->getColors().size()) + "\n";
   wxString info = p_espBarInfo->GetLabel();
   info.Replace("\n", " | ");
   out += "espbar_info " + info.ToStdString() + "\n";
   return out;
}


/** Leaving a field applies it, as pressing Enter does. */
void MoPanel::onEspRangeFocusLost(wxFocusEvent& event)
{
   event.Skip();                       // the control still needs it
   if (!p_isValid) return;
   if (p_espAuto != 0 && p_espAuto->GetValue()) return;
   rebuildEspSurface();
}


/** Put the panel's range choice onto an IsoSurfaceCmd. */
void MoPanel::applyEspRange(Command *cmd)
{
   if (cmd == 0 || p_espAuto == 0) return;

   const bool automatic = p_espAuto->GetValue();
   cmd->getParameter("colorAuto")->setBoolean(automatic);
   if (automatic) return;

   double lo = -0.05, hi = 0.05;
   double parsed;
   if (((wxString)p_espMin->GetValue()).ToDouble(&parsed)) lo = parsed;
   if (((wxString)p_espMax->GetValue()).ToDouble(&parsed)) hi = parsed;

   //  A reversed or empty range would divide by zero in the colour
   //  lookup; fall back to automatic rather than to a broken surface.
   if (!(hi > lo)) {
      cmd->getParameter("colorAuto")->setBoolean(true);
      return;
   }
   cmd->getParameter("colorMin")->setDouble(lo);
   cmd->getParameter("colorMax")->setDouble(hi);
}


/** Redraw with the new range when either field or the box changes. */
void MoPanel::onEspRangeChanged(wxCommandEvent& WXUNUSED(event))
{
   //  The two text fields are only live when the box is clear, so the
   //  box's own click has to enable and disable them.
   const bool automatic = (p_espAuto != 0 && p_espAuto->GetValue());
   if (p_espMin != 0) p_espMin->Enable(!automatic);
   if (p_espMax != 0) p_espMax->Enable(!automatic);

   rebuildEspSurface();
}


/** Show the range controls only where they mean something. */
void MoPanel::showEspRangeControls(bool show)
{
   if (p_espSizer == 0) return;

   GetSizer()->Show(p_espSizer, show, true);

   const bool automatic = p_espAuto->GetValue();
   p_espMin->Enable(show && !automatic);
   p_espMax->Enable(show && !automatic);

   GetSizer()->Layout();
}


static const wxWindowID ID_FIELD_ISO = wxNewId();
static const wxWindowID ID_FIELD_CUT = wxNewId();

/** Isovalue (and, for NCI, density cut-off) boxes of the ELF, LOL and NCI views. */
void MoPanel::buildFieldViewControls()
{
   p_fieldSizer = new wxBoxSizer(wxHORIZONTAL);
   GetSizer()->Add(p_fieldSizer, 0, wxALIGN_LEFT|wxLEFT|wxBOTTOM, 5);

   p_fieldSizer->Add(new ewxStaticText(this, wxID_STATIC, _("Isovalue:")),
                     0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 5);
   p_fieldIso = new ewxTextCtrl(this, ID_FIELD_ISO, _("0.80"),
                                wxDefaultPosition, wxSize(60, -1),
                                wxTE_PROCESS_ENTER);
   p_fieldIso->SetToolTip(_("ELF and LOL: the value of the localisation "
         "function the surface is drawn at (0 to 1). NCI: the reduced "
         "density gradient s."));
   p_fieldSizer->Add(p_fieldIso, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 10);

   p_fieldCutLabel = new ewxStaticText(this, wxID_STATIC,
                                       _("Density cut-off (a.u.):"));
   p_fieldSizer->Add(p_fieldCutLabel, 0, wxALIGN_CENTER_VERTICAL|wxRIGHT, 5);
   p_fieldCut = new ewxTextCtrl(this, ID_FIELD_CUT, _("0.05"),
                                wxDefaultPosition, wxSize(60, -1),
                                wxTE_PROCESS_ENTER);
   p_fieldCut->SetToolTip(_("NCI: the surface is drawn only where the "
         "electron density is below this value, which leaves out the "
         "bonds and the cores."));
   p_fieldSizer->Add(p_fieldCut, 0, wxALIGN_CENTER_VERTICAL, 0);

   GetSizer()->Show(p_fieldSizer, false, true);
   for (ewxTextCtrl *t : { p_fieldIso, p_fieldCut }) {
      t->Bind(wxEVT_TEXT_ENTER, &MoPanel::onFieldViewChanged, this);
      t->Bind(wxEVT_KILL_FOCUS, &MoPanel::onFieldViewFocusLost, this);
   }
}

bool MoPanel::fieldViewSelected(bool *nci)
{
   if (nci) *nci = false;
   ewxChoice *typewin = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   if (typewin == 0 || typewin->GetSelection() == wxNOT_FOUND) return false;
   const string chosen = (const char*)typewin->GetString(
                                          typewin->GetSelection()).mb_str();
   if (nci) *nci = chosen == NCI_FIELD_TYPE;
   return chosen == ELF_FIELD_TYPE || chosen == LOL_FIELD_TYPE ||
          chosen == NCI_FIELD_TYPE;
}

double MoPanel::fieldViewIsovalue(const string& type) const
{
   const double dflt = type == ELF_FIELD_TYPE ? 0.8 : 0.5;
   double v;
   if (p_fieldIso == 0 || !((wxString)p_fieldIso->GetValue()).ToDouble(&v) ||
       !(v > 0.0))
      return dflt;
   return v;
}

double MoPanel::fieldViewCutoff() const
{
   double v;
   if (p_fieldCut == 0 || !((wxString)p_fieldCut->GetValue()).ToDouble(&v) ||
       !(v > 0.0))
      return NCI_RHO_CUTOFF;
   return v;
}

void MoPanel::showFieldViewControls(bool show, bool nci)
{
   if (p_fieldSizer == 0) return;
   GetSizer()->Show(p_fieldSizer, show, true);
   p_fieldCutLabel->Show(show && nci);
   p_fieldCut->Show(show && nci);
   //  The row's box replaces the log slider for these views.
   p_slider->GetParent()->Show(!show);
   if (show) {
      ewxChoice *tw = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
      const string chosen(tw->GetString(tw->GetSelection()).mb_str());
      p_fieldIso->ChangeValue(wxString::Format("%.2f",
                              chosen == ELF_FIELD_TYPE ? 0.8 : 0.5));
   }
   GetSizer()->Layout();
}

/** Apply the boxes: NCI rebuilds (the cut-off is in the surface), ELF/LOL move the level. */
void MoPanel::onFieldViewChanged(wxCommandEvent& WXUNUSED(event))
{
   if (!p_isValid || p_drawnType.empty() ||
       getFW().getSceneGraph().getCurrentGrid() == 0) return;
   const double iso = fieldViewIsovalue(p_drawnType);
   p_slider->SetValue(log10(iso));
   if (p_drawnType == NCI_FIELD_TYPE) rebuildEspSurface();
   else updateIsoValue(log10(iso));
}

void MoPanel::onFieldViewFocusLost(wxFocusEvent& event)
{
   event.Skip();
   wxCommandEvent ev;
   onFieldViewChanged(ev);
}


/** The table or a plot as chosen in the toolbar, or the spin density view. */
wxWindow *MoPanel::shownGraph() const
{
   if (p_plotReg && p_plotReg->IsShown()) return p_plotReg;
   if (p_plotSym && p_plotSym->IsShown()) return p_plotSym;
   return 0;
}


void MoPanel::showMainView()
{
   ewxConfig *config = ewxConfig::getConfig(INIFILE);
   int which;
   config->Read("MO/Which", &which, TABLE);
   const bool orbitals = !p_spinShown && !p_surfaceMode;
   p_mogrid->Show(orbitals && which == TABLE);
   p_plotReg->Show(orbitals && which == PLOT);
   p_plotSym->Show(orbitals && which == PLOTSYM);
   p_spinView->Show(p_spinShown);
   p_mogrid->GetContainingSizer()->Layout();
   CallAfter([this]() { ewxWindowUtils::applyChildRects(this); });
   //  A graph needs more height than the table's three rows; the
   //  Properties list above gives it up.
   if (IsShownOnScreen())
      if (auto *builder = PropertyPanel::builder())
         builder->openPanelChanged();
}


/**
 * What the spin density is made of: the singly occupied orbitals and the
 * Mulliken spin population on each atom, the latter worked out from the
 * orbital coefficients because no code writes it for every run.
 */
MoPanel::SpinData MoPanel::spinDensityData()
{
   IPropCalculation *expt = getCalculation();
   PropVector *energy[2] = { (PropVector*) expt->getProperty("ORBENG"),
                             (PropVector*) expt->getProperty("ORBENGBETA") };
   PropVector *occ[2] = { (PropVector*) expt->getProperty("ORBOCC"),
                          (PropVector*) expt->getProperty("ORBOCCBETA") };
   SpinData data;
   if (!energy[0] || !occ[0]) {
      data.message = _("The orbital energies or occupations are missing, so "
                       "the spin density cannot be described.").ToStdString();
      return data;
   }
   const bool unrestricted = occ[1] != 0;

   //  net[s][i]: spin-up minus spin-down electrons in orbital i of set s.
   vector<double> net[2];
   for (int set = 0; set < (unrestricted ? 2 : 1); set++) {
      const vector<double>& o = occ[set]->values();
      net[set].resize(o.size());
      for (size_t i = 0; i < o.size(); i++) {
         if (unrestricted)
            net[set][i] = (set ? -1.0 : 1.0) * o[i];
         else
            net[set][i] = std::min(o[i], 1.0) - std::max(o[i] - 1.0, 0.0);
      }
   }

   const bool haveBasis = ensureAoBasis();
   for (int set = 0; set < (unrestricted ? 2 : 1); set++) {
      const vector<double>& en = (energy[set] ? energy[set] : energy[0])->values();
      for (size_t i = 0; i < net[set].size(); i++) {
         if (fabs(net[set][i]) < 1e-6) continue;
         // A beta orbital is singly occupied only where the alpha one is not.
         if (unrestricted && set == 1 && i < net[0].size() && net[0][i] != 0.0)
            continue;
         if (unrestricted && set == 0 && i < net[1].size() && net[1][i] != 0.0)
            continue;
         //  The composition is only worth its cost for the orbitals listed.
         MoAoBasis::Composition comp;
         string main, full;
         if (haveBasis && i < p_aoRows[set].size() &&
             p_aoBasis->analyse(p_aoRows[set][i], MoAoBasis::MULLIKEN, comp)) {
            vector<SpinTables::Part> parts;
            for (size_t a = 0; a < comp.atoms.size(); a++)
               parts.push_back({ comp.atoms[a].label, comp.atoms[a].share });
            main = SpinTables::compositionText(parts);
            full = SpinTables::fullCompositionText(parts);
         }
         data.somos.push_back({ (int)(i + 1), set == 1,
                                i < en.size() ? en[i] : 0.0, main, full });
      }
   }

   //  Atomic spin populations from the whole spin density in one pass.
   vector<double> spinPop;
   vector<string> atomName;
   bool havePop = false;
   if (haveBasis) {
      vector<MoAoBasis::SpinSet> sets(2);
      for (int set = 0; set < (unrestricted ? 2 : 1); set++) {
         sets[set].rows = &p_aoRows[set];
         sets[set].net = net[set];
         for (size_t i = 0; i < sets[set].net.size(); i++)
            if (fabs(sets[set].net[i]) < 1e-6) sets[set].net[i] = 0.0;
      }
      havePop = p_aoBasis->spinPopulations(sets, spinPop);
      for (size_t a = 0; a < p_aoBasis->elements.size(); a++)
         atomName.push_back(p_aoBasis->elements[a] + std::to_string(a + 1));
   }

   data.haveBasis = haveBasis;
   if (havePop) {
      data.populations = SpinTables::populations(atomName, spinPop);
      data.atomElement = p_aoBasis->elements;
      data.atomSpin = spinPop;
   } else {
      data.haveBasis = false;
      data.why = haveBasis ? "the orbital coefficients do not match the basis"
                           : p_aoWhy;
   }
   return data;
}


/** Fills the spin density view's note and tables from spinDensityData(). */
void MoPanel::fillSpinView()
{
   const SpinData data = spinDensityData();
   wxString note = wxString::FromUTF8(data.message.c_str());
   if (data.message.empty())
      note = data.somos.empty()
         ? _("The spin density is made of the singly occupied orbitals "
             "(SOMOs). This wavefunction has no singly occupied orbitals.")
         : _("The spin density is made of the singly occupied orbitals "
             "(SOMOs).");
   p_spinNote->SetLabel(note);

   auto reset = [](wxGrid *g, const char *const *heads, int n, int rows) {
      if (g->GetNumberRows()) g->DeleteRows(0, g->GetNumberRows());
      if (g->GetNumberCols()) g->DeleteCols(0, g->GetNumberCols());
      g->AppendCols(n);
      g->AppendRows(rows);
      for (int i = 0; i < n; i++) g->SetColLabelValue(i, heads[i]);
   };
   static const char *const somoHeads[] = { "MO", "Spin", "E (Hartree)",
                                            "Main atoms" };
   static const char *const popHeads[] = { "Atom", "Spin population (e)",
                                           "Share (%)" };
   const bool somoTable = data.message.empty() && !data.somos.empty();
   p_spinSomoFull.clear();
   reset(p_spinSomo, somoHeads, 4, somoTable ? (int)data.somos.size() : 0);
   for (size_t r = 0; somoTable && r < data.somos.size(); r++) {
      const SpinData::Somo& s = data.somos[r];
      p_spinSomo->SetCellValue(r, 0, wxString::Format("%d", s.mo));
      p_spinSomo->SetCellValue(r, 1, s.beta ? "beta" : "alpha");
      p_spinSomo->SetCellValue(r, 2, wxString::Format("%.6f", s.energy));
      p_spinSomo->SetCellValue(r, 3, wxString::FromUTF8(s.main.c_str()));
      p_spinSomo->SetCellRenderer(r, 3, new wxGridCellAutoWrapStringRenderer);
      p_spinSomoFull.push_back(s.full);
      for (int c = 0; c < 3; c++)
         p_spinSomo->SetCellAlignment(r, c, wxALIGN_RIGHT, wxALIGN_CENTRE);
      //  The wrapped column makes the row taller; keep every cell centred.
      p_spinSomo->SetCellAlignment(r, 3, wxALIGN_LEFT, wxALIGN_CENTRE);
   }

   const bool popTable = data.message.empty() && data.haveBasis;
   if (!data.message.empty())
      p_spinPopHead->SetLabel(wxEmptyString);
   else if (popTable)
      p_spinPopHead->SetLabel(_("Mulliken atomic spin populations (electrons, "
                                "from the orbital coefficients)"));
   else
      p_spinPopHead->SetLabel(_("Atomic spin populations are not available "
            "for this calculation") +
            (data.why.empty() ? wxString("")
               : ": " + wxString::FromUTF8(data.why.c_str())) + ".");
   reset(p_spinPop, popHeads, 3, popTable ? (int)data.populations.size() : 0);
   for (size_t r = 0; popTable && r < data.populations.size(); r++) {
      const SpinTables::Population& p = data.populations[r];
      p_spinPop->SetCellValue(r, 0, wxString::FromUTF8(p.atom.c_str()));
      p_spinPop->SetCellValue(r, 1, wxString::Format("%.3f", p.spin));
      p_spinPop->SetCellValue(r, 2, wxString::Format("%.1f", p.share));
      p_spinPop->SetCellAlignment(r, 0, wxALIGN_LEFT, wxALIGN_CENTRE);
      for (int c = 1; c < 3; c++)
         p_spinPop->SetCellAlignment(r, c, wxALIGN_RIGHT, wxALIGN_CENTRE);
   }
   //  The largest atom and the sum per element answer "where is the spin".
   vector<string> names;
   for (size_t a = 0; a < data.atomElement.size(); a++)
      names.push_back(data.atomElement[a] + std::to_string(a + 1));
   if (popTable && !data.atomSpin.empty()) {
      const SpinTables::Population big =
         SpinTables::largest(names, data.atomSpin);
      p_spinLargest->SetLabel(wxString::Format("largest spin: %s %.2f (Mulliken)",
         wxString::FromUTF8(big.atom.c_str()), big.spin));
      p_spinElemHead->SetLabel(_("Summed spin per element (electrons)"));
      const vector<std::pair<string, double> > sums =
         SpinTables::byElement(data.atomElement, data.atomSpin);
      static const char *const elemHeads[] = { "Element", "Spin (e)" };
      reset(p_spinElem, elemHeads, 2, (int)sums.size());
      for (size_t r = 0; r < sums.size(); r++) {
         p_spinElem->SetCellValue(r, 0, wxString::FromUTF8(sums[r].first.c_str()));
         p_spinElem->SetCellValue(r, 1, wxString::Format("%.3f", sums[r].second));
         p_spinElem->SetCellAlignment(r, 0, wxALIGN_LEFT, wxALIGN_CENTRE);
         p_spinElem->SetCellAlignment(r, 1, wxALIGN_RIGHT, wxALIGN_CENTRE);
      }
   } else {
      p_spinLargest->SetLabel(wxEmptyString);
      p_spinElemHead->SetLabel(wxEmptyString);
      reset(p_spinElem, popHeads, 2, 0);
   }
   p_spinSomo->Show(somoTable);
   p_spinPop->Show(popTable);
   p_spinElem->Show(popTable);
   //  Always listed; greyed out when there are no per-atom spins to draw.
   p_spinPaint->Show(true);
   p_spinPaint->Enable(popTable);
   p_spinBar->Show(popTable);
   p_spinLegend->Show(popTable);
   if (p_spinPainted) paintSpin(true);
   layoutSpinView();
}


/**
 * Wraps the texts to the view's width, sizes each table to its rows (the
 * view scrolls, the tables do not) and gives the last column the rest of
 * the width.
 */
void MoPanel::layoutSpinView()
{
   if (!p_spinView || !p_spinSomo) return;
   const int width = std::max(100, p_spinView->GetClientSize().x - 10);
   for (wxStaticText *t : { p_spinNote, p_spinPopHead, p_spinLargest,
                            p_spinElemHead }) {
      wxString label = t->GetLabel();
      label.Replace("\n", " ");
      t->SetLabel(label);
      t->Wrap(width - 10);
   }
   for (wxGrid *g : { p_spinSomo, p_spinPop, p_spinElem }) {
      if (!g->IsShown() || g->GetNumberCols() == 0) continue;
      g->AutoSize();
      g->SetColLabelSize(g->GetTextExtent("Ey").y + 10);
      int used = 0;
      const int last = g->GetNumberCols() - 1;
      for (int c = 0; c < last; c++) {
         g->SetColSize(c, g->GetColSize(c) + 12);   // AutoSize clips right-aligned text
         used += g->GetColSize(c);
      }
      //  Exactly the rest: a wider last column pushes its text past the grid.
      g->SetColSize(last, std::max(60, width - 2 - used));
      if (g == p_spinSomo) g->AutoSizeRows();   // wrapped text grows its row
      int h = g->GetColLabelSize() + 4;
      for (int r = 0; r < g->GetNumberRows(); r++) h += g->GetRowSize(r);
      g->SetMinSize(wxSize(width, h));
   }
   p_spinView->GetSizer()->Layout();
   p_spinView->FitInside();
}


/**
 * Remove the drawn surface.  clearGrids() only empties the grid cache; the
 * isosurface nodes stay in the scene until clearGridScene() removes them.
 */
void MoPanel::dropDrawnSurface()
{
   SGContainer& sg = getFW().getSceneGraph();
   sg.clearGrids();
   sg.clearGridScene();
   p_drawnType.clear();
   p_espDrawnType.clear();
   p_shownOrbital.clear();
   hideEspBar();
}

/** The drawn grid's range, and the integral of its square over the box. */
static string gridNumbers(SingleGrid *grid)
{
   if (!grid || !grid->fieldData() || grid->gridSize() < 8) return string();
   const double bohr = 0.529177;   // the box is in Angstrom
   double volume = 1.0, sum = 0.0;
   for (int k = 0; k < 3; k++)
      volume *= (grid->corner()[k] - grid->origin()[k]) / bohr /
                (grid->dimensions()[k] - 1);
   const float *f = grid->fieldData();
   for (int i = 0; i < grid->gridSize(); i++) sum += double(f[i]) * f[i];
   return "grid_min " + std::to_string(grid->fieldMin()) + "\n"
          "grid_max " + std::to_string(grid->fieldMax()) + "\n"
          "grid_norm " + std::to_string(sum * volume) + "\n";
}

/** Scene-script report: the surface kind the panel holds as drawn, and the nodes in the scene. */
string MoPanel::surfaceState() const
{
   SoSwitch *iso = (SoSwitch*)(getFW().getSceneGraph().getMORoot()->getChild(0));
   int plus = 0, minus = 0;
   SoNode *cloud = DotCloudNode::find(iso);
   if (cloud) DotCloudNode::counts(cloud, plus, minus);
   const bool cloudShown = cloud && iso->whichChild.getValue() == iso->findChild(cloud);
   return "surface_nodes " + std::to_string(iso->getNumChildren()) + "\n" +
          "cloud_shown " + std::to_string(cloudShown) + "\n"
          "cloud_positive " + std::to_string(plus) + "\n"
          "cloud_negative " + std::to_string(minus) + "\n"
          "surface_type " + p_drawnType + "\n"
          "surface_visible " + std::to_string(hasFocus()) + "\n"
          "orbital " + p_shownOrbital + "\n"
          "selected " + orbitalKey() + "\n"
          "draws " + std::to_string(p_drawCount) + "\n"
          "background " + std::to_string(p_backgroundCount) + "\n"
          "compute_button " + std::to_string(
             FindWindow(ID_BUTTON_MO_COMPUTE)->IsShown()) + "\n"
          "toggle " + (viewerToggle() ? viewerToggle()->GetLabel().ToStdString()
                                      : string()) + "\n"
          "progress " + std::to_string(drawProgressShown()) + "\n" +
          gridNumbers(getFW().getSceneGraph().getCurrentGrid());
}

static void hideShown(wxSizer *sizer, const std::vector<wxWindow*>& keep,
                      std::vector<wxWindow*>& hidden)
{
   for (wxSizerItem *item : sizer->GetChildren()) {
      if (item->GetSizer()) hideShown(item->GetSizer(), keep, hidden);
      wxWindow *w = item->GetWindow();
      if (w && w->IsShown() && std::find(keep.begin(), keep.end(), w) == keep.end()) {
         w->Hide();
         hidden.push_back(w);
      }
   }
}

bool MoPanel::chooseField(const string& key)
{
   auto *choice = (ewxChoice*)FindWindow(ID_CHOICE_MO_TYPE);
   if (!choice) return false;
   for (unsigned i = 0; i < choice->GetCount(); i++) {
      if (fieldKey(choice->GetString(i).ToStdString()) != key) continue;
      choice->SetSelection(i);
      wxCommandEvent ev(wxEVT_CHOICE, choice->GetId());
      ev.SetEventObject(choice);
      ev.SetInt(i);
      onFieldTypeChanged(ev);
      return true;
   }
   return false;
}

void MoPanel::reserveComputeRoom(bool keep)
{
   wxWindow *compute = FindWindow(ID_BUTTON_MO_COMPUTE);
   wxSizerItem *item = compute ? GetSizer()->GetItem(compute, true) : 0;
   if (!item) return;
   item->SetFlag(keep ? item->GetFlag() | wxRESERVE_SPACE_EVEN_IF_HIDDEN
                      : item->GetFlag() & ~wxRESERVE_SPACE_EVEN_IF_HIDDEN);
}

void MoPanel::showGeometricSurface(bool on)
{
   if (on) {
      if (!p_molSurface) {
         p_molSurface = new MolSurfaceView(this);
         GetSizer()->Add(p_molSurface, 0, wxEXPAND);
      }
      hideShown(GetSizer(), {FindWindow(ID_CHOICE_MO_TYPE), p_fieldNote, p_molSurface},
                p_hiddenForMolSurface);
      //  The surface choice keeps its width when Compute goes.
      reserveComputeRoom(true);
      p_molSurface->Show();
      if (IsShownOnScreen()) p_molSurface->show(selectedFieldKey());
   } else if (p_molSurface && p_molSurface->IsShown()) {
      p_molSurface->hide();
      p_molSurface->Hide();
      for (wxWindow *w : p_hiddenForMolSurface) w->Show();
      p_hiddenForMolSurface.clear();
      reserveComputeRoom(false);
   }
   reflow();
}

void MoPanel::openedByUser()
{
   if (p_molSurface && p_molSurface->IsShown()) p_molSurface->show(selectedFieldKey());
}

void MoPanel::closedByUser()
{
   if (p_molSurface) p_molSurface->hide();
}

/** The field-type combo decides whether a range is meaningful. */
void MoPanel::onFieldTypeChanged(wxCommandEvent& event)
{
   event.Skip();

   showGeometricSurface(false);
   const bool esp = espFieldSelected();
   bool nciSel = false;
   const bool fieldView = fieldViewSelected(&nciSel);
   showEspRangeControls(esp);
   showFieldViewControls(fieldView, nciSel);
   {
      const string key = selectedFieldKey();
      const bool orbital = key == "MO" || key == "Localised MO";
      if (p_isoPreset && orbital != p_isoPreset->IsShown()) {
         p_isoPreset->GetContainingSizer()->ShowItems(orbital);
         p_isoPreset->GetParent()->InvalidateBestSize();
         p_isoPreset->GetParent()->Layout();
         Layout();
      }
   }
   updateFieldNote();
   if (IsShownOnScreen())
      if (auto *builder = PropertyPanel::builder())
         builder->syncIndexSelection(this);

   {
      const string chosen = selectedFieldKey();
      const bool spin = chosen == "Spin Density";
      if (spin != p_spinShown) {
         if (!spin) paintSpin(false);
         p_spinShown = spin;
         if (spin) fillSpinView();
         showMainView();
      }
      //  A surface of another kind would otherwise stay drawn under the new
      //  kind's controls until it is computed.
      const bool replace = !p_drawnType.empty() && !chosen.empty() &&
                           chosen != p_drawnType;
      //  Nothing is drawn yet while the first orbital is being computed.
      const bool wanted = replace || p_job || p_drawPending;
      if (replace) dropDrawnSurface();
      if ((chosen == "MO" || chosen == "Localised MO") &&
          p_localised != (chosen == "Localised MO"))
         setLocalised(chosen == "Localised MO");
      if (wanted && !p_surfaceMode) requestDraw();
      if (MolSurfaceView::isKind(chosen)) showGeometricSurface(true);
   }


   //  The mode has to follow the choice, not only the panel's focus --
   //  switching type with the panel already focused would otherwise
   //  leave an opaque map being drawn under SCREEN_DOOR, or the
   //  reverse.
   getFW().getViewer().setTransparencyType(
      esp || nciSel ? SoGLRenderAction::SORTED_OBJECT_BLEND
          : SoGLRenderAction::SCREEN_DOOR);
}


/**
 * Redraw the current surface with the panel's colour range.
 *
 * NOT updateIsoValue(): ChemIso only regenerates when one of the
 * handful of fields it remembers has changed, and the colour ramp's
 * minValue/maxValue are not among them -- so a range change alone would
 * set the ramp and then never rebuild the per-vertex colours from it.
 * Re-running IsoSurfaceCmd rebuilds the scene outright, which costs a
 * marching-cubes pass over a grid that is already computed (fast; the
 * expensive part was the potential) and cannot go stale.
 */
void MoPanel::rebuildEspSurface()
{
   if (!p_isValid) return;

   WxVizToolFW& fw = getFW();
   SGContainer& sg = fw.getSceneGraph();
   if (sg.getCurrentGrid() == 0) return;

   IPropCalculation *expt = getCalculation();

   double posR, posG, posB, negR, negG, negB;
   getSurfaceColors(posR, posG, posB, negR, negG, negB);

   Command *cmd = new IsoSurfaceCmd("Iso Surface", &sg, expt);
   applyEspRange(cmd);
   cmd->getParameter("isovalue")->setDouble(
         pow(10.0, static_cast<double>(p_slider->GetFloatValue())));
   cmd->getParameter("rhoCutoff")->setDouble(fieldViewCutoff());
   cmd->getParameter("transparency")->setDouble(getTransparency());
   cmd->getParameter("positiveRed")->setDouble(posR);
   cmd->getParameter("positiveGreen")->setDouble(posG);
   cmd->getParameter("positiveBlue")->setDouble(posB);
   cmd->getParameter("negativeRed")->setDouble(negR);
   cmd->getParameter("negativeGreen")->setDouble(negG);
   cmd->getParameter("negativeBlue")->setDouble(negB);
   fw.execute(cmd);

   updateSurface();
   updateIsoValue();
   refreshEspBar();
}

void MoPanel::orbitalPointChanged()
{
   //  A panel nobody has opened yet reads the point when first shown; the
   //  grids drawn belong to the old point's orbitals.
   //  An ORCA IRC panel opened at a point without orbitals is empty, and
   //  must fill when the TS point is selected.
   IPropCalculation *calc = getCalculation();
   const bool sparse = calc && calc->orbitalsAtSomePointsOnly();
   //  Not told by the rows: the unfilled grid has five blank ones.
   if (needsInitialization()) return;
   if (p_mogrid == 0 || (p_mogrid->GetNumberRows() == 0 && !sparse)) return;
   //  The same orbital at the new point; a point without orbitals in
   //  between does not lose it.
   if (p_localised) {
      p_keepMo = 0;
   } else if (p_selectedRow >= 0 && p_selectedRow < p_mogrid->GetNumberRows()) {
      p_keepMo = getSelectedMo();
      p_keepBeta = getSelectedType() == "beta";
   }
   //  Drawn or asked for, so wanted here too; a localised one has no
   //  counterpart at the other points.
   const bool wanted = !p_localised && !p_surfaceMode &&
                       (p_drawnType == "MO" || drawBusy() || p_drawOnShow);
   p_keepRow = true;
   initialize(true);
   p_keepRow = false;
   //  Whatever kind it is, a surface left would be the old point's.
   dropDrawnSurface();
   p_drawOnShow = wanted;
}


/**
 * Colours each atom by its Mulliken spin, as the Displacement panel colours
 * by displacement: the colours as they were are kept and put back on off.
 */
void MoPanel::paintSpin(bool on)
{
   if (p_spinPaint) p_spinPaint->SetValue(on);
   ChemColor *colors = getFW().getSceneGraph().getColorNode();
   if (!colors) return;
   if (!on) {
      if (!p_spinPainted) return;
      for (size_t i = 0; i*3 < p_spinSaved.size(); i++)
         colors->atomColor.set1Value((int)i, p_spinSaved[3*i],
                                     p_spinSaved[3*i+1], p_spinSaved[3*i+2]);
      colors->atomColorBinding.setValue(p_spinSavedBinding);
      p_spinPainted = false;
      if (p_spinLegend) p_spinLegend->SetLabel(wxEmptyString);
      getFW().getViewer().refreshRenderArea();
      return;
   }
   const SpinData data = spinDensityData();
   const int n = getFW().getSceneGraph().getFragment()->numAtoms();
   if (data.atomSpin.empty() || (int)data.atomSpin.size() != n) return;
   if (!p_spinPainted) {
      p_spinSaved.clear();
      for (int i = 0; i < colors->atomColor.getNum(); i++)
         for (int k = 0; k < 3; k++) p_spinSaved.push_back(colors->atomColor[i][k]);
      p_spinSavedBinding = colors->atomColorBinding.getValue();
   }
   double top = 0;
   for (double v : data.atomSpin) top = std::max(top, fabs(v));
   for (int i = 0; i < n; i++) {
      float rgb[3];
      SpinTables::colour(data.atomSpin[i], top, rgb);
      colors->atomColor.set1Value(i, rgb[0], rgb[1], rgb[2]);
   }
   colors->atomColorBinding.setValue(ChemColor::ATOM_PER_ATOM);
   p_spinPainted = true;
   if (p_spinLegend)
      p_spinLegend->SetLabel(wxString::Format("%.2f to +%.2f e", -top, top));
   getFW().getViewer().refreshRenderArea();
}


vector<string> MoPanel::atomColourRows() const
{
   vector<string> rows;
   ChemColor *colors = const_cast<MoPanel*>(this)->getFW().getSceneGraph()
                          .getColorNode();
   if (!colors) return rows;
   const int n = const_cast<MoPanel*>(this)->getFW().getSceneGraph()
                    .getFragment()->numAtoms();
   for (int i = 0; i < n && i < colors->atomColor.getNum(); i++)
      rows.push_back(string(wxString::Format("%d %.3f %.3f %.3f",
         (int)colors->atomColorBinding.getValue(), colors->atomColor[i][0],
         colors->atomColor[i][1], colors->atomColor[i][2]).utf8_str()));
   return rows;
}
