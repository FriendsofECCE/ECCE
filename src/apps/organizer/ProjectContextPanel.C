/**
 * @file
 *
 *
 */
#include <chrono>
#include "wx/evtloop.h"
#include "wx/stopwatch.h"
#include "wx/weakref.h"
#include "dsm/EcceDAVClient.H"
#include "dsm/PropertyTask.H"
#include "util/ResourceUtils.H"
#include "dsm/SftpEDSI.H"
#include <fstream>
#include <algorithm>
#include <iostream>
  using std::cerr;
  using std::endl;
#include <set>
  using std::set;

#include "util/EcceMap.H"
#include "util/InvalidException.H"
#include "util/ErrMsg.H"

#include "dsm/ResourceDescriptor.H"
#include "dsm/Resource.H"
#include "dsm/PropertyView.H"
#include "dsm/ResourceProperty.H"
#include "dsm/GridProperty.H"

#include "wxgui/ewxWindowUtils.H"
#include "wxgui/ewxPanel.H"
#include "wxgui/ewxStyledWindow.H"
#include "wxgui/WxResourceTreeItemData.H"
#include "wxgui/ewxGrid.H"
#include "wxgui/GridModel.H"
#include "wxgui/GridPropElement.H"
#include "wxgui/WxGridView.H"
#include "wxgui/WxState.H"
#include "dsm/VDoc.H"

#include "CalcMgr.H"
#include "ProjectContextPanel.H"


IMPLEMENT_CLASS(ProjectContextPanel, ProjectContextPanelGUI)


BEGIN_EVENT_TABLE(ProjectContextPanel, ProjectContextPanelGUI)
  EVT_GRID_CELL_LEFT_DCLICK(ProjectContextPanel::gridCellLeftDClick)
  EVT_GRID_CELL_RIGHT_CLICK(ProjectContextPanel::gridCellRightClick)
  EVT_GRID_LABEL_LEFT_CLICK(ProjectContextPanel::gridLabelLeftClick)
  EVT_GRID_RANGE_SELECT(ProjectContextPanel::gridRangeSelect)
  EVT_KEY_DOWN(ProjectContextPanel::gridOnKeyDown)
  EVT_MENU(ewxGrid::ID_EXPORT, ProjectContextPanel::onExport)
END_EVENT_TABLE()


/**
 * Constructor.
 */
ProjectContextPanel::ProjectContextPanel(CalcMgr *calcmgr,
        WxResourceTreeItemData *project, wxWindow* parent, wxWindowID id,
        const wxPoint& pos, const wxSize& size, long style)
  : ProjectContextPanelGUI(parent, id, pos, size, style)
  , ContextPanelInterface(calcmgr)
{
  // Initialize data members
  p_calcMgr = calcmgr;
  p_project = 0;
  p_projectView = 0;
  p_initialized = false;
  p_energyTimer.SetOwner(this);
  Bind(wxEVT_TIMER, &ProjectContextPanel::energyTick, this, p_energyTimer.GetId());

  // First make sure that this is a collection resource
  EE_RT_ASSERT(((project->getResource()->getResourceType() == ResourceDescriptor::RT_COLLECTION) ||
                (project->getResource()->getResourceType() == ResourceDescriptor::RT_VIRTUAL_DOCUMENT)), 
               EE_FATAL, 
               "WxResourceTreeItemData must point to a collection resource");

  // Save Resource
  p_project = project;

  // Load view with default property view
  // This creates the WxGridView (ie p_projectView)
  // and loads resources and their property information
  initialize();

  // Sort grid
  int sortCol = p_projectView->getSortCol();
  bool ascSort = p_projectView->getAscSort();
  if (sortCol >= 0) {
    p_projectView->sortByCol(sortCol, ascSort);
  }
  else {
    p_projectView->defaultSort();
  }

  p_selections.clear();
  p_initialized = true;
}


/**
 * Destructor. 
 */
ProjectContextPanel::~ProjectContextPanel()
{
  if (p_projectView != 0) {
    delete p_projectView;
  }
}


void ProjectContextPanel::refresh()
{
  rebuild(true);
}


/**
 * Sorts the table again, with its selection kept; `reread` fills it anew first.
 */
