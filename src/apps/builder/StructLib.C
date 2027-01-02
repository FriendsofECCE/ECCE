/**
 * @file StructLib.C
 */

#if defined(__GNUG__) && !defined(__APPLE__)
#pragma implementation "StructLib.H"
#endif

// For compilers that support precompilation, includes "wx/wx.h".
#include <wx/wxprec.h>

#ifdef __BORLANDC__
#pragma hdrstop
#endif

#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include <wx/imaglist.h>
#include <wx/srchctrl.h>
#include <wx/utils.h>

#include <iostream>
#include <istream>
#include <map>
#include <memory>
#include <sstream>
//    using std::cout;
//    using std::endl;
#include <string>
//    using std::traits;

#include "util/STLUtil.H"
#include "util/StringConverter.H"

#include "tdat/DisplayStyle.H"

#include "dsm/EDSIFactory.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/Resource.H"

#include "wxgui/ewxBitmap.H"
#include "wxgui/ewxBitmapButton.H"
#include "wxgui/ewxChoice.H"
#include "wxgui/ewxConfig.H"
#include "wxgui/ewxStaticText.H"

#include "inv/ChemKit/ChemRadii.H"
#include "inv/ChemKit/ChemColor.H"
#include "inv/ChemKit/ChemDisplayPath.H"

#include "viz/AddFragmentCmd.H"
#include "viz/CSRadiiCmd.H"

#include "wxviz/SGSelection.H"

#include "StructLib.H"


#define VIEWER_MINSIZE      150



IMPLEMENT_DYNAMIC_CLASS( StructLib, StructLibGUI )


/*!
 * StructLib constructors
 */
StructLib::StructLib( )
          : StructLibGUI()
{
}


StructLib::StructLib( wxWindow* parent, wxWindowID id,
                      const wxPoint& pos, const wxSize& size,
                      long style )
          : StructLibGUI(parent, id, pos, size, style)
{

    p_inSizeAdjust = false;

    p_listItemImages = new wxImageList(ewxBitmap::scaled(16), ewxBitmap::scaled(16), true, 2);

    p_listItemImages->Add(ewxBitmap("folder_close.xpm", wxBITMAP_TYPE_XPM));
    p_listItemImages->Add(ewxBitmap("molecule.xpm", wxBITMAP_TYPE_XPM));

    createControls();
    this->Layout();

    //refreshBookmarks();

    p_container = new SGContainer();
    p_viewer->setSceneGraph(p_container);

    p_urlSelectionBase = "";
    p_urlSelectionFolder = "";
    p_librarySelection = NULL;
}


void StructLib::createControls()
{
    long itemID;

    itemID = ID_CHOICE_STRUCTLIB_BOOKMARKS;
    p_bookmarksChoice = (ewxChoice *)(FindWindowById(itemID));

    itemID = ID_LISTCTRL_STRUCTLIB_STRUCTURES;
    p_structuresListCtrl = (wxListCtrl *)(FindWindowById(itemID));
    p_searchCtrl = (wxSearchCtrl *)(FindWindowById(ID_SEARCH_STRUCTLIB));
    p_searchCtrl->Bind(wxEVT_TEXT, &StructLib::searchTextCB, this);
    p_searchCtrl->Bind(wxEVT_SEARCHCTRL_CANCEL_BTN,
                       [this](wxCommandEvent&) { p_searchCtrl->SetValue(""); });
    p_structuresListCtrl->SetImageList(p_listItemImages, wxIMAGE_LIST_SMALL);
//    connectToolKitFW(this);

    itemID = ID_PANEL_STRUCTLIB_FRAGVIEW;
    ewxPanel *panView = (ewxPanel *)(FindWindowById(itemID));
    p_viewer = new SGViewer(panView, wxID_ANY);
    p_viewer->Show(false);

    //  p_viewer->setSceneGraph(p_sg);
    //  p_viewer->setViewing(false);
    p_viewer->setStickyMode(SGViewer::PICK_MODE);
    p_viewer->getSel()->lassoType.setValue(SGSelection::NOLASSO);

    

    wxSizer *sizer = panView->GetSizer();
    sizer->Add(p_viewer, 1, wxEXPAND|wxALL, 0);

    itemID = ID_SPLITTERWINDOW_STRUCTLIB_VIEWER;
    p_viewerSplit = (wxSplitterWindow *)(FindWindowById(itemID));
    p_viewerSplit->SetMinimumPaneSize(VIEWER_MINSIZE);

    itemID = ID_BUTTON_UP1LEVEL;
    p_upOneLevelButton = (ewxBitmapButton *)(FindWindowById(itemID));
    p_upOneLevelButton->Enable(false);

    itemID = ID_STATIC_STRUCTLIB_NULLSELECTION;
    p_nullSelectionStaticText = (ewxStaticText *)(FindWindowById(itemID));
}


