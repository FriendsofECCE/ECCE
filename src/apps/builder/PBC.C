
#include <array>
#include <set>
#include <sstream>
#include <cmath>
#include <iostream>
  using namespace std;

#include <wx/sizer.h>

#include "util/Transformations.H"
#include "util/Event.H"
#include "util/EventDispatcher.H"
using namespace ecce;

#include "tdat/CellSites.H"
#include "tdat/LatticeDef.H"
#include "tdat/PointGroup.H"
#include "tdat/SymmetryOps.H"

#include "dsm/ICalculation.H"


#include "wxgui/ewxChoice.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/ewxSpinCtrl.H"
#include "wxgui/ewxCheckBox.H"
#include "wxgui/ewxTextCtrl.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxNumericValidator.H"
#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ewxListViewComboPopup.H"

#include "viz/SGLattice.H"
#include "viz/ClusterCutCmd.H"
#include "viz/PBCReplicateCmd.H"
#include "viz/PBCEditLatticeCmd.H"
#include "viz/PBCFoldCmd.H"
#include "viz/PBCEquivRectCmd.H"
#include "viz/PBCPrimitiveCmd.H"
#include "viz/PBCSuperCmd.H"
#include "viz/PBCCreateCmd.H"
#include "viz/PBCDeleteCmd.H"
#include "viz/PBCEditVectorsCmd.H"
#include "viz/PBCGenerateFragCmd.H"

#include "PBC.H"
#include "LatticePlaneBox.H"
#include "SiteBox.H"

//#define DEBUG

IMPLEMENT_DYNAMIC_CLASS( PBC, PBCGUI )
const wxWindowID PBC::ID_COMBO_SPACE_GROUP = wxNewId();

//  "10" and "5.43", not "10.000000": a double-click selects the whole
//  number, and rounding noise (2.7e-15) shows as 0.
static wxString cellText(double v)
{
   if (std::fabs(v) < 1.0e-9) v = 0.0;
   return wxString::Format("%.6g", v);
}

/**
 This panel introduces all kinds of interaction problems because it has
 both a real fragment and a replicated fragment.  The replicated fragment
 is essentially a view of the real fragment.  Unfortunately we can't easily
 distinguish between the two.

 On possibility is to have a separate SG node for the replicated view.  The
 problem with that design is that there is no way to know when to swap between
 the real and replicated view.  There is no notion of panel having focus as
 with the property panels.  We could add that but...

 A second option is to send a "readonly message" that forces some sort of
 readonly mode for any dialogs that let you edit the fragment.  This is 
 exactly the type of confusing behavior we tried to move away from with 
 residue editing.

 A third option is to take advantage of the fact that all commands 
 execute through the command manager and forward them on to the lattice panel
 to review if the fragment should first revert to the base fragment.

 A similar option is to have the command manager refuse to execute commands
 if the lattice is not sized by 1,1,1.  This is a bit tricky though because 
 we'd have to have a list of commands that can pass through this filter.
 Basically this is similar to the previous option except for where the 
 decision is managed.

 We will follow the third option for now with the addition of having the
 user be prompted that they are viewing a replicated systems and the command
 can't be issued against it.  They would then have the capability to
 automatically revert to the unit cell. 

 We will hardwire the commands that can be let through because there are few:
  . superlattice

 */

PBC::PBC( )
{
   p_baseFrag = 0;
   p_noStashFlag = false;
}

PBC::PBC( wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size, long style )
{
   Create(parent, id, pos, size, style);
   subscribe("PBC");
   p_baseFrag = 0;
   p_noStashFlag = false;
}


PBC::~PBC()
{
   unsubscribe();
   if (p_baseFrag != 0) delete p_baseFrag;
}


bool PBC::Create( wxWindow* parent, wxWindowID id, const wxPoint& pos, const wxSize& size, long style )
{
  if (!wxPanel::Create(parent, id, pos, size, style)) {
    wxFAIL_MSG( wxT("PBC creation failed") );
    return false;
  }

  CreateControls();

   wxComboCtrl * cc = new wxComboCtrl(p_latticePanel, ID_COMBO_SPACE_GROUP,
         wxEmptyString,
         wxDefaultPosition, wxSize(80, 22),
         wxCC_STD_BUTTON|wxTE_PROCESS_ENTER);
   //NOTE the event here must match the event we send in ewxListViewComboPopup
   //The event of interest has not been settled.
   Connect(ID_COMBO_SPACE_GROUP,
                wxEVT_COMMAND_TEXT_ENTER,
               (wxObjectEventFunction)
               (wxEventFunction)&PBC::OnListChange,0,this);

   // Make sure we use popup that allows focusing the listview.
   cc->UseAltPopupWindow();
   cc->SetPopupMinWidth(525);
   cc->SetPopupMaxHeight(540);

   cc->GetTextCtrl()->SetBackgroundColour(ewxStyledWindow::getInputColor());
   cc->GetTextCtrl()->SetFont(ewxStyledWindow::getNormalFont());

   ewxListViewComboPopup* iface =
     new ewxListViewComboPopup(ID_COMBO_SPACE_GROUP);

   cc->SetPopupControl(iface);

   //vector<string> selections = PointGroup::getGroups();
   vector<string> groups = PointGroup::getSpaceGroups();

   //  The file is in International Tables order, 1 to 230: each name gets
   //  its number and crystal system, so a group can be found by either.
   for (size_t i=0; i<groups.size(); i++ ) {
      const int n = (int)i + 1;
      const char *sys = n <= 2 ? "triclinic" : n <= 15 ? "monoclinic"
                      : n <= 74 ? "orthorhombic" : n <= 142 ? "tetragonal"
                      : n <= 167 ? "trigonal" : n <= 194 ? "hexagonal" : "cubic";
      iface->AddSelection(groups[i] + "   (" + std::to_string(n) + ", " + sys + ")");
   }


   p_symSizer->Insert( 1, cc, 0, wxALIGN_CENTER_VERTICAL|wxALL, 2 );
   p_symSizer->Layout();
   cc->SetValue("P1");

  ewxNumericValidator validator;
  validator.setHardRange("(0.,360.)");
  validator.setValue(0.0);

  ewxTextCtrl *txt;
  validator.setHardRange("[0.,)");
  validator.setValue(5.0);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_B);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_C);
  txt->SetValidator(validator);

  validator.setHardRange("(0.,360.)");
  validator.setValue(90.0);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_ALPHA);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_BETA);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_GAMMA);
  txt->SetValidator(validator);

  validator.setHardRange("(,)");
  validator.setValue(0.0);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1X);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Y);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Z);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2X);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Y);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Z);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3X);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Y);
  txt->SetValidator(validator);
  txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Z);
  txt->SetValidator(validator);
  //  Clicking into a cell field selects its value, so typing replaces it.
  const wxWindowID cellIds[] = { ID_TEXTCTRL_PBC_A, ID_TEXTCTRL_PBC_B,
     ID_TEXTCTRL_PBC_C, ID_TEXTCTRL_PBC_ALPHA, ID_TEXTCTRL_PBC_BETA,
     ID_TEXTCTRL_PBC_GAMMA, ID_TEXTCTRL_PBC_A1X, ID_TEXTCTRL_PBC_A1Y,
     ID_TEXTCTRL_PBC_A1Z, ID_TEXTCTRL_PBC_A2X, ID_TEXTCTRL_PBC_A2Y,
     ID_TEXTCTRL_PBC_A2Z, ID_TEXTCTRL_PBC_A3X, ID_TEXTCTRL_PBC_A3Y,
     ID_TEXTCTRL_PBC_A3Z };
  for (wxWindowID id : cellIds) {
     if (wxTextCtrl *t = dynamic_cast<wxTextCtrl*>(FindWindow(id))) {
        t->Bind(wxEVT_SET_FOCUS, [t](wxFocusEvent& e) {
           t->CallAfter([t]() { t->SelectAll(); });
           e.Skip();
        });
     }
  }

  /*
  ewxSpinCtrl *spin;
  spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_XREP);
  spin->SetRange(1,100);
  spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_YREP);
  spin->SetRange(1,100);
  spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_ZREP);
  spin->SetRange(1,100);
  */

  // Want to interject this so we get a decent default size
  // Showing the lattice sizer; lattice vectors not as easy to edit
  ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_PBC_TYPE);
  choice->SetStringSelection("Lattice");
  p_latticePanel->GetSizer()->Show((size_t)2,true);
  p_latticePanel->GetSizer()->Show((size_t)1,false);

  indicateHaveLattice(false);
  // Hack - can't properly set up the code for checking the fragment
  // to decide if create button should be enabled because we haven't been
  // connected to the toolkit yet.  Sooo, here we forcibly disable it after
  // running through normal logic
  ewxButton *btn = (ewxButton*)FindWindow(ID_BUTTON_PBC_CREATE);
  btn->Enable(false);

  // After the replication box (sizer item 4): shown with it.
  p_planeBox = new LatticePlaneBox(p_latticePanel,
      [this]() { return &getFW().getSceneGraph(); },
      []() { ecce::EventDispatcher::getDispatcher().publish(ecce::Event("LatticePlanesChanged", "")); });
  p_latticePanel->GetSizer()->Add(p_planeBox, 0, wxGROW | wxTOP, 4);
  p_unitsText = new wxTextCtrl(p_latticePanel, wxID_ANY, "", wxDefaultPosition, wxSize(-1, 84),
                               wxTE_MULTILINE | wxTE_READONLY | wxTE_NO_VSCROLL);
  p_latticePanel->GetSizer()->Add(p_unitsText, 0, wxGROW | wxTOP, 4);
  p_siteBox = new SiteBox(p_latticePanel,
      [this]() { return &getFW().getSceneGraph(); },
      [this](Command *cmd) { return getFW().execute(cmd); },
      [this]() { refit(); });
  p_latticePanel->GetSizer()->Add(p_siteBox, 0, wxGROW | wxTOP, 4);
  // The planes go with the panel: closed, they are not drawn.
  Bind(wxEVT_SHOW, [this](wxShowEvent& e) {
    if (p_planeBox) p_planeBox->setShown(e.IsShown());
    e.Skip();
  });

  refit();

  return true;
}