void ProjectContextPanel::rebuild(bool reread)
{
  if (!p_project) return;   // its tree item is gone (nodeDeleted)
  p_initialized = false;

  GridPropElement *element = 0;

  // Save current row selections - url's
  set<string> selUrls;
  vector<EcceURL> selRows = getSelections();
  for (int i = 0; i < selRows.size(); i++) {
    selUrls.insert(selRows[i].toString());
  }
  
  // The Shift+click anchor is the grid cursor; keep it as a URL, since a
  // refill resets the cursor and the rows may move.
  string anchorUrl;
  int anchorRow = p_projectView->getCursorRow();
  if (anchorRow >= 0 && anchorRow < p_projectView->getRowCount()) {
    GridPropElement *ae =
      dynamic_cast<GridPropElement*>(p_projectView->getElement(anchorRow, 0));
    if (ae && ae->getResource()) anchorUrl = ae->getResource()->getURL().toString();
  }

  // Save sort information
  string sortProp = "";
  GridProperty::PropertyType sortPropType = GridProperty::PT_UNDEFINED;
  int sortCol = p_projectView->getSortCol();
  element = dynamic_cast<GridPropElement*>(p_projectView->getElement(0, sortCol));
  if (element != 0) {
    ResourceProperty *rp = dynamic_cast<ResourceProperty*>(element->getProperty());
    if (rp != 0) {
      sortProp = rp->getQName();
      sortPropType = rp->getType();
    }
  }

  // Initialize/refresh grid with property view
  if (reread) initialize();
  
  // Restore sort
  int newSortCol;
  bool sortColFound = false;
  int cols = p_projectView->getColCount();
  for (int i = 0; i < cols; i++) {
    element = dynamic_cast<GridPropElement*>(p_projectView->getElement(0, i));
    if (element != 0) {
      ResourceProperty *rp = dynamic_cast<ResourceProperty*>(element->getProperty());
      if (rp != 0) {
        if ((sortProp == rp->getQName()) &&
            (sortPropType == rp->getType())) {
          newSortCol = i;
          sortColFound = true;
          break;
        }
      }
    }
  }
  if (sortColFound) {
    //p_projectView->setAscSort(!ascSort);
    p_projectView->sortByCol(newSortCol, p_projectView->getAscSort());
  }
  else {
    p_projectView->defaultSort();
  }

  // After the sort, which moves rows: the selection exactly as it was, also
  // when empty (the rebuilt grid selects its cursor row), and the anchor
  // back on its calculation, which may be a row Ctrl+clicked off (#939).
  p_projectView->clearSelectedRows();
  int nrows = p_projectView->getRowCount();
  for (int i = 0; i < nrows && !selUrls.empty(); i++) {
    element = dynamic_cast<GridPropElement*>(p_projectView->getElement(i, 0));
    if (element && element->getResource() &&
        selUrls.count(element->getResource()->getURL().toString()))
      p_projectView->selectRow(i, true);
  }
  if (!anchorUrl.empty()) {
    int n = p_projectView->getRowCount();
    for (int i = 0; i < n; i++) {
      GridPropElement *ae =
        dynamic_cast<GridPropElement*>(p_projectView->getElement(i, 0));
      if (ae && ae->getResource() &&
          ae->getResource()->getURL().toString() == anchorUrl) {
        p_projectView->moveCursor(i, 0);
        break;
      }
    }
  }
  saveSelections();

  p_initialized = true;
}




vector<string> ProjectContextPanel::progressCells()
{
  return columnCells(GridProperty::PT_PROGRESS);
}


vector<string> ProjectContextPanel::columnHeadings()
{
  vector<string> out;
  if (!p_projectView) return out;
  for (int col = 0; col < p_projectView->getColCount(); col++)
    out.push_back(string(p_projectView->getModel()->GetColLabelValue(col).ToUTF8()));
  return out;
}


vector<string> ProjectContextPanel::energyCells(int sort)
{
  readEnergies(-1);
  if (sort && p_projectView)
    for (int col = 0; col < p_projectView->getColCount(); ++col) {
      GridElement *cell = p_projectView->getElement(0, col);
      if (cell && cell->getPropertyType() == GridProperty::PT_TOTAL_ENERGY) {
        p_projectView->sortByCol(col, sort > 0);
        break;
      }
    }
  return columnCells(GridProperty::PT_TOTAL_ENERGY);
}


vector<string> ProjectContextPanel::stateCells()
{
  return columnCells(GridProperty::PT_RUNSTATE_ICON);
}


