/////////////////////////////////////////////////////////////////////////////
// Name:        BuilderGUI.H
// Purpose:     
// Author:      
// Modified by: 
// RCS-ID:      
// Licence:     
/////////////////////////////////////////////////////////////////////////////

#ifndef _BUILDERGUI_H_
#define _BUILDERGUI_H_

#if defined(__GNUG__) && !defined(__APPLE__)
#pragma interface "BuilderGUI.C"
#endif

/*!
 * Includes
 */

////@begin includes
#include "wx/frame.h"
#include "wxgui/ewxTool.H"
////@end includes

/*!
 * Forward declarations
 */

////@begin forward declarations
class ewxTool;
////@end forward declarations

/*!
 * Control identifiers
 */

////@begin control identifiers
#define SYMBOL_BUILDERGUI_STYLE wxCAPTION|wxRESIZE_BORDER|wxSYSTEM_MENU|wxMINIMIZE_BOX|wxMAXIMIZE_BOX|wxCLOSE_BOX
#define SYMBOL_BUILDERGUI_TITLE _("ECCE Builder")
#define SYMBOL_BUILDERGUI_IDNAME ID_FRAME_Builder
//  800x600 (the wxDesigner-generated original) is too short for a new
//  user's very first launch: with no saved window size, this is the
//  actual size AUI lays the default right-hand tool stack out at
//  (Context+Build+Coordinates+Symmetry+Log, each with a ~150px MinSize
//  floor plus its own caption bar). That stack needs more height than
//  an 800x600 frame has to give it, and AUI's response to a pane that
//  doesn't fit is to collapse it to zero height rather than resize the
//  frame or scroll -- which left the Symmetry tool's real widget
//  rendered at a stale position, looking like it was floating over the
//  build area instead of docked with the others (#196). Only changes
//  the size a brand-new user's first window opens at: restoreWindowSettings()
//  overrides this with a saved size for anyone who has ever resized it.
#define SYMBOL_BUILDERGUI_SIZE wxSize(900, 800)
#define SYMBOL_BUILDERGUI_POSITION wxDefaultPosition
////@end control identifiers

/*!
 * Compatibility
 */

#ifndef wxCLOSE_BOX
#define wxCLOSE_BOX 0x1000
#endif

/*!
 * BuilderGUI class declaration
 */

class BuilderGUI: public ewxTool
{    
    DECLARE_CLASS( BuilderGUI )
    DECLARE_EVENT_TABLE()

public:
    /// Constructors
    BuilderGUI( );
    BuilderGUI( wxWindow* parent, wxWindowID id = SYMBOL_BUILDERGUI_IDNAME, const wxString& caption = SYMBOL_BUILDERGUI_TITLE, const wxPoint& pos = SYMBOL_BUILDERGUI_POSITION, const wxSize& size = SYMBOL_BUILDERGUI_SIZE, long style = SYMBOL_BUILDERGUI_STYLE );

    bool Create( wxWindow* parent, wxWindowID id = SYMBOL_BUILDERGUI_IDNAME, const wxString& caption = SYMBOL_BUILDERGUI_TITLE, const wxPoint& pos = SYMBOL_BUILDERGUI_POSITION, const wxSize& size = SYMBOL_BUILDERGUI_SIZE, long style = SYMBOL_BUILDERGUI_STYLE );

    /// Creates the controls and sizers
    void CreateControls();

////@begin BuilderGUI event handler declarations
    /// wxEVT_CLOSE_WINDOW event handler for ID_FRAME_Builder
    virtual    void mainWindowCloseCB( wxCloseEvent& event );

    /// wxEVT_SIZE event handler for ID_FRAME_Builder
    virtual    void OnSize( wxSizeEvent& event );

    /// wxEVT_LEFT_UP event handler for ID_FRAME_Builder
    virtual    void OnLeftUp( wxMouseEvent& event );

