#include <wx/wrapsizer.h>
#include <cmath>
#include <iostream>
  using std::cout;
  using std::endl;

#include "wx/gbsizer.h"
#include "wx/tglbtn.h"
#include "wx/fileconf.h"

#include "util/Event.H"
#include "util/EventDispatcher.H"
#include "util/StringConverter.H"

#include "tdat/TBond.H"

#include "viz/AtomMoveCmd.H"
#include "viz/CleanCmd.H"
#include "viz/DeleteCmd.H"
#include "viz/HydrogensCmd.H"
#include "viz/RmHydrogensCmd.H"

#include "wxgui/CleanParameters.H"
#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxBitmapButton.H"
#include "wxgui/ewxButton.H"
#include "wxgui/ewxProgressDialog.H"
#include "wxgui/ImageDropDown.H"
#include "wxgui/PerTabPanel.H"
#include "wxgui/TearableContent.H"

#include "wxviz/ViewerEvtHandler.H"

#include "MiniPerTab.H"
#include "ElementChooser.H"


// Jmol's element colours: a small chip next to the symbol keeps the colour
// as an identifier while the button itself stays the theme's own.
static const struct { const char* sym; unsigned rgb; } JMOL[] = {
  {"H",0xFFFFFF},{"Li",0xCC80FF},{"B",0xFFB5B5},{"C",0x909090},
  {"N",0x3050F8},{"O",0xFF0D0D},{"F",0x90E050},{"Na",0xAB5CF2},
  {"Mg",0x8AFF00},{"Al",0xBFA6A6},{"Si",0xF0C8A0},{"P",0xFF8000},
  {"S",0xFFFF30},{"Cl",0x1FF01F},{"K",0x8F40D4},{"Ca",0x3DFF00},
  {"Ti",0xBFC2C7},{"Cr",0x8A99C7},{"Mn",0x9C7AC7},{"Fe",0xE06633},
  {"Co",0xF090A0},{"Ni",0x50D050},{"Cu",0xC88033},{"Zn",0x7D80B0},
  {"Br",0xA62929},{"Ag",0xC0C0C0},{"I",0x940094},{"Pt",0xD0D0E0},
  {"Au",0xFFD123},
};

static wxBitmap elementChip(const wxString& sym, const wxColour& fallback,
                            double scale)
{
  wxColour c = fallback;
  for (size_t i = 0; i < WXSIZEOF(JMOL); i++)
    if (sym == JMOL[i].sym)
      c = wxColour((JMOL[i].rgb >> 16) & 255, (JMOL[i].rgb >> 8) & 255,
                   JMOL[i].rgb & 255);
  const int n = wxMax(8, int(12 * scale + 0.5));
  const double r = n / 2.0;
  wxImage img(n, n);
  img.InitAlpha();
  // A darker rim of the same hue so white and yellow chips stay visible.
  const int rr = c.Red() * 6 / 10, rg = c.Green() * 6 / 10,
            rb = c.Blue() * 6 / 10;
  for (int y = 0; y < n; y++)
    for (int x = 0; x < n; x++) {
      double dx = x + 0.5 - r, dy = y + 0.5 - r;
      double d = sqrt(dx * dx + dy * dy);
      double a = wxMax(0.0, wxMin(1.0, r - d + 0.5));
      double rim = wxMax(0.0, wxMin(1.0, d - (r - 1.2 * scale)));
      img.SetRGB(x, y, int(c.Red() * (1 - rim) + rr * rim),
                 int(c.Green() * (1 - rim) + rg * rim),
                 int(c.Blue() * (1 - rim) + rb * rim));
      img.SetAlpha(x, y, (unsigned char)(a * 255));
    }
  wxBitmap bmp(img);
  bmp.SetScaleFactor(scale);
  return bmp;
}

IMPLEMENT_DYNAMIC_CLASS( MiniPerTab, ewxPanel )

/*!
 * MiniPerTab event table definition
 */