vector<string> ProjectContextPanel::columnCells(int type)
{
  vector<string> out;
  if (!p_projectView) return out;
  for (int col = 0; col < p_projectView->getColCount(); col++) {
    GridPropElement *head =
        dynamic_cast<GridPropElement*>(p_projectView->getElement(0, col));
    if (!head || head->getPropertyType() != type) continue;
    for (int row = 0; row < p_projectView->getRowCount(); row++) {
      GridPropElement *cell =
          dynamic_cast<GridPropElement*>(p_projectView->getElement(row, col));
      if (cell)
        out.push_back(cell->getResource()->getName() + "=" +
                      string(cell->getValue().ToUTF8()));
    }
  }
  return out;
}


static string trimmedUrl(const EcceURL &url)
{
  string s = url.toString();
  while (s.size() > 1 && s.back() == '/') s.pop_back();
  return s;
}


// The State cell: the stored state, or "running?" while the job is out of
// contact (#284); GridCellPropImageRenderer draws that as the amber ring.
string ProjectContextPanel::stateCellText(Resource *resource) const
{
  double lastHeard = 0;
  if (p_calcMgr->outOfContact(resource, lastHeard))
    return WxState::getName((ResourceDescriptor::RUNSTATE)WxState::OUT_OF_CONTACT);
  return resource->getProp(VDoc::getEcceNamespace() + ":state");
}


void ProjectContextPanel::updateProgress(const EcceURL &url)
{
  if (!p_projectView || !p_initialized) return;
  const int cols = p_projectView->getColCount();
  const int rows = p_projectView->getRowCount();
  const string key = trimmedUrl(url);
  for (int col = 0; col < cols; col++) {
    GridPropElement *head =
        dynamic_cast<GridPropElement*>(p_projectView->getElement(0, col));
    if (!head) continue;
    const bool state = head->getPropertyType() == GridProperty::PT_RUNSTATE_ICON;
    if (!state && head->getPropertyType() != GridProperty::PT_PROGRESS) continue;
    for (int row = 0; row < rows; row++) {
      GridPropElement *cell =
          dynamic_cast<GridPropElement*>(p_projectView->getElement(row, col));
      if (!cell || !cell->getResource() ||
          trimmedUrl(cell->getResource()->getURL()) != key) continue;
      const wxString text = wxString::FromUTF8(
          (state ? stateCellText(cell->getResource())
                 : p_calcMgr->progressCellText(cell->getResource())).c_str());
      if (state) {
        if (text != cell->getValue()) {
          cell->setValue(text);
          p_projectView->getGrid()->RefreshBlock(row, col, row, col);
        }
        break;
      }
      if (text != cell->getValue()) {
        cell->setValue(text);
        p_progressSets++;
        // The column was sized for what the cells held when the table was
        // built; a longer line must not be clipped.
        wxGrid *grid = p_projectView->getGrid();
        const int need = grid->GetTextExtent(text).GetWidth() + grid->FromDIP(12);
        if (grid->GetColSize(col) < need) grid->SetColSize(col, need);
        grid->RefreshBlock(row, col, row, col);
      }
      break;
    }
  }
}


// A finished calculation on a data server whose energy is not in memory. An
// SSH folder is not meant: one script answers for all its calculations.
static bool energyNeedsServer(Resource *resource)
{
  const string protocol = resource->getURL().getProtocol();
  if (protocol != "http" && protocol != "https") return false;
  const PropertyTask *task = dynamic_cast<PropertyTask*>(resource);
  if (!task || ResourceUtils::stringToState(resource->getProp(
          VDoc::getEcceNamespace() + ":state")) < ResourceDescriptor::STATE_COMPLETED)
    return false;
  for (const char *name : {"TE", "HFENERGY", "SCANENERGY", "IRCENERGY"})
    if (task->isLoaded(name)) return false;
  return true;
}


/**
 * Initialize the grid using the default property view.
 */