/*
void Builder::setContextNoConfirm(const string& url)

   Resource * res = EDSIFactory::getResource(url);
   ChemistryTask *tmptask = dynamic_cast<ChemistryTask*>(res);

      p_task = tmptask;


      //  take a look at this NewFragmentCmd, might need to implement something like ti.
         Command *cmd = new NewFragmentCmd("Clear", p_sg);
         execute(cmd);

                  SGFragment *frag = p_sg->getFragment();
         if (p_task->getFragment(*frag)) {




OR take a look at the ADddFragment command in Builder:: openMenuitemClickCB

mvm or pdb
*/

void StructLib::windowClosedCB(wxCloseEvent& event)
{
}



//  Has been suggested that the viewer window be square when first shown.  Always square?  If so, this
//  disallows adjustment of split bar position.  Appears as though the size of the molecule within the viewer is
//  dependent on the smaller of the two dimensions of the viewer.

void StructLib::windowSizedCB(wxSizeEvent& event)
{
    int w, h;

    if (!p_inSizeAdjust)
    {
        wxSize size = this->GetSize();
        w = size.GetWidth();
        h = size.GetHeight();
        int postn = 0;
        bool hasSashPosition = false;

//        cout << "\tw=" << StringConverter::toString(w) << "; h=" << StringConverter::toString(h) << endl;

        if (p_viewerSplit->GetSplitMode() == wxSPLIT_HORIZONTAL)
        {
            if (w > 1.6 * h)
            {
                postn = w - h;
                //  Need to change to vertical split.
                p_viewerSplit->SetSplitMode(wxSPLIT_VERTICAL);
                SetMinSize(wxSize(400, 250));
            }
            else
            {
                //  Not changing orientation but
                postn = h - w;
            }
            hasSashPosition = true;
        }
        else if (p_viewerSplit->GetSplitMode() == wxSPLIT_VERTICAL)
        {
            if (h > 1.6 * w)
            {
                 //  Need to change to horizontal split.
                postn = h - w;

                p_viewerSplit->SetSplitMode(wxSPLIT_HORIZONTAL);
                SetMinSize(wxSize(250, 400));
            }
            else
            {
                postn = w - h;
            }
            hasSashPosition = true;
        }
        if (hasSashPosition) {
//        cout << "\tWill set position to " << StringConverter::toString(postn) << endl;
            p_viewerSplit->SetSashPosition(postn);
            p_viewerSplit->UpdateWindowUI();
        }
    }

    this->Layout();
}

void StructLib::configure()
{
//    cout << "StructLib::configure()" << endl;

    EDSIServerCentral srvrCntrl;

    connectResource(srvrCntrl.getDefaultStructureLibrary());
    connectResource(srvrCntrl.getDefaultUserHome(), StructLib::USER);
    connectResource(srvrCntrl.getDefaultUserHome().getEcceRoot(), StructLib::SYSTEM);

    if (p_bookmarksChoice->GetCount() > 0)
    {
        p_bookmarksChoice->SetSelection(0);
        Resource *rsrc = (Resource *)(p_bookmarksChoice->GetClientData(0));
        EcceURL url = rsrc->getURL();

        p_urlSelectionBase = url;
        p_urlSelectionFolder = url;
        p_upOneLevelButton->Enable(false);
        refreshStructures();
    }
}


