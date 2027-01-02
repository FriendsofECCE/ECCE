#include <algorithm>
#include <cmath>
#include <iostream>
  using std::cout;
  using std::cerr;
  using std::endl;
#include <limits>
#include <memory>
#include <stdexcept>

#include <wx/link.h>
#include <wx/textctrl.h>

#include "util/InternalException.H"
#include "util/PreferenceLabels.H"
#include "util/Spectrum.H"
#include "util/NullPointerException.H"
#include "util/EventDispatcher.H"
#include "util/Event.H"
  using namespace ecce;

#include "tdat/PropVector.H"

#include "dsm/TGBSConfig.H"
#include "dsm/ICalculation.H"
#include "dsm/PropFactory.H"
#include "dsm/EDSIFactory.H"
#include "dsm/Resource.H"
#include "dsm/PeriodicCell.H"
#include "util/EcceURL.H"

#include "wxgui/ewxColor.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxStaticText.H"
#include "wxgui/ewxMessageDialog.H"
#include "wxgui/TreeListCtrl.H"
#include "wxgui/WxColorSchemeButton.H"

#include "inv/ChemKit/ChemColor.H"

#include "viz/CSLoadColorsCmd.H"

#include "wxviz/WxVizToolFW.H"

#include "MullikenPanel.H"
#include "OpenCalculationDialog.H"
#include "PropertyPanelFactory.H"

  using std::find;

//TODO
// Support labeling of selected atoms (low)
// Support units in the widget - could not do "Value\nunit"
// Support flexible width columns



/**
 * Small data class to keep track of the atom index associated with each
 * tree item.
 */
class AtomIndex : public wxTreeItemData 
{
   public:
      int p_index;
      AtomIndex(int index) : wxTreeItemData(), p_index(index) {;} 
};


// ----------------------------------------------------------------------------
static const int gslices = 20;


const wxWindowID MullikenPanel::IDTREELIST = wxNewId();


BEGIN_EVENT_TABLE( MullikenPanel, VizPropertyPanel )
    EVT_TREE_SEL_CHANGED(MullikenPanel::IDTREELIST,
                         MullikenPanel::OnTreeSelChanged)
END_EVENT_TABLE()


wxFORCE_LINK_THIS_MODULE(MullikenPanel)


IMPLEMENT_DYNAMIC_CLASS(MullikenPanel, VizPropertyPanel)


MullikenPanel::MullikenPanel()
  : VizPropertyPanel(),
    p_treelist(NULL),
    p_spectrum(NULL),
    p_minLabel(NULL),
    p_maxLabel(NULL),
    p_defRed(0),
    p_defGreen(0),
    p_defBlue(0),
    p_red(0),
    p_nColors(0),
    p_green(0),
    p_blue(0),
    p_internalSelect(false)
{
   subscribe();
}


