////////////////////////////////////////////////////////////////////////////////
//  Places the numbers of the measured distances, angles and dihedrals, so that
//  two of them on one bond can both be read (#1499).
////////////////////////////////////////////////////////////////////////////////
#ifndef MEASURE_LABELS_H
#define MEASURE_LABELS_H

#include "inv/SbLinear.H"

class SoGLRenderAction;

namespace MeasureLabels {

/// The size of a label on the screen in pixels: 9 a letter, 15 high.
const float LETTER = 9.0f;
const float HEIGHT = 15.0f;

/// Each measure calls this before its number is drawn, while the scene is
/// traversed: it starts a new picture with no labels placed.
void announce();

/// Where to draw a number of `letters` letters that belongs at `wanted`: there,
/// or some lines higher or lower when a label of this picture is in the way.
/// A label that would lie just outside the view is moved to its edge.
SbVec3f place(SoGLRenderAction *action, const SbVec3f &wanted, int letters);

}

#endif
