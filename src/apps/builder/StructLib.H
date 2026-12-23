/**
 * @file StructLib.H
 */

#ifndef _STRUCTLIB_H_
#define _STRUCTLIB_H_

#if defined(__GNUG__) && !defined(__APPLE__)
#pragma interface "StructLib.C"
#endif

#include <string>
#include <vector>

#include "util/EcceURL.H"

#include "wxviz/WxVizTool.H"

#include "StructLibGUI.H"

class ewxBitmapButton;
class ewxChoice;
class ewxStaticText;
class EDSIStructureLib;
class SGViewer;
class wxImageList;

/*!
 * StructLib class declaration
 */
class wxSearchCtrl;

class StructLib: public StructLibGUI, public WxVizTool
{

    DECLARE_DYNAMIC_CLASS( StructLib )

    public:
        enum ResourceTypeConstants
        {
            STANDARD = 0,
            USER = 1,
            SYSTEM = 2
        };

        /// Constructors
        StructLib( );
        StructLib( wxWindow* parent,
             wxWindowID id = SYMBOL_STRUCTLIBGUI_IDNAME,
             const wxPoint& pos = SYMBOL_STRUCTLIBGUI_POSITION,
             const wxSize& size = SYMBOL_STRUCTLIBGUI_SIZE,
             long style = SYMBOL_STRUCTLIBGUI_STYLE );


        void refreshFamiliesButtonClickCB(wxCommandEvent& event);
        void bookmarksChoiceSelectedCB(wxCommandEvent& event);
        void structuresListItemSelectedCB(wxListEvent& event);
        void structuresListItemActivatedCB(wxListEvent& event);
        void windowClosedCB(wxCloseEvent& event);
        void windowSizedCB(wxSizeEvent& event);
        void upOneLevelButtonClickCB(wxCommandEvent& event);
        void mainSplitterSashChangingCB(wxSplitterEvent& event);
        Fragment *getSelectedFragment() const;
        int  getSelectedAtom() const;
        void configure();
        bool openFolder(const std::string& path, const std::string& select);
        /// Types `text` into the search field; the rows then listed.
        std::vector<std::string> search(const std::string& text);
        /// Test hook (BuilderScript "libatom"): the library atom a click on it
        /// would have selected; -1 leaves the preview selection in charge.
        void setTestAtom(int atom) { p_testAtom = atom; }

    private:
        void connectResource(const EcceURL& url,
                             const ResourceTypeConstants rsrcType = STANDARD);
        void createControls();
        void refreshStructures();
        void searchTextCB(wxCommandEvent& event);
        void clearSearch();
        void showSearch(const std::string& text);
        void indexFolder(Resource *folder, const std::string& path);
        void clearSelection();
        void initializeViewer();

        EcceURL              p_urlLibraryDefault;        //  Default URL of Structure Library

        EcceURL              p_urlSelectionFolder;      //  Containing Resource of currently displayed collection
        EcceURL              p_urlSelectionBase;        //  Base URL of selection (as displayed in dropdown)

        ewxChoice           *p_bookmarksChoice;
        wxListCtrl          *p_structuresListCtrl;
        wxSearchCtrl        *p_searchCtrl;

        /// One structure of the libraries, for the search field
        struct SearchEntry
        {
            Resource    *resource;
            std::string  name;
            std::string  formula;   //  empty if the file is not MVM
            std::string  folder;    //  path below the library root
        };
        unsigned int             p_libraryCount = 0;  //  libraries at the top of the drop-down
        std::vector<SearchEntry> p_searchIndex;   //  filled at the first search

        SGViewer            *p_viewer;
        SGContainer         *p_container;

        ewxStaticText       *p_nullSelectionStaticText;
        ewxStaticText       *p_noneExistStaticText;

        SGFragment          *p_librarySelection;
        int                  p_testAtom = -1;

        EDSIStructureLib    *p_structures;

        wxSplitterWindow    *p_viewerSplit;
        bool                 p_inSizeAdjust;
        wxImageList         *p_listItemImages;

        ewxBitmapButton     *p_upOneLevelButton;
};

#endif