MullikenPanel::MullikenPanel(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
  : VizPropertyPanel(),
    p_treelist(NULL),
    p_spectrum(NULL),
    p_minLabel(NULL),
    p_maxLabel(NULL),
    p_defRed(0),
    p_defGreen(0),
    p_defBlue(0),
    p_red(0),
    p_nColors(0),
    p_green(0),
    p_blue(0),
    p_internalSelect(false)
{
  Create(calculation, parent, id, pos, size, style, name);
  subscribe();
}


MullikenPanel::~MullikenPanel()
{
   unsubscribe();
   clean();

   if (p_defRed) { delete [] p_defRed; p_defRed = 0; }
   if (p_defGreen) { delete [] p_defGreen; p_defGreen = 0; }
   if (p_defBlue) { delete [] p_defBlue; p_defBlue = 0; }
}


void MullikenPanel::clean()
{
   if (p_red) { delete [] p_red; p_red = 0; }
   p_nColors = 0;
   if (p_green) { delete [] p_green; p_green = 0; }
   if (p_blue) { delete [] p_blue; p_blue = 0; }


}


bool MullikenPanel::Create(IPropCalculation *calculation,
        wxWindow *parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style,
        const wxString& name)
{
  if (!VizPropertyPanel::Create(calculation, parent, id, pos, size, style,
                                name)) {
    wxFAIL_MSG( wxT("MullikenPanel creation failed") );
    return false;
  }

  // One class serves every atomic-charge scheme (Mulliken, Loewdin, ...);
  // the descriptor entry that created us names the property it shows.
  p_key = "MULLIKEN";
  if (getDescription() && !getDescription()->properties.empty())
    p_key = *getDescription()->properties.begin();

  if (!GetSizer())
    SetSizer(new wxBoxSizer(wxVERTICAL));

  //
  // Create simple gui with a spectrum and a tree control
  //

  // Sizer for spectrum
  wxSizer *spectrumSizer = new wxBoxSizer(wxHORIZONTAL);
  GetSizer()->Add(spectrumSizer,0, wxALIGN_CENTER_HORIZONTAL|wxALL, 0);

  int max = 100;
  int step = max/gslices;
  vector<wxColour> colors;
  Spectrum s(1, max, gslices);
  float r,g,b;
  for (int x=1; x<max; x+=step) {
     s.getPosNegMidpointValue(x, r, g, b);
     colors.push_back(ewxColor(r, g, b));
  }

  p_spectrum = new WxColorSchemeButton(this, -1, wxDefaultPosition, wxSize(100,20));
  p_spectrum->addColors(colors);
  p_minLabel = new ewxStaticText(this, wxID_ANY, "-10.0");
  spectrumSizer->Add(p_minLabel,0,wxALIGN_CENTER_VERTICAL,1);
  spectrumSizer->Add(p_spectrum, 0, wxALIGN_CENTER_VERTICAL|wxALL, 0);
  p_maxLabel = new ewxStaticText(this, wxID_ANY, "10.0");
  spectrumSizer->Add(p_maxLabel,0,wxALIGN_CENTER_VERTICAL,1);


  wxSizer *treeSizer = new wxBoxSizer(wxHORIZONTAL);
  //GetSizer()->Add(treeSizer,0, wxALIGN_CENTER_HORIZONTAL|wxALL, 0);
  GetSizer()->Add(treeSizer,1, wxEXPAND|wxGROW|wxALL, 0);

  p_treelist = new ewxTreeListCtrl (this, IDTREELIST, wxDefaultPosition, wxDefaultSize, wxTR_TWIST_BUTTONS|wxTR_NO_LINES|wxTR_HIDE_ROOT|wxTR_FULL_ROW_HIGHLIGHT|wxTR_MULTIPLE);
  treeSizer->Add(p_treelist, 1,wxEXPAND|wxGROW|wxALL,1);

  // Create the columns
  p_treelist->AddColumn (_T(""), 12, wxALIGN_LEFT);
  p_treelist->SetColumnEditable (0, false);
  p_treelist->AddColumn (_T("#"), 25, wxALIGN_LEFT);
  p_treelist->SetColumnEditable (1, false);
  p_treelist->SetColumnAlignment (1, wxALIGN_LEFT);
  p_treelist->AddColumn (_T("Atom"), FromDIP(52), wxALIGN_LEFT);
  p_treelist->SetColumnEditable (2, false);
  p_treelist->SetColumnAlignment (1, wxALIGN_LEFT);
  //  Says what each value is: the atom's total or one of its shells.
  p_treelist->AddColumn (_T("Contribution"), 100, wxALIGN_LEFT);
  p_treelist->SetColumnEditable (2, false);
  p_treelist->SetColumnAlignment (2, wxALIGN_LEFT);
  p_treelist->AddColumn (_T("Value"), 100, wxALIGN_CENTER);
  p_treelist->SetColumnEditable (3, false);
  p_treelist->SetColumnAlignment (3, wxALIGN_CENTER);

  // Now the options to choose spectrum and assign charges
  wxSizer *optionsSizer = new wxBoxSizer(wxHORIZONTAL);
  GetSizer()->Add(optionsSizer,0, wxGROW|wxALL, 0);
  optionsSizer->AddSpacer(5);
  p_assign = new ewxButton(this,-1,"Assign Charges");
  optionsSizer->Add(p_assign,0,wxGROW|wxALL,0);

  std::unique_ptr<Fragment> frag(getCalculation() ? getCalculation()->fragment() : 0);
  if (frag && frag->getLattice()) {
    p_compare = new ewxButton(this, wxID_ANY, "Compare With...");
    p_compare->SetToolTip("Change of the charges from another calculation of the same framework");
    p_charges = new ewxButton(this, wxID_ANY, "Show Values");
    p_charges->Disable();
    optionsSizer->Add(p_compare, 0, wxGROW | wxLEFT, 5);
    optionsSizer->Add(p_charges, 0, wxGROW | wxLEFT, 5);
    p_changes = new wxTextCtrl(this, wxID_ANY, "", wxDefaultPosition, wxSize(-1, FromDIP(120)),
                               wxTE_MULTILINE | wxTE_READONLY | wxTE_DONTWRAP);
    p_changes->SetFont(wxFont(wxFontInfo().Family(wxFONTFAMILY_TELETYPE)));
    p_changes->Hide();
    GetSizer()->Insert(2, p_changes, 1, wxEXPAND | wxALL, 1);
    p_compare->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
      OpenCalculationDialog dlg(this);
      dlg.SetTitle("Charges relative to which calculation?");
      dlg.setServerChoice(getCalculation()->getURL().getParent().toString());
      if (dlg.ShowModal() == wxID_OK) compareWith(dlg.GetPath().ToStdString());
    });
    p_charges->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { showCharges(); });
  }

  fillUI();

  GetEventHandler()->Connect(p_assign->GetId(), wxEVT_COMMAND_BUTTON_CLICKED,
           wxCommandEventHandler(MullikenPanel::OnAssign));

  addEntryChoice();
  GetSizer()->Fit(this);
  GetSizer()->SetSizeHints(this);

  return true;
}

