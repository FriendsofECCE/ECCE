/**
 * @file
 *
 *
 */

#include "wx/wxprec.h"

#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif

#include "wxgui/ewxTextEntryDialog.H"


/**
 * Constructor.
 * Override styles with ecce styles.
 */
ewxTextEntryDialog::ewxTextEntryDialog(wxWindow* parent,
                                       const wxString& message,
                                       const wxString& caption,
                                       const wxString& defaultValue,
                                       long style, const wxPoint& pos )
  : wxTextEntryDialog(parent, message, caption, defaultValue, style, pos),
    ewxStyledWindow()
{
  setStyles(this, true);
  // The styles change the fonts after wx sized the dialog; without a refit
  // the buttons are cut off at the bottom (seen on Windows).
  if (GetSizer()) GetSizer()->SetSizeHints(this);
}


// Names become folder names on the data server and in job scripts, where
// a space breaks paths; turning it into '_' as typed beats rejecting it.
void ewxTextEntryDialog::spacesToUnderscores()
{
  if (!m_textctrl) return;
  m_textctrl->Bind(wxEVT_TEXT, [this](wxCommandEvent& ev) {
    wxString v = m_textctrl->GetValue();
    if (v.Find(' ') != wxNOT_FOUND) {
      long at = m_textctrl->GetInsertionPoint();
      v.Replace(" ", "_");
      m_textctrl->ChangeValue(v);
      m_textctrl->SetInsertionPoint(at);
    }
    ev.Skip();
  });
}


void ewxTextEntryDialog::addChoices(const wxString& label,
                                    const wxArrayString& choices)
{
  if (!m_textctrl || !m_textctrl->GetContainingSizer() || p_choices) return;
  p_choices = new wxRadioBox(this, wxID_ANY, label, wxDefaultPosition,
                             wxDefaultSize, choices, 1, wxRA_SPECIFY_COLS);
  // The field keeps the focus: the box comes after it in the tab order.
  p_choices->MoveAfterInTabOrder(m_textctrl);
  wxSizer *sizer = m_textctrl->GetContainingSizer();
  size_t at = 0;
  while (at < sizer->GetItemCount() &&
         sizer->GetItem(at)->GetWindow() != m_textctrl) at++;
  sizer->Insert(at + 1, p_choices, 0, wxEXPAND | wxALL, 10);
  if (GetSizer()) GetSizer()->SetSizeHints(this);
}


/**
 * Destructor.
 */
ewxTextEntryDialog::~ewxTextEntryDialog()
{
}