void PBC::OnListChange(wxListEvent& event)
{
   // For now assign symmetry only if they hit Generate
   //assignSymmetry();
}

bool PBC::Enable(bool enable)
{
   bool ret = true;
   ewxButton *btn = (ewxButton*)FindWindow(ID_BUTTON_PBC_CREATE);
   btn->Enable(!enable);
   p_latticePanel->Enable(enable);

   return ret;
}



/**
 * Execute a PBCCmd.
 * PBCCommands are designed to support restoring to the base fragment and
 * re-replicating as needed.
 * The basefrag is the unit cell where as the scenegraph frag has the 
 * replicated atoms.
 */
void PBC::execute(PBCCmd *cmd)
{
   WxVizToolFW &fw = getFW();
   SGFragment *frag = fw.getSceneGraph().getFragment();
   int n[3] = {1, 1, 1};
   if (frag && frag->getLattice())
      frag->getLattice()->getReplicationFactors(n[0], n[1], n[2]);
   const bool repeated = n[0] * n[1] * n[2] > 1;
   // Hidden, this panel does not follow the structure: its own copy may be
   // of an earlier one.  A plain cell needs no restoring then.
   if (!cmd->shouldAutoReplicate() || !p_baseFrag || !p_baseFrag->getLattice() ||
       (!repeated && !IsShownOnScreen())) {
      fw.execute(cmd);
      return;
   }

   const vector<int> shownPick(frag->m_atomHighLight.begin(),
                               frag->m_atomHighLight.end());
   const vector<int> cellPick = toUnitCell(n);
   if (repeated) cmd->setView(n[0], n[1], n[2], shownPick, cellPick);
   //  The cut is centred on the selection, which the restored cell has lost.
   if (dynamic_cast<ClusterCutCmd*>(cmd)) frag->m_atomHighLight = cellPick;

   fw.execute(cmd);
   repeatAgain(n);
}

/**
 * Redo runs the command again: on the plain cell, as the first time.
 */
void PBC::redo(PBCCmd *cmd, const std::function<void()>& run)
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   int n[3] = {1, 1, 1};
   if (frag && frag->getLattice())
      frag->getLattice()->getReplicationFactors(n[0], n[1], n[2]);
   const bool toCell = dynamic_cast<PBCReplicateCmd*>(cmd) != 0;
   if (n[0] * n[1] * n[2] <= 1 || !p_baseFrag || !p_baseFrag->getLattice() ||
       !(cmd->hasView() || toCell)) {
      run();
      return;
   }
   toUnitCell(n);
   if (cmd->hasView()) frag->m_atomHighLight = cmd->cellPick();
   run();
   if (!toCell) repeatAgain(n);   // "Restore Unit Cell" ends with one cell
}

void PBC::repeatAgain(const int n[3])
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   //  A cluster has no cell to repeat.
   if (!frag->getLattice()) return;
   //  The vectors are read from the panel's fields.
   if (!IsShownOnScreen()) refresh();
   replicate(n[0], n[1], n[2]);
}

/**
 * Show one cell instead of n[0] x n[1] x n[2], and return the selected atoms
 * as atoms of that cell.
 */