void ProjectContextPanel::initialize()
{
  using Clock = std::chrono::steady_clock;
  SftpEDSI::Batch sftpBatch;
  const auto started = Clock::now();
  double energySeconds = 0;
  const unsigned long requests = EcceDAVClient::requests();
  p_energyTimer.Stop();
  p_energyPending.clear();
  p_tableBuilds++;
  p_propertyView = ResourceDescriptor::getResourceDescriptor().
    getPropertyView(p_calcMgr->getProjectViewId());

  // Create WxGridView and place on panel
  if (p_projectView != 0) {
    p_projectView->Destroy();
    p_projectView = 0;
  }
  wxSizer *sizer = this->GetSizer();
  p_projectView = new WxGridView(this, wxID_ANY, ORGANIZER);
  p_projectView->getGrid()->enableContextMenu(false);
  sizer->Add(p_projectView, 1, wxGROW|wxALL, 0);

  // Get properties to view on grid
  multimap<int, ResourceProperty*> properties = 
    p_propertyView->getDisplayedProperties();
  
  // Get data model
  GridModel *gridModel = new GridModel();

  // Create grid columns
  gridModel->InsertCols(0, properties.size());

  // Get rows, if none then remove columns
  vector<Resource*> *children = p_project->getResource()->getChildren();

  if (children == 0) {
    gridModel->DeleteCols(0, properties.size());
  }
  else if (children->size() == 0) {
    gridModel->DeleteCols(0, properties.size());
  }
  else {
    // Load rows - if any
    for (int i = 0; i < children->size(); i++) {
      
      // Default is to insert a single row
      gridModel->InsertRows(i);
      
      Resource *resource = (*children)[i];
      int column = 0;
      multimap<int, ResourceProperty*>::iterator mapIt =
        properties.begin();
      
      while (mapIt != properties.end()) {
        
        ResourceProperty *property = mapIt->second;

        /* If it is not a read only property then 
        // assign this as the rename property - only 
        // one column should be registered as editable
        // for the project panel and it should be the 
        // resource name column.  This is a registry
        // pointer, so no need for memory management.
        if (!property->getReadOnly()) {
          p_renameCol = column;
        }
        */

        try {
          GridPropElement *cellValue = 
            new GridPropElement(resource, property);
          if (property->getType() == GridProperty::PT_PROGRESS) {
            cellValue->setValue(wxString::FromUTF8(
                p_calcMgr->progressCellText(resource).c_str()));
          } else if (property->getType() == GridProperty::PT_TOTAL_ENERGY) {
            const auto energyStarted = Clock::now();
            if (energyNeedsServer(resource))
              p_energyPending.insert(resource);
            else
              cellValue->setValue(wxString::FromUTF8(
                  p_calcMgr->totalEnergyCellText(resource).c_str()));
            energySeconds += std::chrono::duration<double>(Clock::now() - energyStarted).count();
          } else if (property->getType() == GridProperty::PT_RUNSTATE_ICON) {
            cellValue->setValue(wxString::FromUTF8(
                stateCellText(resource).c_str()));
          }
          gridModel->SetValueAsGridElement(i, column, cellValue);
        }
        catch (const InvalidException& ex) {
          cerr << ex.what() << endl;
        }
        
        if (i == 0) {
          gridModel->SetColLabelValue(column, property->getLabel());
        }
        gridModel->SetRowLabelValue(i,"");
        
        mapIt++;
        column++;
      }
    }
    sizer->Layout();
  }

  // Go ahead and assign data model to grid
  // WxGridView takes ownership of pointer
  const auto filled = Clock::now();
  p_projectView->setModel(gridModel);

  // Restore sort settings
  restoreSortSettings();
  writeSnapshot();
  if (!p_energyPending.empty()) p_energyTimer.StartOnce(15);

  if (getenv("ECCE_TEST_ORGANIZER_TIMING"))
    cerr << "table-profile rows=" << p_projectView->getRowCount()
         << " fill=" << std::chrono::duration<double>(filled - started).count()
         << " energy=" << energySeconds
         << " requests=" << EcceDAVClient::requests() - requests
         << " grid=" << std::chrono::duration<double>(Clock::now() - filled).count() << endl;
}


void ProjectContextPanel::writeSnapshot()
{
  if (const char *path = getenv("ECCE_TEST_ORGANIZER_TABLE_SNAPSHOT")) {
    std::ofstream out(path);
    for (int col = 0; col < p_projectView->getColCount(); ++col) {
      if (col) out << '\t';
      out << string(p_projectView->getModel()->GetColLabelValue(col).ToUTF8());
    }
    out << '\n';
    for (int row = 0; row < p_projectView->getRowCount(); ++row) {
      for (int col = 0; col < p_projectView->getColCount(); ++col) {
        GridElement *cell = p_projectView->getElement(row, col);
        if (col) out << '\t';
        GridPropElement *prop = dynamic_cast<GridPropElement*>(cell);
        out << (prop && prop->getResource() &&
                prop->getPropertyType() == GridProperty::PT_RESOURCE_ICON
            ? prop->getResource()->getProp(VDoc::getEcceNamespace() + ":application")
            : string(cell->getValue().ToUTF8()));
      }
      out << '\n';
    }
  }
}


