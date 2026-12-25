#ifndef LINEVIEW_H
#define LINEVIEW_H

class SGFragment;
class SGViewer;

/// The view a structure opens with.  Turns the camera (never the atoms) to
/// the face of a flat structure, its longest direction across the screen, or
/// lays a linear one across the screen, and frames it.
/// A structure that is not flat, or already seen from its face, a crystal and
/// anything over 200 atoms keep the view; returns whether the camera turned.
bool faceFlatStructure(SGViewer& viewer, SGFragment& frag);

#endif