void StructLib::connectResource(const EcceURL& url, const ResourceTypeConstants rsrcType)
{
//    cout << "StructLib::connectResource(" << url.toString() << ", " << StringConverter::toString(rsrcType) << ")" << endl;
    Resource *rsrc = EDSIFactory::getResource(url);

//    cout << "\trsrc is NULL?  " << StringConverter::toString(rsrc == NULL) << endl;

    if (rsrc != NULL)
    {
//        cout << "\tResource type = " + StringConverter::toString(rsrcType) << endl;

        if (rsrcType == STANDARD)
        {

    // p_bookmarksChoice->Clear();

            p_urlLibraryDefault = url;

            vector<Resource *> *vctRsrcs = rsrc->getChildren();
            // A library that cannot be listed leaves the list empty.
            if (vctRsrcs == NULL) return;
            int i, n;
            n = vctRsrcs->size();
//            cout << "\tn=" << StringConverter::toString(n) << endl;

            for (i = 0; i < n; i++)
            {
                Resource *rsrcChld = (*vctRsrcs)[i];
                p_bookmarksChoice->Append(rsrcChld->getName(), rsrcChld);
            }
            p_libraryCount = n;
        }
        else if (rsrcType == USER)
        {
            p_bookmarksChoice->Append("(Home Folder)", rsrc);
        }
        else if (rsrcType == SYSTEM)
        {
            p_bookmarksChoice->Append("(ECCE Root Folder)", rsrc);
        }
    }
}



/*
bool StructLib::Show(bool show)
{
    cout << "StructLib::Show(" << StringConverter::toString(show) << ")" << endl;

    //EDSIServerCentral srvrCntrl;
    //EcceURL& url = srvrCntrl.getDefaultStructureLibrary();

    if ((p_urlSelectionBase == "") && (p_bookmarksChoice->GetCount() > 0))
    {
        p_bookmarksChoice->SetSelection(0);
        Resource *rsrc = (Resource *)(p_bookmarksChoice->GetClientData(0));
        EcceURL url = rsrc->getURL();

        p_urlSelectionBase = url;
        p_urlSelectionFolder = url;
        p_upOneLevelButton->Enable(false);
        refreshStructures();
    }

    wxWindow::Show(show);
}
*/


void StructLib::mainSplitterSashChangingCB(wxSplitterEvent& event)
{
/*
    wxSize size = p_viewerSplit->GetSize();
    int postn = event.GetSashPosition();
    int minPostn, maxPostn;

 //   if (w < 200)
   //     event.SetSashPosition(-1);

    minPostn = 100;

    if (p_viewerSplit->GetSplitMode() == wxSPLIT_HORIZONTAL)
        maxPostn = size.GetHeight() - minPostn;
    else
        maxPostn = size.GetWidth() - minPostn;

    if (postn < minPostn)
        event.SetSashPosition(minPostn);
    else if (postn > maxPostn)
        event.SetSashPosition(maxPostn);
*/
    event.Veto();

}