/**
 * Reads the energies still missing, from the first visible row on, for about
 * the given time (at least one; < 0: all of them).
 */
void ProjectContextPanel::readEnergies(long milliseconds)
{
  if (!p_projectView || p_energyPending.empty()) return;
  int column = -1;
  for (int col = 0; col < p_projectView->getColCount() && column < 0; col++) {
    GridElement *head = p_projectView->getElement(0, col);
    if (head && head->getPropertyType() == GridProperty::PT_TOTAL_ENERGY) column = col;
  }
  if (column < 0) {
    p_energyPending.clear();
    return;
  }
  // A read can wait for a login, and the table be rebuilt meanwhile.
  wxWeakRef<ProjectContextPanel> self(this);
  const int build = p_tableBuilds;
  const int rows = p_projectView->getRowCount();
  const int top = firstVisibleRow();
  wxStopWatch watch;
  for (int i = 0; i < rows && !p_energyPending.empty(); i++) {
    const int row = (top + i) % rows;
    GridPropElement *cell =
        dynamic_cast<GridPropElement*>(p_projectView->getElement(row, column));
    if (!cell || !p_energyPending.erase(cell->getResource())) continue;
    const wxString text = wxString::FromUTF8(
        p_calcMgr->totalEnergyCellText(cell->getResource()).c_str());
    if (!self || build != p_tableBuilds || !p_project) return;
    if (!text.empty()) {
      cell->setValue(text);
      wxGrid *grid = p_projectView->getGrid();
      const int need = grid->GetTextExtent(text).GetWidth() + grid->FromDIP(12);
      if (grid->GetColSize(column) < need) grid->SetColSize(column, need);
      grid->RefreshBlock(row, column, row, column);
    }
    if (milliseconds >= 0 && watch.Time() >= milliseconds) return;
  }
  p_energyPending.clear();
}


void ProjectContextPanel::energyTick(wxTimerEvent& event)
{
  // Code that yields may hold rows of this table.
  wxEventLoopBase *loop = wxEventLoopBase::GetActive();
  if (loop && loop->IsYielding()) {
    p_energyTimer.StartOnce(200);
    return;
  }
  wxWeakRef<ProjectContextPanel> self(this);
  const int build = p_tableBuilds;
  readEnergies(50);
  if (!self || build != p_tableBuilds || !p_project || !p_projectView) return;
  if (!p_energyPending.empty()) {
    p_energyTimer.StartOnce(15);   // the window draws and answers in between
    return;
  }
  // Sorted by energy, the rows have found their order only now.
  GridElement *sorted = p_projectView->getRowCount() > 0
      ? p_projectView->getElement(0, p_projectView->getSortCol()) : 0;
  // Not refresh(): it would ask again, for ever, for one that has no energy.
  if (sorted && sorted->getPropertyType() == GridProperty::PT_TOTAL_ENERGY)
    rebuild(false);
  writeSnapshot();
}


void ProjectContextPanel::saveSelections()
{
  vector<EcceURL> selections;

  set<int> selRows = p_projectView->getSelectedRows();
  set<int>::iterator setIt;

  for (setIt = selRows.begin();
       setIt != selRows.end();
       setIt++) {

    int row = *setIt;
    int col = 0;

    GridPropElement *element = 
      dynamic_cast<GridPropElement*>(p_projectView->getElement(row, col));
    
    if (element != 0) {
      Resource *resource = element->getResource();
      if (resource != 0) {
        selections.push_back(resource->getURL());
      }
    }
  }

  p_selections = selections;
}


vector<EcceURL> ProjectContextPanel::getSelections()
{
  return p_selections;
}


int ProjectContextPanel::firstVisibleRow()
{
  wxGrid *g = p_projectView ? p_projectView->getGrid() : 0;
  if (!g || g->GetNumberRows() == 0) return 0;
  int r = g->YToRow(g->CalcUnscrolledPosition(wxPoint(0, 0)).y);
  return r < 0 ? 0 : r;
}