BEGIN_EVENT_TABLE( MiniPerTab, ewxPanel )
  EVT_TOGGLEBUTTON(ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(1+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(2+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(3+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(4+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(5+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(6+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(7+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(8+ID_ELT_BASE, MiniPerTab::OnElementClick)
  EVT_TOGGLEBUTTON(9+ID_ELT_BASE, MiniPerTab::OnElementClick)
  // EVT_BUTTON(ViewerEvtHandler::ID_ADD_H, MiniPerTab::OnAddhClick)
  // EVT_BUTTON(ViewerEvtHandler::ID_DEL_H, MiniPerTab::OnRemovehClick)
  // EVT_BUTTON(ViewerEvtHandler::ID_CLEAN_COORD, MiniPerTab::OnCleanClick)
  EVT_BUTTON(wxID_REMOVE, MiniPerTab::OnRemoveClick)
  EVT_BUTTON(ID_SHOW_TABLE, MiniPerTab::OnMoreClick)
  EVT_COMBOBOX(ID_BOND_SEL, MiniPerTab::OnBondSel)
  EVT_COMBOBOX(ID_SHAPE_SEL, MiniPerTab::OnShapeSel)
  //  EVT_CHILD_FOCUS(MiniPerTab::OnChildFocus)
END_EVENT_TABLE()

MiniPerTab::MiniPerTab( ) : Listener("MiniPerTab")
{
  p_sizer = 0;
  p_gridSizer = 0;
}


MiniPerTab::MiniPerTab( wxWindow* parent, wxWindowID id, const wxPoint& pos,
                        const wxSize& size, long style )
  : Listener("MiniPerTab")
{
  subscribe();

  static const char *const start[NUM_ELT_BTN] = {
    "H", "C", "N", "O", "F", "Si", "P", "S", "Cl", "Na"};
  for (int i = 0; i < NUM_ELT_BTN; ++i) p_elements[i] = start[i];

  p_replaceIndex = ELT_FIRST_REPLACEABLE;

  Create(parent, id, pos, size, style);
}


MiniPerTab::~MiniPerTab()
{
  unsubscribe();
}


/**
 * MiniPerTab creator
 */
bool MiniPerTab::Create( wxWindow* parent, wxWindowID id, const wxPoint& pos,
                         const wxSize& size, long style )
{

  ewxPanel::Create(parent, id, pos, size, style);

  CreateControls();
  GetSizer()->Fit(this);
  GetSizer()->SetSizeHints(this);
  Centre();
  return true;
}


/**
 * Control creation for MiniPerTab
 */
void MiniPerTab::CreateControls()
{
  p_sizer = new wxBoxSizer(wxVERTICAL);
  SetSizer(p_sizer);

  p_gridSizer = new wxFlexGridSizer(5, 0, 0);
  p_sizer->Add(p_gridSizer, 0, wxEXPAND|wxLEFT|wxRIGHT|wxTOP, 2);

  // Add H / Del H / Clean go on their own row now, split from the bond
  // and shape selectors below -- keeping all five together on one row
  // made this the pane's widest row once the element grid below was
  // tightened up, defeating the point of tightening it.
  wxWrapSizer * htopSizer = new wxWrapSizer(wxHORIZONTAL);
  wxBoxSizer * hSizer = new wxBoxSizer(wxHORIZONTAL);

  // wxDefaultSize + wxBU_EXACTFIT, not a hardcoded wxSize(48,24) -- the
  // same GTK3 theme padding problem the element buttons have (see
  // setElements() below): a fixed pixel size can be too small for the
  // label to fit under this theme, where letting the button size itself
  // cannot.
  ewxButton * btn = new ewxButton(this, ViewerEvtHandler::ID_ADD_H,
                                  "Add H", wxDefaultPosition, wxDefaultSize,
                                  wxBU_EXACTFIT);
  htopSizer->Add(btn, 0, wxCENTER|wxALL, 2);
  Connect(ViewerEvtHandler::ID_ADD_H, wxEVT_COMMAND_BUTTON_CLICKED,
          wxCommandEventHandler(MiniPerTab::OnAddhClick));

  btn = new ewxButton(this, ViewerEvtHandler::ID_DEL_H,
                      "Del H", wxDefaultPosition, wxDefaultSize,
                      wxBU_EXACTFIT);
  htopSizer->Add(btn, 0, wxCENTER|wxALL, 2);
  Connect(ViewerEvtHandler::ID_DEL_H, wxEVT_COMMAND_BUTTON_CLICKED,
          wxCommandEventHandler(MiniPerTab::OnRemovehClick));

  ewxBitmapButton *clean = new ewxBitmapButton(this,
          ViewerEvtHandler::ID_CLEAN_COORD,
          ewxBitmap("clean.png", wxBITMAP_TYPE_PNG));
  htopSizer->Add(clean, 0, wxCENTER|wxALL, 2);
  Connect(ViewerEvtHandler::ID_CLEAN_COORD, wxEVT_COMMAND_BUTTON_CLICKED,
          wxCommandEventHandler(MiniPerTab::OnCleanClick));

  //  Clean is the instant force field; Refine asks the optimiser a code
  //  pack declares (Builder::startRefine).
  p_refineButton = new ewxButton(this, ID_REFINE, "Refine", wxDefaultPosition,
                                 wxDefaultSize, wxBU_EXACTFIT);
  htopSizer->Add(p_refineButton, 0, wxCENTER|wxALL, 2);
  p_refineButton->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
    if (p_refineHandler) p_refineHandler();
  });

  //  Same row: Delete, and the periodic table for an element none of the
  //  buttons has.
  ewxButton *del = new ewxButton(this, wxID_REMOVE, "Delete",
                                 wxDefaultPosition, wxDefaultSize,
                                 wxBU_EXACTFIT);
  htopSizer->Add(del, 0, wxCENTER|wxALL, 2);
  ewxButton *table = new ewxButton(this, ID_SHOW_TABLE, wxEmptyString,
                                   wxDefaultPosition, wxDefaultSize,
                                   wxBU_EXACTFIT);
  table->SetBitmap(ewxBitmap::colorIcon("svg/candidates/e/periodic.svg", wxSize(20, 20)));
  table->SetToolTip(_("Periodic table: choose any element"));
  htopSizer->Add(table, 0, wxCENTER|wxALL, 2);

  wxArrayString shapeLabels;
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::lone) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::terminal) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::linear) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::bent) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::trigonalPlanar) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::pyramidal) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::tetrahedral) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::squarePlanar) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::trigonalBipyramidal) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::squarePyramidal) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::octahedral) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::cubic) );
  shapeLabels.Add( ShapeData::shapeToString(ShapeData::decahedral) );

  wxArrayString shapeImages;
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::lone) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::terminal) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::linear) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::bent) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::trigonalPlanar) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::pyramidal) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::tetrahedral) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::squarePlanar) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::trigonalBipyramidal) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::squarePyramidal) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::octahedral) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::cubic) );
  shapeImages.Add( ShapeData::shapeToImage(ShapeData::decahedral) );

  p_shapes = new ImageDropDown(this, ID_SHAPE_SEL, wxEmptyString,
                               wxDefaultPosition, wxSize(-1, 32),
                               shapeLabels, shapeImages,
                               wxSize(24, 24),
                               wxCB_READONLY);//|wxODCB_DCLICK_CYCLES);
  p_shapes->SetSelection(6);
  p_shapes->SetMinSize(wxSize(p_shapes->GetMinSize().x + 12, -1));


  //  The bond kind, with its name: choosing one enters Bond mode, where two
  //  clicks join atoms (#439: no orders, only covalent or metal-pi).
  wxArrayString bondLabels, bondImages;
  bondLabels.Add("Covalent");
  bondLabels.Add("Metal-pi");
  bondImages.Add(TBond::orderToImage(TBond::Single));
  bondImages.Add(TBond::orderToImage(TBond::Metal));
  p_bonds = new ImageDropDown(this, ID_BOND_SEL, wxEmptyString,
                              wxDefaultPosition, wxSize(-1, 32),
                              bondLabels, bondImages, wxSize(24, 24),
                              wxCB_READONLY);
  p_bonds->SetSelection(0);
  // The control's own estimate leaves the longest name touching the arrow.
  p_bonds->SetMinSize(wxSize(p_bonds->GetMinSize().x + 12, -1));
  p_bonds->SetToolTip("Bond type made in Bond mode; choosing one enters "
                      "Bond mode: click an atom, then Shift+click the second to bond them");
  hSizer->Add(p_bonds, 0, wxALIGN_BOTTOM|wxLEFT|wxRIGHT|wxBOTTOM, 2);
  p_shapes->SetToolTip("Coordination geometry of atoms added in Build mode");
  hSizer->Add(p_shapes, 0, wxALIGN_BOTTOM|wxLEFT|wxRIGHT|wxBOTTOM, 2);

  p_sizer->Add(htopSizer, 0, wxEXPAND|wxLEFT|wxRIGHT|wxTOP, 2);
  p_sizer->Add(hSizer, 0, wxEXPAND|wxLEFT|wxRIGHT|wxBOTTOM, 2);

  setElements();
  //  p_sizer->AddSpacer(10);
}