void StructLib::structuresListItemSelectedCB( wxListEvent& event)
{
//    cout << "StructLib::structuresListItemSelectedCB(wxListEvent&)" << endl;

    wxListItem item = event.GetItem();
    Resource *rsrc = (Resource *)item.GetData();
//    cout << "\ttarget=" << rsrc->getName() << endl;

    ResourceDescriptor::RESOURCETYPE rt = rsrc->getResourceType();

    if (rt == ResourceDescriptor::RT_DOCUMENT)
    {
//        this->displayResource(rsrcChld);

        string fpath = (rsrc->getURL()).getFile();
        string ftype = StringConverter::getFileNameExt(fpath);

//        cout << "\tObtaining istream" << endl;
        istream *is = rsrc->getDocument();

       // cout << "\tInitializing type" << endl;
      //  const string type = "MVM";


//        cout << "\tInstantiating SGFragment object" << endl;
        p_librarySelection = new SGFragment();

        STLUtil::toUpper(ftype);

        if (STLUtil::compareString(ftype, "MVM") == 0)
            p_librarySelection->restoreMVM(*is);
        else if (STLUtil::compareString(ftype, "PDB") == 0)
            p_librarySelection->restorePDB(*is);
        else if (STLUtil::compareString(ftype, "XYZ") == 0)
            p_librarySelection->restoreXYZ(*is);

//        cout << "\tFormula:  " << p_librarySelection->formula() << endl;


//        cout << "\tInserting fragment" << endl;
        p_container->insertFragment(p_librarySelection);

//        cout << "\tChanging the style" << endl;
        // Restore from styles preferences
        string scheme = "Element";
        string style = "Ball And Stick";
        //string style = "Stick";
        //string style = "Wireframe";
        ewxConfig *config = ewxConfig::getConfig("vizstyles.ini");
        string bsStyle = config->Read(style).ToStdString();

        DisplayDescriptor *dd = 0;

        if (bsStyle != "")
            dd = new DisplayDescriptor(bsStyle);
        else
            dd = new DisplayDescriptor("default", style, scheme);

        if (!dd->isValid(dd->getStyle(), dd->getColorScheme(),
                        p_librarySelection->numResidues() > 0))
        {
            dd->setColorScheme(dd->getDefaultColorScheme(dd->getStyle()));
        }

        p_container->setStyle(*dd, true, p_librarySelection);
        delete dd;

        TPerTab tpt;
        int numAtoms = tpt.numAtoms();

        CSRadiiCmd radii("radii", p_container);
        for (int ele=0; ele<numAtoms; ele++)
        {
            wxColour color(tpt.colorName(ele));
            ChemColor *colors = p_container->getColorNode();

            if (colors)
            {
                colors->atomColor.set1Value(ele, color.Red() / 255.0,
                                            color.Green()/255.0,
                                            color.Blue()/255.0);
            }

            radii.getParameter("atomIdx")->setInteger(ele);
            radii.getParameter("radius")->setDouble(tpt.covalentRadius(ele));
            radii.getParameter("cpkradius")->setDouble(tpt.vwr(ele));
            radii.execute();
        }

        p_container->fixAllNubs();
        p_librarySelection->touchNumbers();
        p_container->touchChemDisplay();

        p_viewer->Show(true);
        p_nullSelectionStaticText->Show(false);
        //  The viewer was hidden, so it has no size until its panel is laid
        //  out: fitted before that, the camera saw nothing, and on MSW the
        //  newly shown GL window stayed black until something repainted it.
        p_viewer->GetParent()->Layout();
        p_viewer->viewAll();
        p_viewer->Refresh();
        CallAfter([this]() {
            if (p_viewer->IsShown()) { p_viewer->viewAll(); p_viewer->Refresh(); }
        });
    }
    else
    {
        p_viewer->Show(false);
        p_nullSelectionStaticText->Show(true);

    }

    this->Layout();
}


void StructLib::structuresListItemActivatedCB(wxListEvent& event)
{
    wxListItem item = event.GetItem();
    Resource *rsrcTrgt = (Resource *)item.GetData();

    ResourceDescriptor::RESOURCETYPE rt = rsrcTrgt->getResourceType();

    if (rt == ResourceDescriptor::RT_COLLECTION)
    {
        p_urlSelectionFolder = rsrcTrgt->getURL();

        refreshStructures();
        p_upOneLevelButton->Enable(true);
    }
}


// Chooses the library `path` starts with in the Libraries drop-down
// ("Teaching/Diatomics"), opens the folders after it and selects the entry
// `select`, as the clicks would; false if a name is not found.  For
// BuilderScript.
bool StructLib::openFolder(const std::string& path, const std::string& select)
{
    size_t pos = path.find('/');
    string library = path.substr(0, pos);
    int idx = p_bookmarksChoice->FindString(library);
    if (idx == wxNOT_FOUND) return false;
    p_bookmarksChoice->SetSelection(idx);
    clearSearch();
    Resource *base = (Resource *)(p_bookmarksChoice->GetClientData(idx));
    p_urlSelectionBase = base->getURL();
    p_urlSelectionFolder = p_urlSelectionBase;
    p_upOneLevelButton->Enable(false);
    refreshStructures();
    pos = pos == string::npos ? path.size() : pos + 1;
    while (pos < path.size()) {
        size_t slash = path.find('/', pos);
        string name = path.substr(pos, slash == string::npos ? slash : slash - pos);
        pos = slash == string::npos ? path.size() : slash + 1;
        bool found = false;
        for (int i = 0; i < p_structuresListCtrl->GetItemCount() && !found; i++) {
            Resource *rsrc = (Resource *)p_structuresListCtrl->GetItemData(i);
            if (rsrc->getResourceType() == ResourceDescriptor::RT_COLLECTION &&
                rsrc->getName() == name) {
                p_urlSelectionFolder = rsrc->getURL();
                refreshStructures();
                p_upOneLevelButton->Enable(true);
                found = true;
            }
        }
        if (!found) return false;
    }
    if (select.empty()) return true;
    for (int i = 0; i < p_structuresListCtrl->GetItemCount(); i++) {
        if (p_structuresListCtrl->GetItemText(i) == select) {
            p_structuresListCtrl->SetItemState(i, wxLIST_STATE_SELECTED,
                                               wxLIST_STATE_SELECTED);
            return true;
        }
    }
    return false;
}

