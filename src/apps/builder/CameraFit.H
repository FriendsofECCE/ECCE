// Camera placement shared by panels: one framing for the pocket views (the
// Poses panel's Pocket view and the binding-pocket picker), so the two cannot
// drift apart, and the view of a flat molecule.
#ifndef CAMERAFIT_H
#define CAMERAFIT_H

#include "inv/SbBox.H"
#include "inv/SbLinear.H"

class SGFragment;
class SGViewer;

/// Moves the viewer's camera along its own view axis, orientation kept, so
/// `bbox` fills the view (viewAll's bounding sphere leaves a small box a speck
/// in a tall, narrow viewer).  Returns the box diagonal, or -1 with no camera.
float fitCameraToBox(SGViewer& viewer, const SbBox3f& bbox);

/// Turns the camera (never the atoms) to the face of a flat structure seen
/// from its side, its longest direction across the screen, and frames it.
/// A linear one is laid across the screen (LineView.H).
/// A structure that is not flat, or already seen from its face, keeps the
/// view; returns whether the camera turned.
bool faceFlatStructure(SGViewer& viewer, SGFragment& frag);

#endif