void MiniPerTab::restoreSettings(wxConfigBase * config)
{
  // A new key group: the 12-button lists of older versions are not read.
  for (int i=ELT_FIRST_REPLACEABLE; i<NUM_ELT_BTN; ++i) {
    wxString elt;
    config->Read("/MiniPerTab10/"+StringConverter::toString(i), &elt,
                 p_elements[i].c_str());
    p_elements[i] = elt.c_str();
  }
  setElements();
}


void MiniPerTab::saveSettings(wxConfigBase * config)
{
  for (int i=ELT_FIRST_REPLACEABLE; i<NUM_ELT_BTN; ++i) {
    config->Write("/MiniPerTab10/"+StringConverter::toString(i), wxString(p_elements[i]));
  }
}


void MiniPerTab::setElements()
{
  p_gridSizer->Clear(true);

  // Once the Builder has moved this panel's controls into its scroll window,
  // new controls must be children of that window: as siblings they sit
  // beneath it on MSW and never receive a mouse click.
  wxWindow *owner = this;
  for (wxWindow *child : GetChildren()) {
    if (child->GetName() == "ecceToolScroll") owner = child;
  }

  TPerTab pertab;
  Preferences prefs("PerTable");
  string color;

  // Create all ten element toggle buttons first (not yet placed in the
  // grid), size them uniformly from their own content, then lay out the
  // grid. wxBU_EXACTFIT (replacing the old wxSize(28,24)/wxDefaultSize
  // guess -- see the earlier note about "Negative content width" GTK
  // warnings) lets each button report an honest best size instead of the
  // GTK3 theme's ~80px default button width, which is what was
  // widening the whole pane past the dock. Sizing every button to the
  // largest of the twelve keeps the grid regular rather than ragged
  // (a "Cl" button noticeably wider than an "H" one); clamping width to
  // at least height keeps each one roughly square rather than a thin
  // postage stamp.
  int index;
  for (index = 0; index < NUM_ELT_BTN; ++index) {
    p_eltBtns[index] = new wxToggleButton(owner, index+ID_ELT_BASE,
                                          p_elements[index],
                                          wxDefaultPosition, wxDefaultSize,
                                          wxBU_EXACTFIT);
    ewxColor col;
    if (prefs.getString(p_elements[index]+".Color", color))
      col = ewxColor(color);
    else
      col = ewxColor(pertab.color(pertab.atomicNumber(p_elements[index])));
    p_eltBtns[index]->SetBitmap(elementChip(p_elements[index], col,
                                            GetContentScaleFactor()));
    p_eltBtns[index]->SetBitmapPosition(wxLEFT);
    if (p_elements[index] == "X")
      p_eltBtns[index]->SetToolTip(_("Dummy atom: no electrons, no basis "
                                     "set; for constraints"));
  }

  wxSize uniform(0, 0);
  for (index = 0; index < NUM_ELT_BTN; ++index) {
    const wxSize best = p_eltBtns[index]->GetBestSize();
    if (best.x > uniform.x) uniform.x = best.x;
    if (best.y > uniform.y) uniform.y = best.y;
  }
  if (uniform.x < uniform.y) {
    uniform.x = uniform.y;
  }
  for (index = 0; index < NUM_ELT_BTN; ++index) {
    p_eltBtns[index]->SetMinSize(uniform);
  }

  //  Five per row, in order.
  for (index = 0; index < NUM_ELT_BTN; ++index)
    p_gridSizer->Add(p_eltBtns[index], 0, wxALL, 2);

  // Check the default Carbon button
  p_eltBtns[1]->SetValue(true);
  Layout();
}