    /// wxEVT_KEY_DOWN event handler for ID_FRAME_Builder
    virtual    void OnKeyDown( wxKeyEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_IMPORT
    virtual    void OnImportChemsysClick( wxCommandEvent& event );
    /// File > Add Structure from Remote Machine / Open from Remote Machine:
    /// ECCE's own dialog, which browses registered machines (#342).
    virtual    void OnImportRemoteClick( wxCommandEvent& event );
    virtual    void OnOpenRemoteClick( wxCommandEvent& event );
    /// File > Add Structure > From a Database (#959).
    virtual    void OnImportDatabaseClick( wxCommandEvent& event ) { event.Skip(); }

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_IMPORTCALC
    virtual    void OnImportCalcClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_NEW
    virtual    void OnNewClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_OPEN
    virtual    void OnOpenClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_CLOSE
    virtual    void OnCloseClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SAVE
    virtual    void OnSaveClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SAVEAS
    virtual    void OnSaveasClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_SAVE_THUMB
    virtual    void OnSaveThumbClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_DUMPSG
    virtual    void OnDumpsgClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_EXIT
    virtual    void quitMenuItemClickCB( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_UNDO
    virtual    void OnUndoClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_REDO
    virtual    void OnRedoClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_CUT
    virtual    void OnCutClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_COPY
    virtual    void OnCopyClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_PASTE
    virtual    void OnPasteClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_CLEAR
    virtual    void OnClearClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_DELETE
    virtual    void OnDeleteClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_SELECTALL
    virtual    void OnSelectallClick( wxCommandEvent& event );

    virtual void OnSelectWithinClick(wxCommandEvent& event) { event.Skip(); }

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_SELECT_MOLECULE
    virtual    void OnSelectMoleculeClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_SELECT_SOLVENT
    virtual    void OnSelectSolventClick( wxCommandEvent& event );

    /// Edit > Distort Bonds...
    virtual    void OnDistortBondsClick( wxCommandEvent& event ) { event.Skip(); }

    /// Edit > Take Coordinates From...
    virtual    void OnTakeCoordsClick( wxCommandEvent& event ) { event.Skip(); }

    /// Edit > Select Protein / Select Ligand (#967)
    virtual    void OnSelectProteinClick( wxCommandEvent& event ) { event.Skip(); }
    virtual    void OnSelectLigandClick( wxCommandEvent& event ) { event.Skip(); }
    virtual    void OnSelectLigandItem( wxCommandEvent& event ) { event.Skip(); }
    virtual    void OnMenuOpen( wxMenuEvent& event ) { event.Skip(); }
    virtual    void OnSelectHeteroClick( wxCommandEvent& event ) { event.Skip(); }
    virtual    void OnUpdateSelectResidueItem( wxUpdateUIEvent& event ) { event.Skip(); }

    /// Edit > Select Ions
    virtual    void OnSelectIonsClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_SELECT_BACKBONE
    virtual    void OnSelectBackboneClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_SELECT_SIDECHAINS
    virtual    void OnSelectSidechainsClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_SELECT_REVERSE
    virtual    void OnSelectReverseClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_UNSELECT
    virtual    void OnUnselectClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_MODE_PREV
    virtual    void OnModePrevClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_MODE_NEXT
    virtual    void OnModeNextClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for wxID_HELP
    virtual    void helpBuilderMenuitemClick( wxCommandEvent& event );

    /// wxEVT_COMMAND_MENU_SELECTED event handler for ID_SUPPORT
    virtual    void helpSupportMenuitemClick( wxCommandEvent& event );

////@end BuilderGUI event handler declarations

////@begin BuilderGUI member function declarations
    /// Retrieves bitmap resources
    wxBitmap GetBitmapResource( const wxString& name );

    /// Retrieves icon resources
    wxIcon GetIconResource( const wxString& name );
////@end BuilderGUI member function declarations

    /// Should we show tooltips?
    static bool ShowToolTips();

////@begin BuilderGUI member variables
    static const wxWindowID ID_SELECT_SIDECHAINS;
    static const wxWindowID ID_IMPORTCALC;
    static const wxWindowID ID_MODE_NEXT;
    static const wxWindowID ID_SELECT_BACKBONE;
    static const wxWindowID ID_FRAME_Builder;
    static const wxWindowID ID_UNSELECT;
    static const wxWindowID ID_IMPORT;
    static const wxWindowID ID_IMPORT_REMOTE;
    static const wxWindowID ID_IMPORT_DATABASE;
    static const wxWindowID ID_OPEN_REMOTE;
    static const wxWindowID ID_SELECT_REVERSE;
    static const wxWindowID ID_SELECT_WITHIN;
    static const wxWindowID ID_SELECT_MOLECULE;
    static const wxWindowID ID_DUMPSG;
    static const wxWindowID ID_SELECT_SOLVENT;
    static const wxWindowID ID_SELECT_IONS;
    static const wxWindowID ID_SELECT_PROTEIN;
    static const wxWindowID ID_SELECT_LIGAND;
    /// First of 16 consecutive ids for the Select Ligand submenu entries.
    static const wxWindowID ID_LIGAND_FIRST;
    wxMenu *p_ligandMenu;
    static const wxWindowID ID_SELECT_HETERO;
    static const wxWindowID ID_DISTORT_BONDS;
    static const wxWindowID ID_TAKE_COORDS;
    static const wxWindowID ID_SAVE_THUMB;
    static const wxWindowID ID_SAVE_IMAGE;
    static const wxWindowID ID_RAYTRACE_IMAGE;
    static const wxWindowID ID_EXPORT_STRUCTURE;
    static const wxWindowID ID_SUPPORT;
    static const wxWindowID ID_MODE_PREV;
////@end BuilderGUI member variables
};

#endif
    // _BUILDERGUI_H_