void StructLib::upOneLevelButtonClickCB( wxCommandEvent& event )
{
    p_urlSelectionFolder = p_urlSelectionFolder.getParent();
    refreshStructures();

    p_upOneLevelButton->Enable(p_urlSelectionFolder != p_urlSelectionBase);
}


void StructLib::bookmarksChoiceSelectedCB(wxCommandEvent& event)
{
    int slctnIdx = p_bookmarksChoice->GetSelection();
    Resource *rsrc = (Resource *)(p_bookmarksChoice->GetClientData(slctnIdx));
    EcceURL url = rsrc->getURL();

    //  During a search the list shows other libraries: refill it even for the
    //  one already chosen.
    if (url != p_urlSelectionBase || !p_searchCtrl->GetValue().empty())
    {
        clearSearch();
        p_urlSelectionBase = url;
        p_urlSelectionFolder = url;
        p_upOneLevelButton->Enable(false);
        refreshStructures();
    }
}

/**
 *  Refresh the list of structures, or folders containing structures, from which a selection can be made.
 *  This method queries the ESDI factory for the children of the current folder, and assumes that the
 *  contents of that folder are sorted in increasing alphabetical order (from a to z).
 */
void StructLib::refreshStructures()
{
    int i, n;

    ResourceDescriptor::RESOURCETYPE rt;
    vector<Resource *> *vctRsrcs = NULL;

    Resource *rsrc = EDSIFactory::getResource(p_urlSelectionFolder);

    if (rsrc != NULL)
        vctRsrcs = rsrc->getChildren();

    if (vctRsrcs != NULL)
    {
        //  Assumes that the resources returned are already in increasing
        //  alphabetical order.  Better way is to do explicit sort, either
        //  with one of std lib functions, or with the wxListCtrl's own
        //  sort method.
        p_structuresListCtrl->DeleteAllItems();

        vector<Resource *> *vctRsrcs = rsrc->getChildren();
        n = vctRsrcs->size();

        //  Appears that the wxListCtrl class provides only an insertion,
        //  method (which puts the new item at the beginning of the list),
        //  and not an append method (which would put a new item at the
        //  end of the list).  Thus, all new items put into the list
        //  appear at index = 0.  The result is that the order of the
        //  items is reversed from that of the source collection.  One
        //  way around this is to insert them in reverse order.

        for (i = n - 1; i >= 0; i--)
        {
            Resource *rsrcChld = (*vctRsrcs)[i];
            rt = rsrcChld->getResourceType();
            string fname = rsrcChld->getName();

            if (rt == ResourceDescriptor::RT_COLLECTION)
            {
                wxListItem item;

                item.SetId(0);
                item.SetImage(0);
                item.SetText(fname);
                item.SetData(rsrcChld);

                (void)p_structuresListCtrl->InsertItem(item);
//              int k = p_structuresListCtrl->InsertItem(item);
//              cout << "Insertion at " << StringConverter::toString(k) << endl;
            }
            else
            {
                string ftype = StringConverter::getFileNameExt(fname);
                STLUtil::toUpper(ftype);

                if ((STLUtil::compareString(ftype, "MVM") == 0)
                        || (STLUtil::compareString(ftype, "PDB") == 0)
                        || (STLUtil::compareString(ftype, "XYZ") == 0))
                {
                    wxListItem item;

                    item.SetId(0);
                    item.SetImage(1);
                    item.SetText(StringConverter::getFileNameBase(fname));
                    item.SetData(rsrcChld);

                    (void)p_structuresListCtrl->InsertItem(item);
//                  int k = p_structuresListCtrl->InsertItem(item);
//                  cout << "Insertion at " << StringConverter::toString(k) << endl;
                }
            }
        }

        clearSelection();
    }
}


//  Lower case, with '_' as a space, so that "acetic acid" finds Acetic_Acid.
static string searchKey(string text)
{
    for (char& c : text)
        c = c == '_' ? ' ' : (char)tolower((unsigned char)c);
    return text;
}


