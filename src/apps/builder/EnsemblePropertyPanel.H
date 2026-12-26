#ifndef ENSEMBLEPROPERTYPANEL_H_
#define ENSEMBLEPROPERTYPANEL_H_

#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <utility>
#include <wx/bitmap.h>
#include <wx/timer.h>
#include "dock/DockSplit.H"
#include "util/EnergyUnitChoice.H"
#include "inv/SbLinear.H"
#include "dock/ResidueContacts.H"

#include "GeomTracePropertyPanel.H"

class wxStaticText;
class wxButton;
class wxListEvent;
class wxImageList;
class SoSeparator;
class Fragment;

// The members of a conformer, protonation-site, tautomer, cluster or pose
// ensemble ranked by energy: table, population, energy-against-rank plot.
// One panel class, five Properties entries (PropertyPanelDescriptor.xml);
// the entry's name is the run type's noun and isRelevant() lets only the
// matching one through.
class EnsemblePropertyPanel : public GeomTracePropertyPanel
{
  DECLARE_DYNAMIC_CLASS(EnsemblePropertyPanel)
  DECLARE_EVENT_TABLE()

  public:
    EnsemblePropertyPanel();
    EnsemblePropertyPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="EnsemblePropertyPanel");
    virtual ~EnsemblePropertyPanel();

    virtual bool isRelevant(IPropCalculation *propCalc) const;
    virtual wxWindow * GetTearableContent();
    virtual void refresh();
    virtual void saveSettings() {}
    virtual void restoreSettings() {}

    // The Properties entry name the calculation's ensemble belongs under.
    static std::string kindOf(IPropCalculation *calc);
    static std::string kindFor(const std::string& runtype, bool scored);
    // A run type that is meant to produce an ensemble (its panel is then
    // kept, with the reason, while empty).
    static bool producesEnsemble(IPropCalculation *calc);
    // Why there are no members ("" when there are), and "members=<n> reason=<text>".
    std::string emptyReason() const;
    std::string statusInfo() const;

    // "rank | dE | population % | pattern" per row, in the order shown.
    std::vector<std::string> tableRows() const;
    // Show member `rank` (1 = lowest) in the table, plot and 3-D view.
    bool selectRank(int rank);
    bool selectRanks(const std::vector<int>& ranks);
    // Selection order, with heavy-atom RMSD in Angstrom and HTML colour.
    std::vector<std::string> superpositionRows() const;
    bool superpositionVisible() const { return p_overlay; }
    std::string poseNote() const;
  void addBlankImage();
  bool exportThumbnail(int rank, const std::string& path);
    bool exportPng(const std::string& path);
    std::vector<int> thumbnailRanks() const;
    int tableRowHeight() const;
    void sortTable(int column, bool ascending);
    int selectedRank() const { return p_selRank; }
    // Ranks of the selected rows, ascending.
    std::vector<int> selectedRanks() const;
    // The codes offered for a new calculation (WorkflowSteps codes with a
    // Geometry run type) as "label|resource type" and the default's index.
    static std::vector<std::string> codeChoices(int& dflt);
    // "New calculation from selected" (#708): per rank a Geometry
    // Optimization calculation of code `typeName` (a resource type such as
    // orca_es) with that structure and this calculation's charge and
    // multiplicity: a linked workflow step if this is a workflow step, else a
    // calculation beside it.  The URLs created.
    // What a new calculation from a rank starts from: how many atoms it
    // takes of the pose's `total`, and the multiplicity to set (0 = inherit
    // the source's charge and multiplicity).  `why` says why there is none.
    struct Plan {
      int atoms;
      int total;
      int mult;
      std::string why;
      Plan() : atoms(0), total(0), mult(0) {}
    };

    // What "new calculation" from `rank` would be, without creating it:
    // "ligand atoms=<n> of <m> charge=0 multiplicity=<s>" for poses (the
    // ligand alone), "whole structure atoms=<n>" otherwise, or "FAIL: <why>".
    std::string newCalcPlan(int rank);
    std::vector<std::string> newCalcsFromRanks(const std::vector<int>& ranks,
                                               const std::string& typeName,
                                               std::string& why);
    // The energies in unit where the panel has the choice, else as stored.
    bool exportCsv(const std::string& path, EnergyUnitChoice::Unit unit) const;
    // Select Distinct (#1039): select the members `ecce-ensemble pick` keeps
    // (heavy-atom RMSD threshold in Angstrom; n <= 0 and window < 0 mean no
    // limit) and say how many in the note under the table.  False with the
    // reason in `why` when the pick could not be made.
    bool selectDistinct(double rmsd, int n, double window, std::string& why);
    std::string distinctNote() const;
    // Whether the panel offers Select Distinct: not for poses or MLP sites,
    // which have no CONFREL/chemsys for the pick.
    bool offersDistinct() const;
    std::string kind() const;
    const std::string& energyLabel() const { return p_deName; }
    // A Vina calculation (code or run type): its score is empirical, so the
    // panel shows no Boltzmann population for it.
    static bool isVina(IPropCalculation *calc);
    bool hasPopulation() const { return p_population; }
    // Docking poses: the receptor's residues within this distance of the
    // pose's ligand are drawn as sticks, the rest of the receptor hidden.
    static constexpr double pocketRadius = 6.0;
    void setPocketView(bool on);
    bool pocketView() const { return p_pocket; }
    // "ligand=<n> pocket=<n> hidden=<n>" for the pose shown, for tests.
    std::string pocketInfo() const;
    // "reference=yes|no why=<reason> heavy=<n> pose1=<value>": the in-place RMSD
    // to the input structure (#1294); the reason is the same text as the cell tooltips.
    std::string rmsdInfo();
    // "rank=<n> labelled=<k> of <m> contacting hbonds=<h> hydrogens=yes|no residues=...".
    std::string contactInfo(int rank);
    // "col=<px> ; <rank> <cell as drawn> ; ...": what the Contacts column shows
    // at its present width, for the check that it fits and says what it hides.
    std::string contactCellInfo();
    // "atoms=<ranges> route=<how>" for the ligand the panel uses, for tests.
    std::string ligandInfo();
    // The note under the table, which names the pose it describes (#1406).
    // One labelled line per fact; the hook joins them with " | " (#1417).
    std::string refNoteText() const;
    // The same lines' tooltips, "<label>=<tooltip>" joined with " | ": the long
    // explanations live there, so a test can show they were moved, not dropped.
    std::string refNoteTips() const;

  protected:
    virtual void initialize();
    virtual void processStep(int step);
    virtual void receiveFocus();
    virtual void loseFocus();

    // eint/depth: CREST host and guest (HGEINT, HGDEPTH); NaN without.
    struct Member { int rank; double de; double pop; std::string pattern;
                    double eint = NAN, depth = NAN; };

    std::vector<int> ligandAtoms();
    Fragment *newCalcFragment(int rank, Plan& plan);
    static Fragment *ligandOnly(const Fragment& frame,
                                const std::vector<int>& lig);

    void showPocket();

    // Per-pose RMSD to the input and contacting residues (docking only, #1294).
    void ensureReference();
    std::string rmsdCell(int rank);
    std::string rmsdTip(int rank);
    const ResidueContacts::Result& contactsFor(int rank);
    std::string contactCell(int rank);
    std::vector<std::string> contactTokens(int rank);
    // The same list cut to the column's width, with "+<n>" for what is left out.
    std::string contactCellFitted(int rank);
    void refitContacts();
    void OnColumnDrag(wxListEvent& event);
    std::string contactStatus(int rank);
    void updateRefNote();
    //  The notes are re-wrapped to the pane: a dock column is narrow.
    void wrapNotes();
    void OnTableMotion(wxMouseEvent& event);

    void load();
    void showBody();
    void fillTable();
    void fillPlot();
    void OnRowSelected(wxListEvent& event);
    void OnColumn(wxListEvent& event);
    void OnExport(wxCommandEvent& event);
    void OnNewCalcs(wxCommandEvent& event);
    void OnDistinct(wxCommandEvent& event);
    std::string pickFolder();
    void updateSelection();
    void clearOverlay();
    struct Geometry {
      std::vector<double> xyz;
      std::vector<int> elements;
      std::vector<std::pair<int,int> > bonds;
    };
    const Geometry& geometry(int rank);
    SoSeparator *molecule(const Geometry& g, const std::vector<double>& xyz,
                           const wxColour *colour = NULL, bool lit = false);
    bool makeThumbnail(int rank);
    void thumbnailBatch();

    bool p_refReady = false;
    ResidueContacts::Reference p_ref;
    std::vector<int> p_inElements, p_inResidueOf;
    std::vector<double> p_inXyz;
    std::vector<ResidueContacts::Residue> p_inResidues;
    std::vector<std::string> p_inNames;
    std::vector<ResidueContacts::LigandBond> p_inBonds;   // stored input fragment's bonds
    bool p_multiChain = false;
    std::map<int, ResidueContacts::Result> p_contacts;
    int p_rmsdCol = -1, p_contactCol = -1;   // -1: not a docking table
    int p_hostGuestCol = -1;                 // -1: no host and guest
    static int s_contactWidth;               // the user's Contacts width, this session
    wxBoxSizer *p_refNoteBox = nullptr;
    std::vector<wxStaticText*> p_refLines;   // one labelled line each (#1417)

    std::vector<Member> p_members;   // as shown (sorted by the user's column)
    std::string p_deName;            // energy column header
    // Conformer energies follow the shared energy unit (#520); scores,
    // docking energies and the site screen keep their own.
    bool p_unitChoice = false;
    EnergyUnitChoice::Unit p_unit = EnergyUnitChoice::KCAL;
    wxChoice *p_unitCtrl = nullptr;
    double inUnit(double kcal) const
    {
      return p_unitChoice ? EnergyUnitChoice::convert(kcal, EnergyUnitChoice::KCAL, p_unit) : kcal;
    }
    int decimals() const { return p_unitChoice ? EnergyUnitChoice::decimals(p_unit) : 3; }
    void nameEnergies();
    void unitChanged();
    bool p_hasPatterns;
    bool p_isSites = false;         // MLP site screen: eV, environment column
    bool p_inSelect;
    int p_selRank;
    int p_sortCol;
    bool p_sortUp;
    wxStaticText *p_intro = nullptr;
    wxStaticText *p_poseNote = nullptr;
    wxStaticText *p_whyText = nullptr;
    wxListCtrl *p_table;
    wxButton *p_export;
    wxButton *p_newCalcs;
    wxStaticText *p_distinctText = nullptr;
    std::string p_pickFolder;    // the calculation's folder, or a scratch copy
    std::string p_pickScratch;   // removed with the panel
    std::vector<int> p_selection;
    std::vector<std::string> p_fits;
    std::map<int, Geometry> p_geometry;
    // The input fragment's elements and residues, read once for ligandAtoms().
    std::vector<DockSplitAtom> p_inputAtoms;
    bool p_inputRead = false;
    //  The run's own ligand atom list, from the stored deck (#1409).
    std::string p_deckLigand;
    bool p_deckRead = false;
    std::string p_ligandRoute;
    std::map<int, wxBitmap> p_thumbnails;
    bool p_population = true;
    bool p_pocket = true;
    int p_pocketCounts[3] = {0, 0, 0};
    int p_pocketBonds[2] = {0, 0};  // bonds drawn in the Ligand/Pocket styles, for the hook
    bool p_pocketFitted = false;   // camera framed since the view was switched on
    float p_pocketFit = 0;         // diagonal of the framed box, for the hook
    // What the pocket view last drew: stepping a pose moves the ligand but
    // leaves the same atoms shown, and restyling all of them again cost most
    // of a second per step on a protein (#966).
    vector<char> p_pocketRole;
    vector<char> p_pocketBondRole;
    const void *p_pocketFragment = 0;
    void fitPocketCamera(const std::vector<const double*>& atoms);
    std::map<int, int> p_imageIndex;
    wxImageList *p_images = NULL;
    wxListCtrl *p_key = NULL;
    wxTimer p_thumbTimer, p_selectTimer;
    SbRotation p_thumbOrientation;
    bool p_haveOrientation = false;
    float p_thumbBg[3] = {-1.f, -1.f, -1.f};   // viewer background of the thumbnails
    bool p_overlay = false;
    bool p_updatingSelection = false;
    int p_savedCS = 0;
};

#endif