void MullikenPanel::eventMCB(const Event& event)
{
   string name = event.getName();
   string value = event.getValue();
   if (name == "SelectionChanged") {
      p_internalSelect = true;
      p_treelist->UnselectAll();
      wxTreeItemId root, item;
      wxTreeItemIdValue cookie;

      WxVizToolFW& fw = getFW();
      SGFragment *frag = fw.getSceneGraph().getFragment();

      root = p_treelist->GetRootItem();
      int row = 0;
      int index;
      wxString value;
      item = p_treelist->GetFirstChild(root,cookie);
      int numSel = frag->m_atomHighLight.size();
      // Horribly inefficient nested loop but should be small data sets
      for (; item.IsOk(); item=p_treelist->GetNextChild(root, cookie)) {
         value = p_treelist->GetItemText (item, 1);
         // Atom entries have a number in this column
         if (value != "") {
            sscanf(value.c_str(),"%d",&index);
            index--;  // count from 0
            for (int adx=0; adx<numSel; adx++) {
               if (frag->m_atomHighLight[adx] == index) {
                  // Sadly, the flag that should force addition to the
                  // selection doesn't seem to work so we only get one...
                  p_treelist->SelectItem(item); //,NULL,false);
                  p_treelist->EnsureVisible(item);
                  break;
               }
            }
            row++;
         }
      }

      p_internalSelect = false;
   }
}