void MiniPerTab::eventMCB(const Event& event)
{
   string name = event.getName();
   string value = event.getValue();

   if (name == "ElementChanged") {
     onElementChanged(value);
   }
   else if (name == "BondChanged") {
     p_bonds->SetSelection(TBond::strToOrder(value) == TBond::Metal ? 1 : 0);
   }
   else if (name == "ShapeChanged") {
     p_shapes->SetStringSelection(value);
     p_shapes->SetFocus();
   }
}


void MiniPerTab::OnAddhClick(wxCommandEvent &event)
{
  ViewerEvtHandler::addHydrogens(getFW());
}


void MiniPerTab::OnRemovehClick(wxCommandEvent &event)
{
  WxVizToolFW& fw = getFW();
  SGContainer& sg = fw.getSceneGraph();
  Command *cmd = new RmHydrogensCmd("Remove Hydrogens", &sg);
  fw.execute(cmd);
}


void MiniPerTab::OnCleanClick(wxCommandEvent &event)
{
   WxVizToolFW& fw = getFW();
   SGContainer& sg = fw.getSceneGraph();
   SGFragment *frag = sg.getFragment();

   string msg = "To restrict the clean,\nselect atoms before invoking clean";
   // The above message makes the dialog soooo wide so forget it
   msg = "";
   ewxProgressDialog *dlg = 0;
   
   // Try to avoid flashing a dialog
   if (frag->numAtoms() > 10) {
      dlg = new ewxProgressDialog ("ECCE Force Field Clean",msg.c_str(),1000,0, wxPD_AUTO_HIDE|wxPD_CAN_ABORT|wxPD_ELAPSED_TIME|wxPD_SMOOTH);
      dlg->Show();
   }

   Command *cmd = new CleanCmd("Force Field Clean", &sg, dlg);
   CleanParameters *params = new CleanParameters(this);
   cmd->getParameter("iterations")->setInteger(params->getMaxIterations());
   cmd->getParameter("nonBondCutoff")->setDouble(params->getForceCutoff());
   cmd->getParameter("convergence")->setDouble(params->getConvergence());

   // This could result in a CancelException
   fw.execute(cmd);

   if (dlg) dlg->Destroy();
}


