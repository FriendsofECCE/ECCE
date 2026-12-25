#ifndef LINEVIEW_H
#define LINEVIEW_H

class SGFragment;
class SGViewer;

/// Turns the camera (never the atoms) so that a molecule whose atoms lie on
/// one line (two atoms or more) is seen from its side, the line across the
/// screen, and frames it.  From its end it looks like a single atom.
/// Returns whether the camera turned; anything else, and a crystal, whose
/// atoms on a line say nothing about it, keeps the view.
bool layLineAcross(SGViewer& viewer, SGFragment& frag);

#endif