vector<int> PBC::toUnitCell(const int n[3])
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   struct Pick { int index; string symbol; array<double,3> at; };
   vector<Pick> picks;
   for (int i : frag->m_atomHighLight) {
      if (i < 0 || i >= (int)frag->numAtoms()) continue;
      const double *p = frag->atomRef(i)->coordinates();
      picks.push_back({i, frag->atomRef(i)->atomicSymbol(), {{p[0], p[1], p[2]}}});
   }
   if (!IsShownOnScreen()) stashFragment();
   delete restoreUnitCell();

   // An atom of a copy is an atom of the cell plus whole cell vectors.  The
   // position decides, not the number: the shown atoms may have been edited.
   set<int> found;
   LatticeDef *lattice = frag->getLattice();
   vector<MPoint> *v = lattice->toVectors();
   const int own = frag->numAtoms();
   auto isImage = [&](const Pick& pick, int atom) {
      TAtm *a = frag->atomRef(atom);
      if (a->atomicSymbol() != pick.symbol) return false;
      const double *p = a->coordinates();
      // The copies are placed with the rounded vectors of the panel's fields.
      const double near = 0.05;
      for (int i = 0; i < n[0]; ++i)
         for (int j = 0; j < n[1]; ++j)
            for (int k = 0; k < n[2]; ++k) {
               const double dx = pick.at[0] - p[0] - i*(*v)[0].x() - j*(*v)[1].x() - k*(*v)[2].x();
               const double dy = pick.at[1] - p[1] - i*(*v)[0].y() - j*(*v)[1].y() - k*(*v)[2].y();
               const double dz = pick.at[2] - p[2] - i*(*v)[0].z() - j*(*v)[1].z() - k*(*v)[2].z();
               if (dx*dx + dy*dy + dz*dz < near*near) return true;
            }
      return false;
   };
   for (const Pick& pick : picks) {
      const int likely = own > 0 ? pick.index % own : 0;
      if (own > 0 && isImage(pick, likely)) { found.insert(likely); continue; }
      for (int atom = 0; atom < own; ++atom)
         if (isImage(pick, atom)) { found.insert(atom); break; }
   }
   delete v;
   return vector<int>(found.begin(), found.end());
}

void PBC::eventMCB(const Event& event)
{
   string name = event.getName();

   if (name == "StyleChange") {
      // This is necessary or atoms will disappear if style changes
      if (IsShownOnScreen()) refresh();
   } else if (name == "ResidueChange" || name == "GeomChange") {
      string value = event.getValue();
      SGFragment *frag = getFW().getSceneGraph().getFragment();
      if (frag->numAtoms() == 0) {
         if (p_baseFrag) {
            delete p_baseFrag;
            p_baseFrag = 0;
         }
         ewxSpinCtrl *spin;
         spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_XREP);
         spin->SetValue(1);
         spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_YREP);
         spin->SetValue(1);
         spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_ZREP);
         spin->SetValue(1);
      }

      getFW().getSceneGraph().touchLattice();
      if (IsShownOnScreen()) refresh();

      // Must be after refresh since replicate takes data from UI
      if (value.compare(0, 10, "replicate ") == 0) {
         // Undo of a command that ran while several cells were shown.
         int na = 1, nb = 1, nc = 1;
         std::istringstream(value.substr(10)) >> na >> nb >> nc;
         if (!IsShownOnScreen()) refresh();
         replicate(na, nb, nc);
      } else if (value == "replicate") {
         // This indicates and undo that should replicate after the
         // base fragment is restored.
         SGFragment *frag = getFW().getSceneGraph().getFragment();
         LatticeDef *lattice = frag->getLattice();
         int na, nb, nc;
         lattice->getReplicationFactors(na, nb, nc);
         replicate(na, nb, nc);
      } else if (value == "rereplicate") {
         // Enables other tools to perform an action and then replicate
         // without using commands that inherit from PBCCmd
         replicate();
      }

   } else if (name == "LatticeChange") {
      if (IsShownOnScreen()) refresh();
   } else if (name == "StepChange") {
      // This event is associated with viewing.  No editing functions
      // so no frag stashing
      if (IsShownOnScreen()) refresh();
   }
}

void PBC::stashFragment()
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   // Stashed is always one cell.  After an edit of the repeated view the
   // copies are cut off; a cell just restored may still carry the factors of
   // the view, so the number of atoms has to say that the copies are there.
   bool copies = false;
   if (frag->getLattice()) {
      int na, nb, nc;
      frag->getLattice()->getReplicationFactors(na, nb, nc);
      const int cells = na * nb * nc;
      copies = cells > 1 && (!IsShownOnScreen() ||
               (p_baseFrag && frag->numAtoms() == p_baseFrag->numAtoms() * cells));
   }
   delete p_baseFrag;
   p_baseFrag = new SGFragment(*frag);
   if (copies) p_baseFrag->resizeToUnitCell();
}

void PBC::updateReadOnly()
{
   bool changeable = !getFW().isReadOnly();
   if (!changeable) {
      wxWindow *win = FindWindow(ID_CHOICE_PBC_TYPE);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_B);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_C);
      win->Enable(changeable);

      win = FindWindow(ID_TEXTCTRL_PBC_A1X);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A1Y);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A1Z);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A2X);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A2Y);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A2Z);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A3X);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A3Y);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_A3Z);
      win->Enable(changeable);

      win = FindWindow(ID_TEXTCTRL_PBC_ALPHA);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_BETA);
      win->Enable(changeable);
      win = FindWindow(ID_TEXTCTRL_PBC_GAMMA);
      win->Enable(changeable);

      win = FindWindow(ID_CHECKBOX_PBC_LOCK);
      win->Enable(changeable);
      win = FindWindow(ID_BUTTON_PBC_EQUIVRECT);
      win->Enable(changeable);
      win = FindWindow(ID_BUTTON_PBC_FOLD);
      win->Enable(changeable);
      win = FindWindow(ID_PBC_GENERATE);
      win->Enable(changeable);
      win = FindWindow(ID_BUTTON_PBC_PRIMITIVE);
      win->Enable(changeable);
      win = FindWindow(ID_BUTTON_PBC_DELETE);
      win->Enable(changeable);
      win = FindWindow(ID_COMBO_SPACE_GROUP);
      win->Enable(changeable);
   }
}


void PBC::updateSpaceGroup()
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   LatticeDef *lattice = frag->getLattice();
   if (frag && lattice) {
     string sym = frag->pointGroup();
     wxComboCtrl *cc = (wxComboCtrl*)FindWindow(ID_COMBO_SPACE_GROUP);
     if (PointGroup::isSpaceGroup(sym)) {
       cc->SetValue(sym);
     } else {
       cc->SetValue("P1");
     }
   }
}

void PBC::indicateHaveLattice()
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();

   SGLattice *sgl = (SGLattice*)getFW().getSceneGraph().findNode("lattice");
   LatticeDef *lattice = frag->getLattice();
   bool enable = frag && lattice && sgl;
   onlyShowLattice(false);
   indicateHaveLattice(enable);
   onlyShowLattice(!enable && getFW().getSceneGraph().frameBox());

}


/**
 * The idea is to only show the create button when there is no lattice
 * and one can be created and hide the rest and visa versa.  However,
 * there seems to be no way to get the sizing to work correctly within aui.
 * The panel will grow from an original create only sizer or in fact grow
 * at any time but getting it to shrink up is another problem.
 * Hiding the full panel contents is really lame since it doesn't shrink.
 * Gary's suggestion was to hide the one sizer with the delete button
 * so the size doesn't change but I'm sure this violates every good standard...
 * Hardwired calls to SetSize don't work either.
 */
void PBC::indicateHaveLattice(bool haveLattice)
{
   p_mainSizer->Show((size_t)0,!haveLattice);
   //p_latticePanel->Show(haveLattice);
   p_latticePanel->GetSizer()->Show((size_t)4,haveLattice);
   if (p_planeBox) p_latticePanel->GetSizer()->Show(p_planeBox, haveLattice);
   if (p_siteBox) p_latticePanel->GetSizer()->Show(p_siteBox, haveLattice);
   refit();
   Enable(haveLattice);
}