void ProjectContextPanel::scrollToRow(int row)
{
  wxGrid *g = p_projectView ? p_projectView->getGrid() : 0;
  if (!g || row <= 0 || row >= g->GetNumberRows()) return;
  int unit = g->GetScrollLineY() > 0 ? g->GetScrollLineY() : 1;
  int top = 0;
  for (int i = 0; i < row; i++) top += g->GetRowSize(i);
  g->Scroll(-1, top / unit);
}

void ProjectContextPanel::clearSelections()
{
  p_projectView->clearSelectedRows();
}


void ProjectContextPanel::selectResource(const EcceURL &url)
{
  if (getSelections().size() == 1 && url == getSelections()[0])
    return;

  int rows = p_projectView->getRowCount();
  int cols = p_projectView->getColCount();
  int row;
  bool foundRow = false;

  if ( (rows > 0) && (cols > 0) ) {

    GridModel *model = p_projectView->getModel();

    // Find the row number
    for (int i = 0; i < rows; i++) {
      GridPropElement *element =
        dynamic_cast<GridPropElement*>(model->GetValueAsGridElement(i, 0));
      if (element && element->getResource() &&
          element->getResource()->getURL() == url) {
        row = i;
        foundRow = true;
        break;
      }
    }

    // Select the row, setting the grid cursor will
    // select the row
    if (foundRow) {
      p_projectView->setCursor(row, 0);
      p_projectView->getGrid()->MakeCellVisible(row, 0);
    }
  }
}


void ProjectContextPanel::selectResources(const vector<EcceURL>& urls)
{
  GridModel *model = p_projectView->getModel();
  int rows = p_projectView->getRowCount();
  p_projectView->getGrid()->ClearSelection();
  bool cursorSet = false;
  for (int i = 0; i < rows; i++) {
    GridPropElement *element =
      dynamic_cast<GridPropElement*>(model->GetValueAsGridElement(i, 0));
    if (!element || !element->getResource()) continue;
    if (std::find(urls.begin(), urls.end(), element->getResource()->getURL())
        != urls.end()) {
      // The cursor is the anchor of the next Shift+click: on the selection,
      // not on row 0 where a rebuilt table leaves it.
      if (!cursorSet) {
        p_projectView->setCursor(i, 0);
        cursorSet = true;
      }
      p_projectView->getGrid()->SelectRow(i, true);
    }
  }
  for (int i = 0; i < 5; i++) wxYield();
  saveSelections();
}


void ProjectContextPanel::clickRow(int row, bool ctrl, bool shift)
{
  p_projectView->clickRow(row, ctrl, shift);
}


string ProjectContextPanel::rowAt(int row)
{
  if (row < 0 || row >= p_projectView->getRowCount()) return "";
  ewxGrid *grid = p_projectView->getGrid();
  wxRect r = grid->CellToRect(row, 0);
  wxPoint at = grid->GetGridWindow()->ClientToScreen(grid->CalcScrolledPosition(
      wxPoint(r.x + r.width / 2, r.y + r.height / 2)));
  GridPropElement *e = dynamic_cast<GridPropElement*>(p_projectView->getElement(row, 0));
  return std::to_string(at.x) + " " + std::to_string(at.y) + " " +
         (e && e->getResource() ? e->getResource()->getURL().toString() : string("-"));
}


void ProjectContextPanel::loseFocus()
{
  p_projectView->setSelectionColor(ewxStyledWindow::getUnfocusedSelectionColor());
}


void ProjectContextPanel::gridCellLeftDClick(wxGridEvent& event)
{
  if (p_initialized) {
    int row = event.GetRow();
    int col = event.GetCol();
    
    GridPropElement *element = 
      dynamic_cast<GridPropElement*>(p_projectView->getElement(row, col));
    
    if (element != 0) {
      Resource *resource = element->getResource();
      if (!resource) return;   // removed; the table follows
      if (resource->getResourceType() == ResourceDescriptor::RT_DOCUMENT)
        p_calcMgr->viewFile(resource->getURL());
      else p_calcMgr->findNode(resource->getURL(), true);
    }
  }
  // Don't call Skip() - the findNode() call destroys the panel
}