//  The short names chemists type, which the files do not carry.  Compared as
//  a whole word only: "en" is in half of all names.
static bool isAbbreviation(const string& word, const string& name)
{
    static const char *const known[][2] = {
        {"acac", "acetylacetonate"}, {"bipy", "bipyridine"}, {"bpy", "bipyridine"},
        {"cp", "cyclopentadienyl"}, {"en", "ethylenediamine"}, {"ox", "oxalate"},
        {"cp*", "pentamethylcyclopentadienyl"}, {"cot", "cyclooctatetraenide"},
        {"cod", "cyclooctadiene"}, {"nbd", "norbornadiene"},
        {"dba", "dibenzylideneacetone"}, {"tolane", "diphenylacetylene"},
        {"c7h7+", "tropylium"}, {"cycloheptatrienyl", "tropylium"},
        {"p-cymene", "p cymene"}, {"2-butyne", "2 butyne"},
        {"but-2-yne", "2 butyne"}, {"dimethylacetylene", "2 butyne"}, {"c6me6", "hexamethylbenzene"},
        {"phen", "phenanthroline"}, {"py", "pyridine"}, {"triphenylphosphine", "pph3"},
        {"trimethylphosphine", "pme3"}, {"ethylene", "ethene"},
        {"dmso", "dimethylsulfoxide"}, {"mecn", "acetonitrile"}, {"meoh", "methanol"},
        {"etoh", "ethanol"}, {"et2o", "diethylether"}, {"etoac", "ethylacetate"},
        {"acoh", "acetic acid"}, {"aspirin", "acetylsalicylic acid"}};
    for (const auto& k : known)
        if (word == k[0] && name == k[1]) return true;
    return false;
}


//  Hill formula (C, H, then alphabetical) of an MVM document; nubs are no
//  atoms and the "+"/"-" some files append to a symbol are dropped.
static string mvmFormula(istream& is)
{
    std::map<string, int> count;
    string line;
    long atoms = 0;
    bool inAtoms = false;
    while (std::getline(is, line))
    {
        if (!inAtoms)
        {
            if (line.compare(0, 10, "num_atoms:") == 0)
                atoms = atol(line.c_str() + 10);
            inAtoms = line.compare(0, 10, "atom_list:") == 0;
            continue;
        }
        if (atoms-- <= 0) break;
        string symbol;
        for (char c : line)
        {
            if (isalpha((unsigned char)c))
                symbol += (char)(symbol.empty() ? toupper((unsigned char)c)
                                                : tolower((unsigned char)c));
            else if (!symbol.empty() || !isspace((unsigned char)c))
                break;
        }
        if (!symbol.empty() && symbol != "Nub") count[symbol]++;
    }
    string formula;
    auto add = [&](const string& symbol) {
        auto it = count.find(symbol);
        if (it == count.end()) return;
        formula += symbol;
        if (it->second > 1) formula += std::to_string(it->second);
        count.erase(it);
    };
    if (count.count("C"))
    {
        add("C");
        add("H");
    }
    while (!count.empty())
        add(string(count.begin()->first));
    return formula;
}


void StructLib::indexFolder(Resource *folder, const std::string& path)
{
    vector<Resource *> *children = folder->getChildren();
    if (children == NULL) return;
    for (Resource *child : *children)
    {
        string name = child->getName();
        if (child->getResourceType() == ResourceDescriptor::RT_COLLECTION)
        {
            indexFolder(child, path + "/" + name);
            continue;
        }
        string ftype = StringConverter::getFileNameExt(name);
        STLUtil::toUpper(ftype);
        if (ftype != "MVM" && ftype != "PDB" && ftype != "XYZ") continue;
        SearchEntry entry = { child, StringConverter::getFileNameBase(name), "", path };
        if (ftype == "MVM")
        {
            std::unique_ptr<istream> is(child->getDocument());
            if (is) entry.formula = mvmFormula(*is);
        }
        p_searchIndex.push_back(entry);
    }
}


void StructLib::searchTextCB(wxCommandEvent&)
{
    string text = (const char *)p_searchCtrl->GetValue().utf8_str();
    if (text.find_first_not_of(" ") == string::npos)
    {
        p_upOneLevelButton->Enable(p_urlSelectionFolder != p_urlSelectionBase);
        refreshStructures();
    }
    else
        showSearch(text);
}