Command *PBC::restoreUnitCell()
{
   // Need to restore to the base fragment first
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   frag->clear();
   *frag = *p_baseFrag;
   frag->touchNumbers();
   getFW().getSceneGraph().touchChemDisplay();

   PBCCmd *cmd = new PBCReplicateCmd("Restore Unit Cell", 
                                              &getFW().getSceneGraph(), p_baseFrag);
   cmd->getParameter("axis1")->setInteger(1);
   cmd->getParameter("axis2")->setInteger(1);
   cmd->getParameter("axis3")->setInteger(1);
   cmd->execute();
   return cmd;
}

void PBC::showReplication()
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();

   SGLattice *sgl = (SGLattice*)getFW().getSceneGraph().findNode("lattice");
   LatticeDef *lattice = frag->getLattice();
   if (frag && lattice && sgl) {
      int na, nb, nc;
      lattice->getReplicationFactors(na, nb, nc);
      replicate(na,nb,nc);
   }
}

void PBC::indicateCentering()
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   LatticeDef *lattice = frag ? frag->getLattice() : 0;
   wxCheckBox *cen = (wxCheckBox*)FindWindow(ID_CHECKBOX_PBC_CENTER);
   if (cen && lattice) cen->SetValue(lattice->getCentering());
}

void PBC::refresh()
{
   // Not totally sure about this... Relies on refresh being called when 
   // dialog opened
   // At that point, it is NOT shown on screen so this check must be done 
   // internally by methods that want to call refresh.
   // What we are trying to avoid is stashing fragments (think large md)
   // when the PBC toolkit is irrelevent
   //if (!IsShownOnScreen()) return;

   onlyShowLattice(false);
   updateReadOnly();
   if (!p_noStashFlag) stashFragment();
   // Undo and Redo of Primitive Cell: the field follows the crystal, or an
   // edit would bend the small cell to the angles of the large one's group.
   // Only when the crystal's group changed: a group just picked stays.
   if (!p_undoneGroup.empty()) {
      SGFragment *shown = getFW().getSceneGraph().getFragment();
      if (shown && shown->getLattice()) {
         const string group = shown->pointGroup();
         if (group != p_followedGroup && (group == p_undoneGroup || group == "P1")) {
            updateSpaceGroup();
            p_followedGroup = group;
         }
      }
   }
   //showReplication();

   SGFragment *frag = getFW().getSceneGraph().getFragment();

   SGLattice *sgl = (SGLattice*)getFW().getSceneGraph().findNode("lattice");
   LatticeDef *lattice = frag->getLattice();

   if (frag) {
      if (lattice && sgl) {

         double a,b,c,alpha,beta,gamma;
         lattice->getLattice(a,b,c,alpha,beta,gamma);
         ewxTextCtrl *txt;
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A);
         txt->SetValue(cellText(a));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_B);
         txt->SetValue(cellText(b));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_C);
         txt->SetValue(cellText(c));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_ALPHA);
         txt->SetValue(cellText(alpha));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_BETA);
         txt->SetValue(cellText(beta));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_GAMMA);
         txt->SetValue(cellText(gamma));
         //  A cell of an Undo or Redo brings back its choice.  One from
         //  elsewhere that does not fit the choice is left as it is and
         //  drops the choice.
         const CrystalSystem::Cell cell = {{ a, b, c, alpha, beta, gamma }};
         p_system = p_systemOf.of(cell, p_system);
         showSystem();

         vector<MPoint> *vecs = lattice->toVectors();
         MPoint a1 = (*vecs)[0];
         MPoint a2 = (*vecs)[1];
         MPoint a3 = (*vecs)[2];

         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1X);
         txt->SetValue(cellText(a1.x()));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Y);
         txt->SetValue(cellText(a1.y()));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Z);
         txt->SetValue(cellText(a1.z()));

         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2X);
         txt->SetValue(cellText(a2.x()));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Y);
         txt->SetValue(cellText(a2.y()));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Z);
         txt->SetValue(cellText(a2.z()));

         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3X);
         txt->SetValue(cellText(a3.x()));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Y);
         txt->SetValue(cellText(a3.y()));
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Z);
         txt->SetValue(cellText(a3.z()));

         delete vecs;

         wxCheckBox *cen = (wxCheckBox*)FindWindow(ID_CHECKBOX_PBC_CENTER);
         if (cen) cen->SetValue(lattice->getCentering());

         bool replicated = false;
         int na1, na2, na3;
         lattice->getReplicationFactors(na1, na2, na3);
         if (na1 > 1 || na2 > 1 || na3 > 1) replicated = true;
         ewxButton *btn;
         btn = (ewxButton*)FindWindow(ID_BUTTON_PBC_SUPER);
         btn->Enable(replicated);
         btn = (ewxButton*)FindWindow(ID_BUTTON_PBC_RESTORE);
         btn->Enable(replicated);

         updateReplicateBtn(-1,-1,-1);

      } else {
         // No lattice
      }

      // This call necessary to update the validators so that 
      // we don't get change notifications due to the edits we just made.
      // Uggggg
      TransferDataFromWindow();
   }

   indicateHaveLattice();
   showFormulaUnits();
   if (p_planeBox) p_planeBox->sync();
   wxCheckBox *show = (wxCheckBox*)FindWindow(ID_CHECKBOX_PBC_SHOWLATTICE);
   showLattice((lattice || getFW().getSceneGraph().frameBox()) && show->IsChecked());
}


// Atoms of each element per cell are the sum of the site occupancies (an atom
// drawn on a face, edge or corner carries 1/2, 1/4, 1/8), so NaCl gives Z = 4.
void PBC::showFormulaUnits()
{
  if (p_unitsText == 0) return;
  SGFragment *frag = getFW().getSceneGraph().getFragment();
  LatticeDef *lattice = frag ? frag->getLattice() : 0;
  if (lattice == 0) {
    p_unitsText->SetValue("");
    return;
  }
  CrystalSystem::Cell cell;
  latticeCell(cell);
  const CrystalSystem::System group = spaceGroupSystem(), like = CrystalSystem::suggest(cell);
  std::string note;
  if (p_system != CrystalSystem::TRICLINIC)
    note = std::string("Kept ") + CrystalSystem::name(p_system) + ": "
         + CrystalSystem::rule(p_system) + ".";
  else if (group != CrystalSystem::TRICLINIC)
    note = std::string("An edit follows the space group, ") + CrystalSystem::name(group)
         + ": " + CrystalSystem::rule(group) + ".";
  else if (like != CrystalSystem::TRICLINIC)
    note = std::string("This cell looks ") + CrystalSystem::name(like) + ": "
         + CrystalSystem::rule(like) + ". Choose it in Keep cell to keep it so.";
  if (frag->numAtoms() == 0) {
    p_unitsText->SetValue(wxString::FromUTF8(note.c_str()));
    return;
  }
  int n1, n2, n3;
  lattice->getReplicationFactors(n1, n2, n3);
  const double reps = (double)n1 * n2 * n3;
  std::vector<std::pair<std::string, double> > atoms;
  for (size_t i = 0; i < frag->numAtoms(); i++) {
    TAtm *a = frag->atomRef(i);
    if (a->isNub()) continue;
    atoms.push_back(std::make_pair(a->atomicSymbol(), a->occupancy() / reps));
  }
  CellSites::Units u = CellSites::formulaUnits(atoms);
  p_unitsText->SetValue(wxString("Formula units per cell: ") + u.text + "\n"
                        + wxString::FromUTF8(note.c_str()));
}