void MullikenPanel::fillUI()
{

  p_treelist->DeleteRoot();        // Clear the tree

  wxTreeItemId root = p_treelist->AddRoot (_T("Root"));

  static const char *shells[] = {"s","p","d","f","g","h","i"};

  IPropCalculation *calc = getCalculation();
  ICalculation *icalc = dynamic_cast<ICalculation*>(calc);
  INTERNALEXCEPTION(icalc, "Cannot down cast to ICalucation");


  double min = std::numeric_limits<double>::max();
  double max = std::numeric_limits<double>::lowest();
  // Get the main property
  PropVector *vec =  (PropVector*) calc->getProperty(p_key);
  if (vec != (PropVector*)0) {

     // Get unit information
     const Property_Ref *propRef = PropFactory::getPropRef(vec->type());
     string unit;
     if (propRef != (Property_Ref*)0) {
        unit = vec->units();
        if (unit != "") unit = "\n" + unit;
     }
     int nRows = vec->rows();

     SGFragment *frag = getFW().getSceneGraph().getFragment() ;
     if (frag) {

        // Get the shell charges and basis info if the shel charges exist
        PropVector *svec = (p_key == "MULLIKEN") ?
           (PropVector*) calc->getProperty("MLKNSHELL") : (PropVector*)0;
        TGBSConfig *config = (TGBSConfig*)0;
        if (svec) {
           // Need the basis set too
           config = icalc->gbsConfig();
           // The following are for the rare cases where we have data but for
           // some reason (import) not a valid basis set.
           if (config && config->isEmpty()) config = 0;
        }


        string sym, symLabel;
        int sidx=0;   // shell counter
        wxTreeItemId myparent;
        wxTreeItemId item;
        int currow = 0;
        nRows = std::min(nRows, (int)frag->numAtoms());
        for (int idx=0; idx<nRows; idx++) {             // loop over atoms
           sym = frag->atomRef(idx)->atomicSymbol();
           symLabel = sym;
            // Treat atom as Bq if it is a fixed point charge
           if (frag->atomRef(idx)->getBehaviorType() == TAtm::POINT) {
              symLabel = sym;
              sym = "Bq";
              symLabel = sym + symLabel;
           }

           // This part does the total charge on an atom
           item = p_treelist->AppendItem (root, wxString::Format (_T("%d"), currow++),-1,-1,new AtomIndex(idx));
           double value = vec->value(idx);
           if (value > max) max = value;
           if (value < min) min = value;
           p_treelist->SetItemText (item, 1, wxString::Format (_T("%d"), idx+1));
           p_treelist->SetItemText (item, 2, symLabel.c_str());
           p_treelist->SetItemText (item, 3, p_key == "MULLIKEN" ? "total atomic" : "atomic");
           p_treelist->SetItemText (item, 4, wxString::Format (PrefLabels::DOUBLEFORMAT, value));


           // This part does shell charges
           // must have the gbsconfig to display the shell charges
           if (config) {
              myparent = item;
              vector<const TGaussianBasisSet*> gbss =
                 config->getGBSList(sym);
              vector<TGaussianBasisSet::AngularMomentum> funcTypes;

              vector <const TGaussianBasisSet*>::const_iterator gbscurs ;
              for (gbscurs=gbss.begin(); gbscurs!= gbss.end(); gbscurs++) {
                 const TGaussianBasisSet* gbs = *gbscurs ;

                 int numContractedSets = gbs->num_contracted_sets(sym.c_str());

                 // For each contracted basis set:
                 for (int ics=0; ics<numContractedSets; ics++) {

                    // funcTypes: rf. ChemTypes.h enum: s_shell,p_shell, etc.
                    funcTypes = gbs->func_types(sym.c_str(),ics);
                    gbs->func_types(sym.c_str(),ics);
                    int numFuncTypes = funcTypes.size();
                    for (int fdx=0; fdx<numFuncTypes; fdx++) {
                       value = svec->value(sidx);
                       // Don't include these in min/max
                       //if (value > max) max = value;
                       //if (value < min) min = value;
                       item = p_treelist->AppendItem (myparent, wxString::Format (_T("%d"), currow++),-1,-1,new AtomIndex(idx));
                       p_treelist->SetItemText (item, 1, _T(""));
                       p_treelist->SetItemText (item, 2, _T(""));
                       p_treelist->SetItemText (item, 3, shells[funcTypes[fdx]]);
                       p_treelist->SetItemText (item, 4, wxString::Format (PrefLabels::DOUBLEFORMAT, value));

                       sidx++;
                    }

                 }
              }
           } else {
              //No config or no Mulliken Shell charges
           }

        }

        // Sometimes especially with two atoms, we found the charges on both
        // atoms to be the same.  Sometimes they were both 0 and it crashed.
        // So here we try to do something simple to ensure that min
        // and max are never the same.
        if (min == max) {
           if (min == 0.) {
              max = 1.0;
           } else {
              if (max < 0. ) {
                 max = 0.;
              } else {
                 min = 0.;
              }
           }
        }

        // This code used to be in the CSpectrum teleuse widget
        // when POSBEGSPECTRUM was used
        if (min > 0) min = 0.0;
        if (-min < max) min = -max;
        if (max < 0) max = 0.0;
        if (max < -min) max = -min;
        //  A scale of a few millionths (C2, F2: rounding left +-2e-6) paints
        //  one atom full red and the other full blue, a polar bond where
        //  there is none.  Below 0.01 e nothing is chemically charged.
        const double s_minSpan = 0.01;
        if (max < s_minSpan) { max = s_minSpan; min = -s_minSpan; }


        setSpectrumRange(min,max);
        computeColors(vec, min, max);

        // This is just a double check on our data sets
        if (svec && sidx!=svec->rows()) {
           cerr << "Number of shell charges doesn't match basis set" << endl;
        }


     }
   }

}

void MullikenPanel::setSpectrumRange(double min,double max)
{

   p_minLabel->SetLabel(wxString::Format (_T("% .3lf"), min));
   p_maxLabel->SetLabel(wxString::Format (_T("% .3lf"), max));
}

