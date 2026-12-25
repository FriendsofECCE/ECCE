// Camera placement shared by panels: one framing for the pocket views (the
// Poses panel's Pocket view and the binding-pocket picker), so the two cannot
// drift apart.
#ifndef CAMERAFIT_H
#define CAMERAFIT_H

#include "inv/SbBox.H"
#include "inv/SbLinear.H"

class SGViewer;

/// Moves the viewer's camera along its own view axis, orientation kept, so
/// `bbox` fills the view (viewAll's bounding sphere leaves a small box a speck
/// in a tall, narrow viewer).  Returns the box diagonal, or -1 with no camera.
float fitCameraToBox(SGViewer& viewer, const SbBox3f& bbox);

#endif