std::string PBC::formulaUnitsText() const
{
  if (!p_unitsText) return std::string();
  const std::string text = p_unitsText->GetValue().ToUTF8().data();
  return text.substr(0, text.find('\n'));
}

void PBC::enforceUniform(int x)
{
   wxCheckBox *cbox = (wxCheckBox*)FindWindow(ID_CHECKBOX_PBC_UNIFORM);
   if (cbox->IsChecked()) {
      ewxSpinCtrl *spin;
      spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_XREP);
      spin->SetValue(x);
      spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_YREP);
      spin->SetValue(x);
      spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_ZREP);
      spin->SetValue(x);
   }
}

/**
 * Update the enable/disable state of the replicate button.
 * spin->GetValue should not be called from a spin ctrl callback.
 * It causes bad decrementing for some reason.  Sooo, hack by passing in
 * -1 args for spins that should dynamically aqcuire the value.  Else
 * passed value (ie from the event object) can be used.
 * 
 * Unable to get the correct value from typing values in so I just am
 * tossing this capability for now.
 */
void PBC::updateReplicateBtn(int x, int y, int z)
{

   /*
   int na = x, nb = y, nc = z;
   ewxSpinCtrl *spin;
   ewxButton *btn;
   if (x == -1) {
      spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_XREP);
      na = spin->GetValue();
   }
   if (y == -1) {
      spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_YREP);
      nb = spin->GetValue();
   }
   if (z == -1) {
      spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_ZREP);
      nc = spin->GetValue();
   }
   bool oktoreplicate = na > 1 || nb > 1 || nc > 1;
   btn = (ewxButton*)FindWindow(ID_BUTTON_PBC_REPLICATE);
   btn->Enable(oktoreplicate);
   */

   return;
}

void PBC::OnChoicePbcTypeSelected( wxCommandEvent& event )
{
   ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_PBC_TYPE);
   if (choice) {
      wxString value = choice->GetStringSelection();
      if (value == "Lattice Vectors") {
         p_latticePanel->GetSizer()->Show((size_t)2,false);
         p_latticePanel->GetSizer()->Show((size_t)1,true);
      } else if (value == "Lattice") {
         p_latticePanel->GetSizer()->Show((size_t)1,false);
         p_latticePanel->GetSizer()->Show((size_t)2,true);
      } else {
         cerr << "Choice Not implemented: " << value << endl;
      }
   }
   refit();
   event.Skip();
}

void PBC::onlyShowLattice(bool only)
{
   for (wxWindow *w : p_offForBox) w->Enable(true);
   p_offForBox.clear();
   if (!only) return;
   p_latticePanel->Enable(true);
   for (wxWindow *w : p_latticePanel->GetChildren())
      if (w->GetId() != ID_CHECKBOX_PBC_SHOWLATTICE && w->IsThisEnabled()) {
         w->Enable(false);
         p_offForBox.push_back(w);
      }
}

/**
 * Turns on (or off) traversal of the lattice scene graph object.
 */
void PBC::showLattice(bool showit)
{
    SoSwitch *s = (SoSwitch*)getFW().getSceneGraph().findNode("latticeswitch");
    if (s) {
      s->whichChild.setValue(showit ? SO_SWITCH_ALL : SO_SWITCH_NONE);
      if (showit) getFW().getSceneGraph().touchLattice();
    }
}

bool PBC::latticeShown()
{
    SoSwitch *s = (SoSwitch*)getFW().getSceneGraph().findNode("latticeswitch");
    return s && s->whichChild.getValue() == SO_SWITCH_ALL;
}

static const wxWindowID *cellFieldIds()
{
   static const wxWindowID ids[6] = { PBCGUI::ID_TEXTCTRL_PBC_A,
      PBCGUI::ID_TEXTCTRL_PBC_B, PBCGUI::ID_TEXTCTRL_PBC_C,
      PBCGUI::ID_TEXTCTRL_PBC_ALPHA, PBCGUI::ID_TEXTCTRL_PBC_BETA,
      PBCGUI::ID_TEXTCTRL_PBC_GAMMA };
   return ids;
}

bool PBC::latticeCell(CrystalSystem::Cell& cell)
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   LatticeDef *lattice = frag ? frag->getLattice() : 0;
   if (lattice == 0) return false;
   double *v = cell.v;
   lattice->getLattice(v[0], v[1], v[2], v[3], v[4], v[5]);
   return true;
}

//  The fields show six digits; one that was not typed into keeps the full
//  value of the lattice.
CrystalSystem::Cell PBC::cellFromFields()
{
   CrystalSystem::Cell cell = {{ 0, 0, 0, 90, 90, 90 }};
   latticeCell(cell);
   for (int i = 0; i < 6; i++) {
      wxTextCtrl *t = (wxTextCtrl*)FindWindow(cellFieldIds()[i]);
      double typed;
      if (t->GetValue() != cellText(cell.v[i])
          && sscanf(t->GetValue().c_str(), "%lf", &typed) == 1)
         cell.v[i] = typed;
   }
   return cell;
}

void PBC::cellToFields(const CrystalSystem::Cell& cell)
{
   for (int i = 0; i < 6; i++)
      ((wxTextCtrl*)FindWindow(cellFieldIds()[i]))->ChangeValue(cellText(cell.v[i]));
}

//  What the chosen space group asks of the cell.
CrystalSystem::System PBC::spaceGroupSystem()
{
   wxComboCtrl *cc = (wxComboCtrl*)FindWindow(ID_COMBO_SPACE_GROUP);
   string sym = cc ? cc->GetValue().ToStdString() : string();
   sym = sym.substr(0, sym.find_first_of(" \t("));
   vector<string> groups = PointGroup::getSpaceGroups();
   int n = 0;
   for (size_t i = 0; i < groups.size(); i++)
      if (groups[i] == sym) n = (int)i + 1;
   return CrystalSystem::ofSpaceGroup(n, !sym.empty() && sym[0] == 'R');
}

void PBC::showSystem()
{
   CrystalSystem::Cell cell;
   if (latticeCell(cell)) p_systemOf.keep(cell, p_system);
   ((ewxChoice*)FindWindow(ID_CHOICE_PBC_SYSTEM))->SetSelection((int)p_system);
   //  Read-only: updateReadOnly() has disabled a, and the rest follows it.
   const bool editable = FindWindow(ID_TEXTCTRL_PBC_A)->IsThisEnabled();
   FindWindow(ID_CHOICE_PBC_SYSTEM)->Enable(editable);
   for (int i = 1; i < 6; i++)
      FindWindow(cellFieldIds()[i])->Enable(
            editable && !CrystalSystem::isTied(p_system, i));
}

