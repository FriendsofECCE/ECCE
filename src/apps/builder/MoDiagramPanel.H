#ifndef MODIAGRAMPANEL__H
#define MODIAGRAMPANEL__H

#include <string>
#include <vector>

#include "VizPropertyPanel.H"
#include "tdat/MoDiagram.H"
#include "tdat/MoFragments.H"
#include "MoDiagramCanvas.H"
#include "MoAufbauCanvas.H"

class wxCheckListBox;
class wxCheckBox;
class wxChoice;
class wxSizer;

using std::string;
using std::vector;

class MoDiagramCanvas;


/**
 * A molecular orbital correlation diagram.
 *
 * Three columns: the central atom's orbitals, the molecular orbitals,
 * and the terminal atoms' symmetry orbitals, with the molecular ones to
 * scale in energy and lines joining what symmetry allows to combine.
 *
 * Opens FLOATING, not docked: three columns side by side do not fit a
 * side pane, which addPropertyPanel() floors at 200 wide and the panels
 * themselves ask 400 of.
 *
 * Degrades rather than refusing.  A molecule with a clear central atom
 * gets the full diagram; one without gets the molecular orbitals alone,
 * labelled by irrep and with their degeneracies and occupancies -- which
 * is still the useful half for anything too big or too unsymmetric to
 * correlate.  Deciding which is what isRelevant() and the layout below
 * are for.
 */