void MiniPerTab::OnRemoveClick(wxCommandEvent &event)
{
  WxVizToolFW& fw = getFW();
  SGContainer& sg = fw.getSceneGraph();
  Command *cmd = new DeleteCmd("Delete Selection", &sg);
  fw.execute(cmd);
}


void MiniPerTab::OnMoreClick(wxCommandEvent &event)
{
  wxWindow *pertab;
  if (ElementChooser::enabled()) {
    pertab = new ElementChooser(this, p_elements[p_replaceIndex]);
  } else {
    pertab = new PerTabPanel(this, false, ID_ITEM_DEFAULT, false, true, true);
    pertab->SetName("Elements");
  }
  TearableContent *tc = new TearableContent(pertab);
  p_table = pertab;
  int w, h;
  pertab->GetSize(&w, &h);
  tc->Position(wxGetMousePosition(), wxSize(-w, 1));
  tc->Popup();
  event.Skip();
}




void MiniPerTab::OnBondSel(wxCommandEvent &event)
{
  const double order = p_bonds->GetSelection() == 1 ? TBond::Metal
                                                    : TBond::Single;
  EventDispatcher::getDispatcher().publish(
      Event("BondChanged", TBond::orderToString(order)));
  event.Skip();
}


void MiniPerTab::OnShapeSel(wxCommandEvent &event)
{
  string shape = p_shapes->wxItemContainerImmutable::GetStringSelection().ToStdString();
  EventDispatcher::getDispatcher().publish(Event("ShapeChanged", shape));
  event.Skip();
}


/*
void MiniPerTab::OnChildFocus(wxChildFocusEvent &event)
{
  if (event.GetWindow()->GetId() == ID_BOND_SEL) {
    string bond = p_bonds->wxItemContainerImmutable::GetStringSelection().ToStdString();
    EventDispatcher::getDispatcher().publish(Event("BondChanged", bond));
  }
  else if (event.GetWindow()->GetId() == ID_SHAPE_SEL) {
    string shape = p_shapes->wxItemContainerImmutable::GetStringSelection().ToStdString();
    EventDispatcher::getDispatcher().publish(Event("ShapeChanged", shape));
  }
  event.Skip();
}
*/


void MiniPerTab::OnElementClick(wxCommandEvent &event)
{
  // Let other listeners know selection changed
  Event evt("ElementChanged", p_elements[event.GetId()-ID_ELT_BASE]);
  EventDispatcher::getDispatcher().publish(evt);
  
  event.Skip();
}


void MiniPerTab::onElementChanged(string elt)
{
  bool found = false;
  int i=0;
  for (; i<NUM_ELT_BTN; i++) {
    if (p_elements[i] == elt) {
      found = true;
      p_eltBtns[i]->SetValue(true);
      p_eltBtns[i]->SetFocus();
    }
    else
      p_eltBtns[i]->SetValue(false);
  }

  if (!found && elt != "") {
    p_elements[p_replaceIndex] = elt;
    p_eltBtns[p_replaceIndex]->SetLabel(elt);
    TPerTab pertab;
    Color col = pertab.color(pertab.atomicNumber(elt));
    p_eltBtns[p_replaceIndex]->SetBitmap(
        elementChip(elt, ewxColor(col), GetContentScaleFactor()));
    p_eltBtns[p_replaceIndex]->SetValue(true);
    p_eltBtns[p_replaceIndex]->SetFocus();
    ++p_replaceIndex;
    if (p_replaceIndex == NUM_ELT_BTN)
      p_replaceIndex = ELT_FIRST_REPLACEABLE;
  }
}