bool PBC::keepSystem(CrystalSystem::System system, const string& answer)
{
   const CrystalSystem::Cell cell = cellFromFields();
   if (!CrystalSystem::fits(system, cell)) {
      bool yes = answer == "yes";
      if (answer.empty()) {
         ewxMessageDialog dlg(this,
            wxString::Format(_("This cell is not %s. Change it?"),
                             wxString(CrystalSystem::name(system)))
            + "\n\n" + wxString::FromUTF8(CrystalSystem::changes(system, cell).c_str()),
            _("Periodic Builder"), wxYES_NO|wxICON_QUESTION, wxDefaultPosition);
         yes = dlg.ShowModal() == wxID_YES;
      }
      if (!yes) {
         showSystem();   // the choice goes back to what it was
         return false;
      }
   }
   p_system = system;
   const CrystalSystem::Cell to = CrystalSystem::applied(system, cell);
   CrystalSystem::Cell now;
   if (latticeCell(now) && !CrystalSystem::same(to, now, 1e-6, 1e-6)) {
      cellToFields(to);
      unitCellChanged();
   }
   showSystem();
   showFormulaUnits();
   return true;
}

/**
 * User changed one of the a,b,c,alpha,beta,gamma...
 * The values tied by the crystal system follow.  Without a chosen system, and
 * for Generate, the space group says which.
 */
void PBC::unitCellChanged(bool spaceGroupFirst)
{
   CrystalSystem::Cell cell;
   if (!latticeCell(cell)) return;

   cell = cellFromFields();
   const CrystalSystem::System keep = p_system, group = spaceGroupSystem();
   const bool byGroup = group != CrystalSystem::TRICLINIC
                     && (spaceGroupFirst || keep == CrystalSystem::TRICLINIC);
   cell = CrystalSystem::applied(byGroup ? group : keep, cell);
   cellToFields(cell);

   WxVizToolFW &fw = getFW();
   PBCCmd *cmd = new PBCEditLatticeCmd("Edit Lattice", &fw.getSceneGraph(),
                                       p_baseFrag);
   const char *const names[6] = { "a", "b", "c", "alpha", "beta", "gamma" };
   for (int i = 0; i < 6; i++) cmd->getParameter(names[i])->setDouble(cell.v[i]);
   ewxCheckBox *lock = (ewxCheckBox*)FindWindow(ID_CHECKBOX_PBC_LOCK);
   cmd->getParameter("lock")->setBoolean(lock->IsChecked());
   execute(cmd);

   //  execute() shows the old cell on its way, which may have dropped the choice.
   if (latticeCell(cell) && CrystalSystem::fits(keep, cell)) p_system = keep;
   showSystem();
   showFormulaUnits();
}

void PBC::vectorChanged()
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   if (frag) {
      LatticeDef *lattice = frag->getLattice();
      if (lattice) {
         MPoint a1, a2, a3;

         ewxTextCtrl *txt;
         ewxCheckBox *check;
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1X);
         a1.x(txt->getValueAsDouble());
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Y);
         a1.y(txt->getValueAsDouble());
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Z);
         a1.z(txt->getValueAsDouble());

         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2X);
         a2.x(txt->getValueAsDouble());
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Y);
         a2.y(txt->getValueAsDouble());
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Z);
         a2.z(txt->getValueAsDouble());

         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3X);
         a3.x(txt->getValueAsDouble());
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Y);
         a3.y(txt->getValueAsDouble());
         txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Z);
         a3.z(txt->getValueAsDouble());

         check = (ewxCheckBox*)FindWindow(ID_CHECKBOX_PBC_LOCK);
         bool lock = check->GetValue();

         WxVizToolFW &fw = getFW();
         PBCCmd *cmd = new PBCEditVectorsCmd("Edit Lattice Vectors", 
                                              &fw.getSceneGraph(), p_baseFrag);
         cmd->getParameter("a1x")->setDouble(a1.x());
         cmd->getParameter("a1y")->setDouble(a1.y());
         cmd->getParameter("a1z")->setDouble(a1.z());
         cmd->getParameter("a2x")->setDouble(a2.x());
         cmd->getParameter("a2y")->setDouble(a2.y());
         cmd->getParameter("a2z")->setDouble(a2.z());
         cmd->getParameter("a3x")->setDouble(a3.x());
         cmd->getParameter("a3y")->setDouble(a3.y());
         cmd->getParameter("a3z")->setDouble(a3.z());
         cmd->getParameter("lock")->setBoolean(lock);
         execute(cmd);

      }
   }
}

void PBC::replicate()
{
   int a,b,c;
   ewxSpinCtrl *spin;
   spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_XREP);
   a = spin->GetValue();
   spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_YREP);
   b = spin->GetValue();
   spin = (ewxSpinCtrl*)FindWindow(ID_SPINCTRL_PBC_ZREP);
   c = spin->GetValue();
   replicate(a,b,c);
}

void PBC::replicate(int a, int b, int c)
{
   if (p_baseFrag == 0) return;

   // Want to stick with the same base frag
   p_noStashFlag = true;


   // Clear existing system and use basefrag?
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   frag->resizeToUnitCell();
   /* This is too dependent upon having a good base frag
   frag->clear();
   *frag = *p_baseFrag;
   frag->touchNumbers();
   */

   WxVizToolFW &fw = getFW();
   PBCCmd *cmd = new PBCReplicateCmd("Replicate", &fw.getSceneGraph(), p_baseFrag);

   ewxTextCtrl *txt;

   double x,y,z;
   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1X);
   x = txt->getValueAsDouble();
   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Y);
   y = txt->getValueAsDouble();
   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A1Z);
   z = txt->getValueAsDouble();
   cmd->getParameter("x1")->setDouble(x);
   cmd->getParameter("y1")->setDouble(y);
   cmd->getParameter("z1")->setDouble(z);

   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2X);
   x = txt->getValueAsDouble();
   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Y);
   y = txt->getValueAsDouble();
   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A2Z);
   z = txt->getValueAsDouble();
   cmd->getParameter("x2")->setDouble(x);
   cmd->getParameter("y2")->setDouble(y);
   cmd->getParameter("z2")->setDouble(z);

   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3X);
   x = txt->getValueAsDouble();
   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Y);
   y = txt->getValueAsDouble();
   txt = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A3Z);
   z = txt->getValueAsDouble();
   cmd->getParameter("x3")->setDouble(x);
   cmd->getParameter("y3")->setDouble(y);
   cmd->getParameter("z3")->setDouble(z);

   cmd->getParameter("axis1")->setInteger(a);
   cmd->getParameter("axis2")->setInteger(b);
   cmd->getParameter("axis3")->setInteger(c);

   fw.execute(cmd);

   // Don't want to stash a new frag but must update the replication
   frag = getFW().getSceneGraph().getFragment();
   if (frag && p_baseFrag) {
      int na, nb, nc;
      LatticeDef *lattice = frag->getLattice();
      lattice->getReplicationFactors(na, nb, nc);

      lattice = p_baseFrag->getLattice();
      lattice->setReplicationFactors(na, nb, nc);
   }

   p_noStashFlag = false;

}

void PBC::OnTextctrlPbcA1xEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcA1yEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcA1zEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}


void PBC::OnTextctrlPbcA2xEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}


