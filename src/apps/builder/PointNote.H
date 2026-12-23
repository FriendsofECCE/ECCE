#ifndef POINTNOTE__H
#define POINTNOTE__H

#include <string>

class IPropCalculation;
class PropertyPanel;
class wxSizer;
class wxStaticText;
class wxWindow;

/**
 * Orbital-based panels (Density Map, Density Profile, MOs, MO Diagram) read
 * the calculation's orbitals.  Most parsers keep only the last computed
 * point of a scan or IRC; ECCE-QM stores every point's and the panels follow
 * the point selected in the scan or IRC panel.  The text saying which point
 * the orbitals belong to; empty for any other calculation.
 */
std::string orbitalPointNote(IPropCalculation *calc);

/** Puts the note as a line of its own at the top of <sizer>; 0 if there is none. */
wxStaticText *addOrbitalPointNote(wxWindow *parent, wxSizer *sizer,
                                  IPropCalculation *calc);

/** What the diamond on a path's curve means, in the hover readout. */
static const char *const POINT_MARK_TEXT =
    "Charges, dipole: this point";

/**
 * The row of the scan/IRC table whose structure the calculation's single-point
 * results (charges, moments, total energy) belong to; -1 if not a path or not
 * known (an IRC whose two ends have the same energy).
 */
int propertiesPoint(IPropCalculation *calc);

/**
 * Sets the line at the top of a panel that names the scan/IRC point its
 * numbers belong to.  Adds it to the panels showing one structure's data;
 * for any other panel only an existing orbital note is refreshed.
 */
void updatePointNote(PropertyPanel *panel);

/** The same for every built panel of the calculation in <owner>. */
void updatePointNotes(IPropCalculation *calc, const wxWindow *owner);

/**
 * Makes the scan/IRC point <tableIndex> (shown as row <row>, 0-based, of the
 * panel's table) the selected one and updates the notes.  Where the
 * calculation stores per-point orbitals it returns that point's from now on,
 * and the open orbital panels re-read them.
 */
void selectPathPoint(IPropCalculation *calc, int tableIndex, int row,
                     const wxWindow *owner);

#endif
