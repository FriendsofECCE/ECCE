#ifndef _PBC_H_
#define _PBC_H_

#include <functional>
#include <vector>
#include "util/Event.H"
  using ecce::Event;
#include "util/Listener.H"
  using ecce::Listener;

#include "tdat/CrystalSystem.H"
#include "wxviz/WxVizTool.H"

#include "PBCGUI.H"

class PBCCmd;

/**
 * 
 */

class PBC : public PBCGUI,
            public WxVizTool, 
            public Listener
{    
   DECLARE_DYNAMIC_CLASS( PBC)

   public:
      /// Constructors
      PBC( );
      PBC( wxWindow* parent, wxWindowID id = SYMBOL_PBCGUI_IDNAME, const wxPoint& pos = SYMBOL_PBCGUI_POSITION, const wxSize& size = SYMBOL_PBCGUI_SIZE, long style = SYMBOL_PBCGUI_STYLE );
      virtual ~PBC( );
      bool Create( wxWindow* parent, wxWindowID id = SYMBOL_PBCGUI_IDNAME, const wxPoint& pos = SYMBOL_PBCGUI_POSITION, const wxSize& size = SYMBOL_PBCGUI_SIZE, long style = SYMBOL_PBCGUI_STYLE );
      bool Enable(bool enable);
      void indicateHaveLattice(bool havelattice);
      void updateReadOnly();
      void updateSpaceGroup();

      // Listener virtuals
      virtual void eventMCB(const Event& event);
      Command *restoreUnitCell();
      void refresh();
      // The Center Lattice checkbox shows the lattice's own state.
      void indicateCentering();
      void showReplication();
      void showLattice(bool showit);
      bool latticeShown();
      void replicate();
      void replicate(int a, int b, int c);
      void execute(PBCCmd *cmd);
      void redo(PBCCmd *cmd, const std::function<void()>& run);
      void makeSuperLattice();
      /// Test hook (ECCE_BUILDER_SCRIPT): one panel action, as a user's click
      /// or Enter; returns "" or what went wrong.
      std::string scriptCommand(const std::vector<std::string>& w);


      virtual    void OnChoicePbcTypeSelected( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA1xEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA1yEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA1zEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA2xEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA2yEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA2zEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA3xEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA3yEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcA3zEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcAEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcAlphaEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcBEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcBetaEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcCEnter( wxCommandEvent& event );
      virtual    void OnTextctrlPbcGammaEnter( wxCommandEvent& event );
      virtual    void OnSpinctrlPbcXrepUpdated( wxSpinEvent& event );
      virtual    void OnSpinctrlPbcYrepUpdated( wxSpinEvent& event );
      virtual    void OnSpinctrlPbcZrepUpdated( wxSpinEvent& event );
      virtual    void OnSpinctrlPbcXrepTextUpdated( wxCommandEvent& event );
      virtual    void OnSpinctrlPbcYrepTextUpdated( wxCommandEvent& event );
      virtual    void OnSpinctrlPbcZrepTextUpdated( wxCommandEvent& event );
      virtual    void OnCheckboxPbcShowlatticeClick( wxCommandEvent& event );
      virtual    void OnCheckboxPbcCenterClick( wxCommandEvent& event );
      virtual    void OnChoicePbcSystemSelected( wxCommandEvent& event );
      virtual    void OnButtonPbcReplicateClick( wxCommandEvent& event );
      virtual    void OnButtonPbcFoldClick( wxCommandEvent& event );
      virtual    void OnButtonPbcSuperClick( wxCommandEvent& event );
      virtual    void OnButtonPbcCreateClick( wxCommandEvent& event );
      virtual    void OnButtonPbcDeleteClick( wxCommandEvent& event );
      virtual    void OnButtonPbcRestoreClick( wxCommandEvent& event );
      virtual    void OnButtonPbcPrimitiveClick( wxCommandEvent& event );
      virtual    void OnPbcGenerateClick( wxCommandEvent& event );
      virtual    void OnListChange(wxListEvent& event);
      virtual    void OnCheckboxPbcUniformClick( wxCommandEvent& event );
      virtual    void OnButtonPbcEquivrectClick( wxCommandEvent& event );

      static const wxWindowID ID_COMBO_SPACE_GROUP;
   protected:
      void center(bool docenter);
      void vectorChanged();
      void unitCellChanged(bool spaceGroupFirst = false);
      /// The crystal system the cell is kept in; TRICLINIC ties nothing.
      CrystalSystem::System p_system = CrystalSystem::TRICLINIC;
      CrystalSystem::Memory p_systemOf;   // for Undo and Redo
      /// Keep the cell in this system.  A cell that does not fit is changed
      /// only on a yes: "" asks the user, "yes" and "no" are a script's answer.
      bool keepSystem(CrystalSystem::System system, const string& answer);
      /// The choice, the grey fields and the line below follow p_system.
      void showSystem();
      CrystalSystem::System spaceGroupSystem();
      CrystalSystem::Cell cellFromFields();
      void cellToFields(const CrystalSystem::Cell& cell);
      bool latticeCell(CrystalSystem::Cell& cell);
      std::vector<int> toUnitCell(const int n[3]);
      void repeatAgain(const int n[3]);
      void stashFragment();
      void indicateHaveLattice();
      void updateReplicateBtn(int x, int y, int z);
      void enforceUniform(int value);


      /* flag to indicate a new fragment should not be stashed. 
         occurs when replicating. 
       */
      bool p_noStashFlag;
      std::string p_undoneGroup;   // space group before Primitive Cell
      std::string p_followedGroup; // the crystal's, when the field last took it

      SGFragment *p_baseFrag;

      // With only the box of a trajectory frame, Show Lattice is the one
      // control of the panel that applies.
      void onlyShowLattice(bool only);
      vector<wxWindow*> p_offForBox;

   public:
      /// The lattice-plane tool (#992); the Builder's script reaches it here.
      class LatticePlaneBox *planeBox() const { return p_planeBox; }
      /// The text of the formula-units box (#992), for the script.
      std::string formulaUnitsText() const;
      class SiteBox *siteBox() const { return p_siteBox; }
   private:
      class LatticePlaneBox *p_planeBox = nullptr;
      // Formula units per cell, from the site occupancies (#992).
      class wxTextCtrl *p_unitsText = nullptr;
      void showFormulaUnits();
      class SiteBox *p_siteBox = nullptr;

};

#endif // _PBC_H_
