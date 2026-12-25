#ifndef GRIDSELECTION_H
#define GRIDSELECTION_H

class wxGrid;

/// Keeps the text of selected cells readable while the grid has no focus: wx
/// then draws a grey background but keeps the text colour of the focused
/// state (white on light grey).  Every wxGrid that selects needs it; ewxGrid
/// calls it itself.
void readableSelection(wxGrid *grid);

#endif