void ProjectContextPanel::gridCellRightClick(wxGridEvent& event)
{
  if (p_initialized) {

    int selCol = event.GetCol();
    int selRow = event.GetRow();
    set<int> selRows = p_projectView->getSelectedRows();

    // Select row if not currently in selection set
    if (selRows.find(selRow) == selRows.end()) {
      p_projectView->setCursor(selRow, selCol);
    }

    saveSelections();

    wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED, wxID_PANEL_SELECTION);
    evt.SetString(EcceURL::toString(getSelections()));
    evt.SetInt(getSelections().size());
    ProcessEvent(evt);

    wxMenu menu;
    p_calcMgr->menuSource(this);
    p_calcMgr->getContextMenu(menu);
    getContextMenu(menu);
    menu.AppendSeparator();
    p_projectView->getGrid()->getContextMenu(menu);
    ewxPopupMenu(this, menu);
  }
}


void ProjectContextPanel::gridLabelLeftClick(wxGridEvent& event)
{
  saveSortSettings();
}


void ProjectContextPanel::gridRangeSelect(wxGridRangeSelectEvent& event)
{
  // Save selections
  saveSelections();

  if (p_initialized) {
    wxCommandEvent evt(wxEVT_COMMAND_MENU_SELECTED, wxID_PANEL_SELECTION);
    evt.SetString(EcceURL::toString(getSelections()));
    evt.SetInt(getSelections().size());
    ProcessEvent(evt);
  }

  event.Skip();
}


void ProjectContextPanel::gridOnKeyDown(wxKeyEvent& event)
{
  bool skipEvent = true;
  int keyCode = event.GetKeyCode();
  int row = p_projectView->getCursorRow();
  int col = p_projectView->getCursorCol();
  set<int> selectedRows = p_projectView->getSelectedRows();

  if (selectedRows.find(row) != selectedRows.end()) {

    if (event.ControlDown()) {

      switch (keyCode) {
        case 'x':
        case 'X':
          p_calcMgr->copySelectionToClipboard(true);
          skipEvent = false;
          break;
        case 'c':
        case 'C':
          p_calcMgr->copySelectionToClipboard(false);
          skipEvent = false;
          break;
        case 'v':
        case 'V':
          p_calcMgr->paste();
          skipEvent = false;
          break;
      }
    }
    else {

      switch (keyCode) {
        case WXK_DELETE:
        case WXK_BACK:
          p_calcMgr->deleteSelection();
          skipEvent = false;
          break;
        case WXK_RETURN:
          if (selectedRows.size() == 1) {
            GridPropElement *element =
              dynamic_cast<GridPropElement*>(p_projectView->getElement(row, col));

            if (element != 0) {
              Resource *resource = element->getResource();
              if (!resource) {   // removed; the table follows
                skipEvent = false;
                break;
              }
              if (resource->getResourceType() == ResourceDescriptor::RT_DOCUMENT)
                p_calcMgr->viewFile(resource->getURL());
              else p_calcMgr->findNode(resource->getURL(), true);
            }
          }
          skipEvent = false;
          break;
      }
    }
  }

  // Skip to default handling if key down was
  // not handled here
  if (skipEvent) {
    event.Skip();
  }

}


void ProjectContextPanel::onExport(wxCommandEvent& event)
{
  readEnergies(-1);   // the file must not lack those still to come
  p_projectView->getGrid()->doExport();
}


void ProjectContextPanel::getContextMenu(wxMenu& menu)
{
  // Get Registry
  ResourceDescriptor rd = ResourceDescriptor::getResourceDescriptor();

  // Get property view names from registry
  multimap<int, PropertyView*> propViews = 
    rd.getPropertyViews();

  // Append menu items 
  menu.AppendSeparator();
  multimap<int, PropertyView*>::iterator mapIt;
  for (mapIt = propViews.begin();
       mapIt != propViews.end();
       mapIt++) {
    PropertyView *pv = ((*mapIt).second); 
    menu.AppendRadioItem(pv->getId(), pv->getMenuItem());
    if (p_propertyView->getName() == pv->getName()) {
      menu.Check(pv->getId(), true);
    }
  }
}


void ProjectContextPanel::saveSortSettings()
{
  Preferences prefs("Organizer");
  prefs.setInt("Organizer.SortCol",
                  p_projectView->getSortCol());
  prefs.setBool("Organizer.IsAscSort",
                  p_projectView->getAscSort());
  prefs.saveFile();
}


void ProjectContextPanel::restoreSortSettings()
{
  Preferences prefs("Organizer");

  int sortCol = 0;
  if (prefs.getInt("Organizer.SortCol", sortCol)) {
    p_projectView->setSortCol(sortCol);
  }

  bool choice = true;
  if (prefs.getBool("Organizer.IsAscSort", choice)) {
    p_projectView->setAscSort(choice);
  }
}