//  Empties the field without an event: the caller fills the list itself.
void StructLib::clearSearch()
{
    p_searchCtrl->ChangeValue("");
}


//  Lists the structures of all libraries that match every word of `text`: part
//  of the name or folder, or the start of the formula.  Exact names and
//  formulas come first, as C6H6 would otherwise be lost among C6H6O.
void StructLib::showSearch(const std::string& text)
{
    if (p_searchIndex.empty())
    {
        wxBusyCursor busy;
        //  The home and root folders that follow in the drop-down are no
        //  libraries and may be huge.
        for (unsigned int i = 0; i < p_libraryCount; i++)
        {
            Resource *library = (Resource *)p_bookmarksChoice->GetClientData(i);
            indexFolder(library, library->getName());
        }
    }

    vector<string> words;
    std::istringstream is(searchKey(text));
    for (string word; is >> word; )
        words.push_back(word);
    string whole;
    for (const string& word : words)
        whole += (whole.empty() ? "" : " ") + word;

    vector<const SearchEntry *> exact, rest;
    for (const SearchEntry& entry : p_searchIndex)
    {
        string name = searchKey(entry.name);
        string formula = searchKey(entry.formula);
        string folder = searchKey(entry.folder);
        bool match = true, isShort = false;
        for (const string& word : words)
        {
            isShort = isShort || isAbbreviation(word, name);
            match = match && (isAbbreviation(word, name) || name.find(word) != string::npos ||
                              folder.find(word) != string::npos ||
                              formula.compare(0, word.size(), word) == 0);
        }
        if (match)
            (isShort || name == whole || formula == whole ? exact : rest).push_back(&entry);
    }
    exact.insert(exact.end(), rest.begin(), rest.end());

    p_upOneLevelButton->Enable(false);
    p_structuresListCtrl->DeleteAllItems();
    long row = 0;
    for (const SearchEntry *entry : exact)
    {
        string label = entry->name;
        if (!entry->formula.empty()) label += "  " + entry->formula;
        //  The last folder tells Alanine of the N terminus from the others.
        label += "  (" + entry->folder.substr(entry->folder.rfind('/') + 1) + ")";
        wxListItem item;
        item.SetId(row++);
        item.SetImage(1);
        item.SetText(label);
        item.SetData(entry->resource);
        p_structuresListCtrl->InsertItem(item);
    }
    clearSelection();
}


std::vector<std::string> StructLib::search(const std::string& text)
{
    p_searchCtrl->SetValue(text);
    vector<string> rows;
    for (int i = 0; i < p_structuresListCtrl->GetItemCount(); i++)
        rows.push_back((const char *)p_structuresListCtrl->GetItemText(i).utf8_str());
    return rows;
}


//  The list was refilled: nothing is selected and nothing is previewed.
void StructLib::clearSelection()
{
    p_librarySelection = NULL;
    p_nullSelectionStaticText->Show(true);
    p_viewer->Show(false);
    Layout();
}



// Description
//   Returns the currrently selected chemical system.
Fragment *StructLib::getSelectedFragment() const
{
    return p_librarySelection;
}


// Returns atom number of currently selected atom in currently selected
// FragImage object.
int StructLib::getSelectedAtom() const
{
  int ret = -1;
  if (p_testAtom >= 0) return p_testAtom;
  
  // Get selection object
  SGSelection *sel = p_viewer->getSel();

  if (p_librarySelection != NULL)
  {
    int  length = sel->getNumDisplaysSelected();

    for (int nDisplay=0; nDisplay<length; nDisplay++)
    {
      const MFVec2i &aI = sel->getDisplayPath(nDisplay)->getAtomIndex();
      int numAtomLoops = aI.getNum();
      int atomStart, atomEnd;
      for (int atomLoop = 0; atomLoop < numAtomLoops; atomLoop++)
      {
        aI[atomLoop].getValue(atomStart, atomEnd);
        ret = atomStart;
      }
    }
    // If nothing selected and there is only one nub in the frag, return nub idx
    if (ret == -1)
    {
      vector<int> * nubs = p_librarySelection->getNubsIndex();
      if (nubs->size() == 1)
        ret = (*nubs)[0];
      delete nubs;
    }
  }
  return ret;
}
