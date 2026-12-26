/**
 * @file
 *
 *
 */
#ifndef _EWXTEXTENTRYDIALOG_H  
#define _EWXTEXTENTRYDIALOG_H  

#include <wx/radiobox.h>
#include "wx/textdlg.h"
#include "wxgui/ewxStyledWindow.H"

/**
 * Subclass wxTextEntryDialog to provide style changes.
 */
class ewxTextEntryDialog : public wxTextEntryDialog, public ewxStyledWindow
{
  public:
    ewxTextEntryDialog(wxWindow* parent, const wxString& message,
                       const wxString& caption="Please enter text",
                       const wxString& defaultValue="",
                       long style=wxOK|wxCANCEL|wxCENTRE,
                       const wxPoint& pos = wxDefaultPosition);
    
    virtual ~ewxTextEntryDialog();

    /** For a resource name: a typed space becomes '_' at once. */
    void spacesToUnderscores();

    /** Radio buttons under the text field; the first is chosen. */
    void addChoices(const wxString& label, const wxArrayString& choices);

    /** The chosen button's number, 0 without addChoices(). */
    int choice() const { return p_choices ? p_choices->GetSelection() : 0; }

  private:
    wxRadioBox *p_choices = NULL;
};

#endif