void MullikenPanel::computeColors(const PropVector *vec, double min, double max)
{
   clean();

   if (vec) {
      double val;

      int nRows = vec->rows();
      p_red = new float[nRows];
      p_green = new float[nRows];
      p_blue = new float[nRows];
      p_nColors = nRows;


      Spectrum s(min, max, gslices);
      float red,green,blue;
      for (int idx=0; idx<nRows; idx++) {
         val = vec->value(idx);

         s.getPosNegMidpointValue(val, red, green, blue);

         p_red[idx] = red;
         p_green[idx] = green;
         p_blue[idx] = blue;

      }
   }

}


/**
 * Pull in existing color scheme so we can restore it later when we concede
 * control.
 */
void MullikenPanel::saveColorTable()
{
   if (p_defRed == (float*)0) {
      p_defRed = new float[::TPTnumAtoms];
      p_defGreen = new float[::TPTnumAtoms];
      p_defBlue = new float[::TPTnumAtoms];

      ChemColor *colors = getFW().getSceneGraph().getColorNode();
      for (int idx=0; idx<TPTnumAtoms; idx++) {
         const SbColor& cvec = colors->atomColor[idx];
         p_defRed[idx] = cvec[0];
         p_defGreen[idx] = cvec[1];
         p_defBlue[idx] = cvec[2];
      }
   }
}


void MullikenPanel::restoreColorTable()
{
   if (p_defRed) {
      WxVizToolFW& fw = getFW();
      Command *cmd = new CSLoadColorsCmd("Restore Color", &fw.getSceneGraph());

      for (int idx=0; idx<TPTnumAtoms; idx++) {
         cmd->getParameter("atomIdx")->setInteger(idx);
         cmd->getParameter("red")->setDouble(p_defRed[idx]);
         cmd->getParameter("green")->setDouble(p_defGreen[idx]);
         cmd->getParameter("blue")->setDouble(p_defBlue[idx]);
         fw.execute(cmd, true);
      }

      //  The table and the binding change together, then one paint: a
      //  paint per entry drew the atoms per-atom from a half-restored
      //  element table (atom 0 in entry 0's pale salmon), and that frame
      //  stayed up while the next panel was built (#258).
      fw.getSceneGraph().getColorNode()->atomColorBinding.setValue(
            ChemColor::ATOM_PER_ATOM_INDEXED);
      fw.getViewer().refreshRenderArea();
   }
}


void MullikenPanel::setColorTable()
{
   //  Never paint the atoms without first recording what they looked
   //  like.  restoreColorTable() is a no-op while nothing has been
   //  saved, so any path that reached here without a preceding
   //  saveColorTable() -- the spectrum-column choice, the colour toggle
   //  -- left the molecule permanently wearing this panel's colours,
   //  with losing focus unable to undo it.  saveColorTable() only ever
   //  saves once, so calling it here costs nothing (#83).
   saveColorTable();
   WxVizToolFW& fw = getFW();
   Command *cmd = new CSLoadColorsCmd("Set Color", &fw.getSceneGraph());

   SGFragment *frag = getFW().getSceneGraph().getFragment() ;

   //  The charges and the structure can differ in length (atoms added
   //  after the run); colour only the atoms both have.
   int nAtoms = std::min((int)frag->numAtoms(), p_nColors);
   for (int idx=0; idx<nAtoms; idx++) {
      cmd->getParameter("atomIdx")->setInteger(idx);
      cmd->getParameter("red")->setDouble(p_red[idx]);
      cmd->getParameter("green")->setDouble(p_green[idx]);
      cmd->getParameter("blue")->setDouble(p_blue[idx]);
      fw.execute(cmd, true);
   }
   //  As in restoreColorTable(): no frame between the colours and the
   //  binding, or it shows element colours with some atoms recoloured.
   fw.getSceneGraph().getColorNode()->atomColorBinding.setValue(ChemColor::ATOM_PER_ATOM);
   fw.getViewer().refreshRenderArea();
}


void MullikenPanel::OnTreeSelChanged( wxTreeEvent& event )
{
   if (p_internalSelect) return;

   vector<int> atoms, bonds;
   wxArrayTreeItemIds selections;
   int cnt = p_treelist->GetSelections(selections);
   for (int idx=0; idx< cnt; idx++) {
      AtomIndex * data = (AtomIndex*)p_treelist->GetItemData(selections.Item(idx));
      // Might be more overhead than its worth - not sure what duplicates do
      // to set selection commands.
      if (find(atoms.begin(), atoms.end(), data->p_index) == atoms.end()) {
         atoms.push_back(data->p_index);
      }
   }
   selectCommand(atoms,bonds);
}