void PBC::OnTextctrlPbcA2yEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcA2zEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcA3xEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcA3yEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcA3zEnter( wxCommandEvent& event )
{
   vectorChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcAEnter( wxCommandEvent& event )
{
   //setA??
   unitCellChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcAlphaEnter( wxCommandEvent& event )
{
   unitCellChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcBEnter( wxCommandEvent& event )
{
   unitCellChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcBetaEnter( wxCommandEvent& event )
{
   unitCellChanged();
   event.Skip();
}

void PBC::OnTextctrlPbcCEnter( wxCommandEvent& event )
{
   unitCellChanged();
   event.Skip();
}


void PBC::OnTextctrlPbcGammaEnter( wxCommandEvent& event )
{
   unitCellChanged();
   event.Skip();
}

void PBC::OnSpinctrlPbcXrepUpdated( wxSpinEvent& event )
{
   enforceUniform(event.GetPosition());
   updateReplicateBtn(event.GetPosition(),-1,-1);
   event.Skip();
}

void PBC::OnSpinctrlPbcXrepTextUpdated( wxCommandEvent& event )
{
   //updateReplicateBtn(event.GetInt(),-1,-1);
   //updateReplicateBtn(-1,-1,-1);
   event.Skip();
}

void PBC::OnSpinctrlPbcYrepUpdated( wxSpinEvent& event )
{
   enforceUniform(event.GetPosition());
   updateReplicateBtn(-1,event.GetPosition(),-1);
   event.Skip();
}

void PBC::OnSpinctrlPbcYrepTextUpdated( wxCommandEvent& event )
{
   //updateReplicateBtn(-1,-1,-1);
   event.Skip();
}

void PBC::OnSpinctrlPbcZrepUpdated( wxSpinEvent& event )
{
   enforceUniform(event.GetPosition());
   updateReplicateBtn(-1,-1,event.GetPosition());
   event.Skip();
}

void PBC::OnSpinctrlPbcZrepTextUpdated( wxCommandEvent& event )
{
   //updateReplicateBtn(-1,-1,-1);
   event.Skip();
}

void PBC::OnPbcGenerateClick( wxCommandEvent& event )
{
   wxComboCtrl *cc = (wxComboCtrl*)FindWindow(ID_COMBO_SPACE_GROUP);
   string sym = cc->GetValue().ToStdString();
   //  A picked entry carries "(number, system)" after the name.
   sym = sym.substr(0, sym.find_first_of(" \t("));
   if (!PointGroup::isSpaceGroup(sym)) {
      wxLogWarning("You must specify a valid space group.");
   } else {
      // the cell as the chosen group's crystal system has it
      unitCellChanged(true);

      SGFragment *frag = getFW().getSceneGraph().getFragment();
      string origsym = frag->pointGroup();
      frag->pointGroup(sym);
      try {
         //TODO good threshold
         //SymmetryOps::generateLatticeFragment(*frag, 0.1);
         //frag->touch();
         //getFW().getSceneGraph().touchChemDisplay();
         WxVizToolFW &fw = getFW();
         Command *cmd = new PBCGenerateFragCmd("Generate from space group", &fw.getSceneGraph(), p_baseFrag);
         //TODO good threshold
         cmd->getParameter("threshold")->setDouble(0.1);
         fw.execute(cmd);
      } catch (EcceException& ex) {
         frag->pointGroup(origsym); // restore
         wxLogWarning("Unable to process space group.");
      }
   }

}

void PBC::OnButtonPbcReplicateClick( wxCommandEvent& event )
{
   wxBusyCursor busy;
   replicate();

   event.Skip();
}

void PBC::OnCheckboxPbcShowlatticeClick( wxCommandEvent& event )
{
   showLattice(event.IsChecked());
   event.Skip();
}

void PBC::OnChoicePbcSystemSelected( wxCommandEvent& event )
{
   keepSystem((CrystalSystem::System)event.GetSelection(), "");
   event.Skip();
}

void PBC::OnCheckboxPbcCenterClick( wxCommandEvent& event )
{
   center(event.IsChecked());

   event.Skip();
}

void PBC::center(bool docenter)
{
   // TODO this should be a command...
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   LatticeDef *lattice = frag->getLattice();
   lattice->setCentering(docenter);
   getFW().getSceneGraph().touchLattice();
   EventDispatcher::getDispatcher().publish(Event("GeomChange"));
}

void PBC::OnButtonPbcFoldClick( wxCommandEvent& event )
{
   WxVizToolFW &fw = getFW();
   PBCCmd *cmd = new PBCFoldCmd("Fold atoms into lattice", 
         &fw.getSceneGraph(), p_baseFrag);
   execute(cmd);

   event.Skip();
}

void PBC::OnButtonPbcSuperClick( wxCommandEvent& event )
{
   makeSuperLattice();
   event.Skip();
}

void PBC::makeSuperLattice()
{
   WxVizToolFW &fw = getFW();
   PBCCmd *cmd = new PBCSuperCmd("Make super lattice", 
         &fw.getSceneGraph(), p_baseFrag);
   execute(cmd);
}

void PBC::OnButtonPbcCreateClick( wxCommandEvent& event )
{
   SGFragment *frag = getFW().getSceneGraph().getFragment();
   if (frag->numAtoms() == 0) {
      wxLogWarning("Import or build a fragment first.");
   } else {
      WxVizToolFW &fw = getFW();
      Command *cmd = new PBCCreateCmd("Create default lattice", 
            &getFW().getSceneGraph());
      fw.execute(cmd);
   }

   event.Skip();
}

void PBC::OnButtonPbcDeleteClick( wxCommandEvent& event )
{
   WxVizToolFW &fw = getFW();
   Command *cmd = new PBCDeleteCmd("Delete lattice", 
         &fw.getSceneGraph(), p_baseFrag);
   fw.execute(cmd);

   event.Skip();
}

void PBC::OnButtonPbcRestoreClick( wxCommandEvent& event )
{

   Command *cmd = restoreUnitCell();
   delete cmd;
   //  The restored cell brings its own highlight; draw it.
   publishSelection();

   event.Skip();
}

void PBC::OnButtonPbcPrimitiveClick( wxCommandEvent& event )
{
   SGContainer &sg = getFW().getSceneGraph();
   const int before = PBCPrimitiveCmd::count(sg.getFragment());
   string message;
   if (before == 0) {
      message = "Primitive Cell needs atoms and a cell.";
   } else if (!PBCPrimitiveCmd::search(sg.getFragment()).smaller) {
      message = "This is already the smallest cell. Nothing was changed.";
   } else {
      const string group = sg.getFragment()->pointGroup();
      getFW().execute(new PBCPrimitiveCmd("Primitive Cell", &sg));
      updateSpaceGroup();
      p_undoneGroup = group;
      p_followedGroup = sg.getFragment()->pointGroup();
      message = "Primitive cell: " + std::to_string(before) + " -> "
              + std::to_string(PBCPrimitiveCmd::count(sg.getFragment()))
              + " atoms. The space group is now P1.";
   }
   //  Second line of the panel's own text, until the next change.
   showFormulaUnits();
   if (p_unitsText) {
      const wxString units = p_unitsText->GetValue();
      p_unitsText->SetValue(units.BeforeFirst('\n') + "\n" + message + "\n"
                            + units.AfterFirst('\n'));
   }
   event.Skip();
}

void PBC::OnCheckboxPbcUniformClick( wxCommandEvent& event )
{
   // No action - handled as spin controls change
   event.Skip();
}

void PBC::OnButtonPbcEquivrectClick( wxCommandEvent& event )
{
   WxVizToolFW &fw = getFW();
   PBCCmd *cmd = new PBCEquivRectCmd("Create equivalent rectangle", 
         &fw.getSceneGraph(), p_baseFrag);
   execute(cmd);

   event.Skip();
}


/**
 * ECCE_BUILDER_SCRIPT commands for this panel, each doing what the user's
 * click or Enter in the same control does:
 *   create | delete | fold | generate | unitcell | primitive   the buttons
 *   type Lattice|"Lattice Vectors"                 Cell Type:
 *   cell a b c alpha beta gamma                    the fields, each Enter
 *   system NAME [yes|no]                           Keep cell, and the answer
 *                                                  when the cell must change
 *   spacegroup NAME                                Sym. Group
 *   sites replace|remove|add|select|voids|fill k=v ...   the Sites fold
 *   info                                           what the panel shows
 */
string PBC::scriptCommand(const vector<string>& w)
{
   const string &what = w[0];
   wxCommandEvent btn(wxEVT_BUTTON);
   wxWindowID buttonId = 0;
   if (what == "create") buttonId = ID_BUTTON_PBC_CREATE;
   else if (what == "delete") buttonId = ID_BUTTON_PBC_DELETE;
   else if (what == "fold") buttonId = ID_BUTTON_PBC_FOLD;
   else if (what == "generate") buttonId = ID_PBC_GENERATE;
   else if (what == "unitcell") buttonId = ID_BUTTON_PBC_RESTORE;
   else if (what == "primitive") buttonId = ID_BUTTON_PBC_PRIMITIVE;
   if (buttonId) {
      wxWindow *b = FindWindow(buttonId);
      if (!b || !b->IsEnabled()) return what + ": button missing or disabled";
      btn.SetId(buttonId);
      btn.SetEventObject(b);
      GetEventHandler()->ProcessEvent(btn);
      return "";
   }
   if (what == "sites") {
      SGFragment *frag = getFW().getSceneGraph().getFragment();
      if (!p_siteBox || !frag || !frag->getLattice()) return "sites: no lattice";
      return p_siteBox->scriptCommand(vector<string>(w.begin() + 1, w.end()));
   }
   if (what == "type" && w.size() >= 2) {
      ewxChoice *choice = (ewxChoice*)FindWindow(ID_CHOICE_PBC_TYPE);
      string value = w[1];
      for (size_t i = 2; i < w.size(); i++) value += " " + w[i];
      if (!choice->SetStringSelection(value)) return "no cell type " + value;
      wxCommandEvent ev(wxEVT_CHOICE, ID_CHOICE_PBC_TYPE);
      ev.SetEventObject(choice);
      GetEventHandler()->ProcessEvent(ev);
      return "";
   }
   if (what == "replicate" && w.size() == 4) {
      int n[3];
      for (int i = 0; i < 3; i++) {
         n[i] = atoi(w[i + 1].c_str());
         if (n[i] < 1) return "replicate: factors must be 1 or more";
      }
      if (p_baseFrag == 0) refresh();   // as opening the panel does
      if (p_baseFrag == 0) return "replicate: no structure to replicate";
      replicate(n[0], n[1], n[2]);
      return "";
   }
   if (what == "cell" && w.size() == 7) {
      static const wxWindowID ids[6] = { ID_TEXTCTRL_PBC_A, ID_TEXTCTRL_PBC_B,
         ID_TEXTCTRL_PBC_C, ID_TEXTCTRL_PBC_ALPHA, ID_TEXTCTRL_PBC_BETA,
         ID_TEXTCTRL_PBC_GAMMA };
      for (int i = 0; i < 6; i++) {
         ewxTextCtrl *t = (ewxTextCtrl*)FindWindow(ids[i]);
         t->SetValue(w[i + 1]);
      }
      for (int i = 0; i < 6; i++) {
         wxCommandEvent ev(wxEVT_TEXT_ENTER, ids[i]);
         ev.SetEventObject(FindWindow(ids[i]));
         GetEventHandler()->ProcessEvent(ev);
      }
      return "";
   }
   if ((what == "center" || what == "showlattice") && w.size() == 2) {
      // Center Lattice / Show Lattice, ticked or cleared as a click does.
      SGFragment *frag = getFW().getSceneGraph().getFragment();
      const bool box = what == "showlattice" && getFW().getSceneGraph().frameBox();
      if (!box && (!frag || !frag->getLattice())) return what + ": no lattice";
      const wxWindowID id = what == "center" ? ID_CHECKBOX_PBC_CENTER
                                              : ID_CHECKBOX_PBC_SHOWLATTICE;
      wxCheckBox *tick = (wxCheckBox*)FindWindow(id);
      if (!tick) return what + ": no check box";
      tick->SetValue(w[1] == "on");
      wxCommandEvent ev(wxEVT_CHECKBOX, id);
      ev.SetEventObject(tick);
      ev.SetInt(w[1] == "on" ? 1 : 0);
      GetEventHandler()->ProcessEvent(ev);
      return "";
   }
   if ((what == "system" && (w.size() == 2 || w.size() == 3))
       || (what == "equal" && w.size() == 2)) {
      CrystalSystem::Cell cell;
      if (!latticeCell(cell)) return what + ": no lattice";
      CrystalSystem::System system = CrystalSystem::TRICLINIC;
      string answer = w.size() == 3 ? w[2] : "no";
      if (what == "equal") {
         //  The tick box of older versions; the angles stay as they are.
         cell = cellFromFields();
         if (w[1] == "on")
            system = CrystalSystem::fits(CrystalSystem::ORTHORHOMBIC, cell)
                   ? CrystalSystem::CUBIC : CrystalSystem::RHOMBOHEDRAL;
         answer = "yes";
      } else if (!CrystalSystem::fromName(w[1], system)) {
         return "system: no crystal system " + w[1];
      }
      if (keepSystem(system, answer) || w.size() == 3) return "";
      return "system: the cell is not " + w[1] + "; add yes to change it";
   }
   if (what == "spacegroup" && w.size() == 2) {
      wxComboCtrl *cc = (wxComboCtrl*)FindWindow(ID_COMBO_SPACE_GROUP);
      cc->SetValue(w[1]);
      return "";
   }
   if (what == "info") {
      SGFragment *frag = getFW().getSceneGraph().getFragment();
      LatticeDef *lattice = frag ? frag->getLattice() : 0;
      wxComboCtrl *cc = (wxComboCtrl*)FindWindow(ID_COMBO_SPACE_GROUP);
      ewxTextCtrl *a = (ewxTextCtrl*)FindWindow(ID_TEXTCTRL_PBC_A);
      fprintf(stderr, "PBC: lattice=%d atoms=%d a=%s spacegroup=%s system=%s\n",
              lattice != 0, frag ? (int)frag->numAtoms() : -1,
              a->GetValue().ToStdString().c_str(),
              cc->GetValue().ToStdString().c_str(),
              CrystalSystem::name(p_system));
      wxString text = p_unitsText ? p_unitsText->GetValue() : wxString();
      text.Replace("\n", " | ");
      fprintf(stderr, "PBC: text=%s\n", (const char*)text.utf8_str());
      return "";
   }
   return "unknown or malformed pbc command";
}