class MoDiagramPanel : public VizPropertyPanel,
                       public MoDiagramClickTarget
{
   DECLARE_DYNAMIC_CLASS(MoDiagramPanel)
   DECLARE_EVENT_TABLE()

   public:

      MoDiagramPanel();
      MoDiagramPanel(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="MO Diagram");
      virtual bool Create(IPropCalculation *calculation,
            wxWindow *parent, wxWindowID id=wxID_ANY,
            const wxPoint& pos=wxDefaultPosition,
            const wxSize& size=wxDefaultSize,
            long style=wxTAB_TRAVERSAL,
            const wxString& name="MO Diagram");
      virtual ~MoDiagramPanel();

      //  The diagram lives in its own pane; clicking a level hands the
      //  orbital to the MOs panel, which owns the viewer.  GTK delivers
      //  the click's focus event AFTER that handoff, so taking viz focus
      //  here hid the surface the click had just built.
      virtual bool drawsInViewer() const { return false; }
      virtual int openingHeight() const { return 460; }

      /**
       * A level was clicked: show that orbital in the 3-D viewer.
       *
       * @param orbengIndex  0-based index into ORBENG.  One orbital per
       *                     level even where the level is degenerate --
       *                     the partners' shapes are related by the
       *                     group's own operations, so any one of them
       *                     stands for the set.
       */
      virtual void orbitalClicked(int orbengIndex);

      /** What the diagram shows for a molecular level (tooltip text). */
      string levelText(int level);
      /** The calculation column's hover text: n indexes the centre levels,
          then the levels without a model partner. */
      string calcLevelText(int n);

      /** The MOs panel's composition line for a level's orbitals. */
      virtual string orbitalComposition(const vector<int>& orbengIndices);

      /** Needs orbital energies; without them there is no diagram. */
      virtual bool isRelevant(IPropCalculation *propCalc) const;

      virtual bool prefersFloating() const;
      virtual wxSize preferredFloatingSize() const;

      virtual void refresh();

      /**
       * The MOs panel switched between the canonical and the localised set.
       * The diagram is always built from the canonical orbitals, so with the
       * localised set listed it says so in its status line.
       */
      void orbitalSetChanged(bool localisedListed);

      /** The status line under the diagram's controls; empty when hidden. */
      string statusText() const;

      /** One atom: the aufbau view is drawn instead of the correlation diagram. */
      bool atomView() const { return p_atomView; }
      string aufbauFailure() const { return p_aufbauFailure; }
      /**
       * Save the aufbau drawing as a PNG, to scale (A) or as boxes (B);
       * false when this is not a one-atom calculation.
       */
      /** The core levels as drawn, one line each; for tests. */
      string coreText() const;
      /** "frontier=0|1 levels=N fragments=N links=N" of the last diagram (#1561). */
      string frontierText() const { return p_frontierText; }
      string coreHitsText();
      string hitsText();
      string calcBoxesText();
      /**
       * The enlarged phase sketch (#370), for scripts: "open" n (the n-th small
       * sketch in drawing order, 0-based), "close", "angle" n (degrees; stops
       * the turn), "state", "png" (the picture, to path).  Returns the answer text.
       */
      string sketchZoom(const string& what, double n, const string& path);
      bool showCoreChecked() const { return p_showCore != 0 && p_showCore->GetValue(); }
      void setShowCore(bool on);
      static wxString coreKey(bool smallMolecule);
      /** Save the model diagram alone: SVG by the .svg ending, else PNG at scale x the window. */
      bool exportModel(const string& path, int scale);
      bool exportAufbau(const string& path, bool toScale, int width, int height);
      /** What the aufbau view draws, line by line (empty for a molecule). */
      string aufbauText() const;
      /** Choose drawing A (true) or B for the aufbau view, as its box does. */
      void setAufbauToScale(bool toScale);

   protected:

      /**
       * Which side of the diagram each set of equivalent atoms is on.
       *
       * A FRAGMENT HAS TO BE A UNION OF ORBITS: the group must map it
       * onto itself or it has no symmetry orbitals at all.  So the
       * choice is offered as a grouping of the orbits rather than a
       * selection of atoms, and an impossible fragmentation cannot be
       * expressed.
       *
       * Empty means decide automatically, which handles a central atom
       * with equivalent neighbours, and a diatomic, and refuses
       * everything else.
       */
      vector<int> p_sideOfOrbit;

      /** Which construction the last diagram was built by. */
      MoFragments::Fragmentation p_fragmentation;

      /** The constructions this molecule offers, in menu order. */
      vector<MoFragments::Fragmentation> p_offered;

      void buildFragmentChooser(wxSizer *sizer);
      void fillFragmentChooser(const vector< vector<int> >& orbits,
                               const vector<string>& elements);
      void onFragmentChanged(wxCommandEvent& event);

      /** The first picked atom changed: the second one starts over. */
      void onPickFirstChanged(wxCommandEvent& event);

      /** The Compute button: the atom/bond now chosen is what gets drawn. */
      void onCompute(wxCommandEvent& event);

      /** Offer the atoms bonded to `first` (-1: none) in the second chooser. */
      void refreshSecondChooser(int first);

   public:
      /**
       * What the Compute button does, for a script: choose the atom (and the
       * atom bonded to it) by label ("Co1", "Cl2"; empty for none) and press
       * it.  False when a label is not an atom of this molecule.
       */
      bool computePick(const string& first, const string& second);

      /** The text under the diagram as last built (summary, then warnings). */
      string noteText() const { return p_lastNote; }
      /** Fold the controls under the diagram to one "Options" line; remembered. */
      void setOptionsOpen(bool open);
      bool optionsOpen() const { return p_optOpen; }

      /** Levels of the model column whose blocks overlap as last drawn (-1: none drawn). */
      int centreOverlaps() const;
      /** Where each correlation line stops short of its level's bar, as painted. */
      string linkGaps() const;

   protected:

      /**
       * Fill the two atom choosers for this molecule and read them (or
       * ECCE_MODIAGRAM_PICK) into `first`/`second`, -1 for none.
       */
      void fillPickChoosers(const vector<double>& coords,
                            const vector<string>& elements,
                            int& first, int& second);

      /** Show or hide each level's energy. */
      void onShowEnergies(wxCommandEvent& event);

      /** The longer explanation of the diagram, in a pop-up. */
      void onAbout(wxCommandEvent& event);

      virtual void initialize();

   private:

      void build();

      //  The actual work, with all of build()'s early returns -- build()
      //  itself is just the re-entrancy guard around this (see p_building
      //  below).
      void buildOnce();

      //  One atom: fill the aufbau view (true), or show the diagram (false).
      bool buildAufbau(IPropCalculation *calc, const vector<double>& e,
                       const vector<double>& o, const vector<double>& eB,
                       const vector<double>& oB, bool haveBeta);
      void showAtomView(bool atom);
      void atomChrome();
      void onAufbauScale(wxCommandEvent& event);

      //  Opens or closes the "Fragments..." expander.
      void setFragmentsOpen(bool open);

      MoDiagramCanvas *p_canvas;
      MoAufbauCanvas  *p_aufbau = nullptr;
      wxCheckBox      *p_aufbauScale = nullptr;
      string           p_aufbauFailure = "Aufbau view has not been built.";
      bool             p_atomView = false;
      wxPanel         *p_fragPanel;
      wxButton        *p_fragToggle;
      wxButton        *p_optToggle;
      wxSizer         *p_optSizer, *p_optRow, *p_optViews;
      bool             p_optOpen, p_fragWasOpen;
      wxCheckListBox  *p_fragments;
      wxStaticText    *p_fragmentHint;
      wxStaticText    *p_status = nullptr;
      wxCheckBox      *p_autoFragments;
      wxChoice        *p_construction;
      wxCheckBox      *p_piOnly;
      wxCheckBox      *p_showEnergies;
      wxCheckBox      *p_showDescription;
      wxCheckBox      *p_constructLabels;
      wxCheckBox      *p_symmetryLabels;
      wxCheckBox      *p_showAll;
      wxCheckBox      *p_showCore = 0;     // core levels below an axis break (#827)
      bool             p_coreSmallMolecule = true;  // up to five atoms: coreKey()
      wxCheckBox      *p_ligandField;
      int              p_lfChoice = -1;    // Ligand-field view: -1 not chosen (on for Oh), 0 off, 1 on
      wxButton        *p_about;
      wxButton        *p_export;
      void onExport(wxCommandEvent& event);
      wxChoice        *p_pickFirst;
      wxChoice        *p_pickSecond;
      wxButton        *p_compute;
      int              p_pickA, p_pickB;   // the pick Compute last took, -1 none
      bool             p_pickEnvDone;
      vector<double>   p_pickCoords;       // for the second chooser's bonded atoms
      vector<string>   p_pickElements;
      string           p_lastNote;
      string           p_frontierText;
      vector<MoLevel>  p_coreShown;   // the core levels last handed to the canvas (#827)
      vector<string>   p_atomLabels;     // "O1", "H2", ... as the Builder numbers
      vector<int>      p_secondAtoms;    // atoms in the second chooser, after (none)

      //  Re-entrancy guard (#170 progress dialog): ewxProgressDialog::
      //  Update() pumps the event loop, so a resize or a control the
      //  user clicks mid-build can call build() again before the first
      //  call returns. p_building marks a build in flight; a re-entrant
      //  call sets p_rebuildPending and returns without touching the
      //  canvas, and the original call re-runs build() once more after
      //  it finishes, rather than the two calls racing on p_canvas.
      bool p_building;
      bool p_rebuildPending;
      //  A refresh while the panel is not on screen (a scan step with the
      //  diagram closed or on another tab) only marks it out of date (#838).
      bool p_refreshWhenShown;
};

#endif