void MullikenPanel::receiveFocus()
{

   saveColorTable();
   setColorTable();
}


void MullikenPanel::loseFocus()
{
   restoreColorTable();
}


bool MullikenPanel::compareWith(const string& url)
{
   using namespace periodicparts;
   if (!p_changes) return false;
   showCharges();
   string words;
   bool good = false;
   try {
      Resource *chosen = EDSIFactory::getResource(EcceURL(url));
      IPropCalculation *other = dynamic_cast<IPropCalculation*>(chosen);
      if (!other) throw std::runtime_error("The chosen item is not a calculation.");
      const Cell a = storedCell(other, p_key), b = storedCell(getCalculation(), p_key);
      const Difference d = chargeDifference(a, b, 0.8);
      words = "A: " + chosen->getName() + "\nB: this calculation\n" + text(d, a, b);
      good = d.problem.empty();
      if (good) {
         double top = 0;
         for (const Pair& p : d.pairs) top = std::max(top, std::fabs(p.change));
         top = std::max(top, 0.001);
         clean();
         p_nColors = (int)b.atoms.size();
         p_red = new float[p_nColors];
         p_green = new float[p_nColors];
         p_blue = new float[p_nColors];
         // Atoms without a partner have no change; grey keeps them apart from "unchanged".
         std::fill(p_red, p_red + p_nColors, 0.45f);
         std::fill(p_green, p_green + p_nColors, 0.45f);
         std::fill(p_blue, p_blue + p_nColors, 0.45f);
         Spectrum s(-top, top, gslices);
         for (const Pair& p : d.pairs) s.getPosNegMidpointValue(p.change, p_red[p.b], p_green[p.b], p_blue[p.b]);
         setSpectrumRange(-top, top);
         // Colours of a panel without the viewer would stay after it is closed.
         if (hasFocus()) setColorTable();
         else setFocus(true);
      }
   } catch (const std::exception& e) {
      words = e.what();
   }
   p_changes->ChangeValue(wxString::FromUTF8(words.c_str()));
   p_changes->Show();
   GetSizer()->Show(p_treelist->GetContainingSizer(), !good, true);
   p_charges->Enable();
   Layout();
   return good;
}


void MullikenPanel::showCharges()
{
   if (!p_changes || !p_changes->IsShown()) return;
   p_changes->Hide();
   GetSizer()->Show(p_treelist->GetContainingSizer(), true, true);
   p_charges->Disable();
   p_treelist->DeleteRoot();
   fillUI();
   if (hasFocus()) setColorTable();
   Layout();
}


string MullikenPanel::comparison() const
{
   return p_changes && p_changes->IsShown() ? string(p_changes->GetValue().utf8_str()) : string();
}


void MullikenPanel::OnAssign(wxCommandEvent& event)
{
   SGFragment *frag = getFW().getSceneGraph().getFragment() ;
   vector<TAtm*> *atoms = frag->atoms();
   TAtm *atom;

   IPropCalculation *pcalc = getCalculation();
   PropVector *vec =  (PropVector*) pcalc->getProperty(p_key);
   if (vec != (PropVector*)0) {
     int nRows = std::min(vec->rows(), (int)atoms->size());
     for (int idx=0; idx<nRows; idx++) {
       atom = (*atoms)[idx];
       atom->partialCharge(vec->value(idx));
     }

     // Now save it - maybe later we should only allow this if the calc
     // has been reset?
     ICalculation *calc = dynamic_cast<ICalculation*>(pcalc);
     NULLPOINTEREXCEPTION(calc,"Unable to downcast to ICalculation");
     if (calc) {
       ResourceDescriptor::RUNSTATE state = calc->getState();
       if (calc->fragment(frag)) {
          calc->setState(state);

         // Not exactly the right event but forces atom table to refresh
         EventDispatcher::getDispatcher().publish(Event("StepChange"));
       } else {
          wxString msg = "Unable to save partial charges: ";
          msg += calc->messages();
          ewxMessageDialog dlg(this, msg, "ECCE Error",wxOK|wxICON_EXCLAMATION);
          (void)dlg.ShowModal();
          dlg.Destroy();
       }
     }
   }
}


