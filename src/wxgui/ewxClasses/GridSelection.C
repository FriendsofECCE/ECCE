#include "wxgui/GridSelection.H"
#include "wx/wx.h"
#include "wx/grid.h"
#include "wx/settings.h"

void readableSelection(wxGrid *grid)
{
  auto colour = [grid](bool focused) {
    if (focused) {
      grid->SetSelectionForeground(wxSystemSettings::GetColour(wxSYS_COLOUR_HIGHLIGHTTEXT));
      return;
    }
    // The grey wx draws without the focus; dark themes have a dark one.
    const wxColour grey = wxSystemSettings::GetColour(wxSYS_COLOUR_BTNSHADOW);
    const double light = 0.299*grey.Red() + 0.587*grey.Green() + 0.114*grey.Blue();
    grid->SetSelectionForeground(light > 117 ? *wxBLACK : *wxWHITE);
  };
  // wx redraws the selection itself when the focus comes or goes.
  wxWindow *cells = grid->GetGridWindow();
  cells->Bind(wxEVT_SET_FOCUS, [colour](wxFocusEvent& ev) { colour(true); ev.Skip(); });
  cells->Bind(wxEVT_KILL_FOCUS, [colour](wxFocusEvent& ev) { colour(false); ev.Skip(); });
  colour(grid->HasFocus());
}
