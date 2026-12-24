#include "inv/actions/SoGLRenderAction.H"
#include "inv/elements/SoViewVolumeElement.H"
#include "inv/elements/SoViewportRegionElement.H"

#include <cmath>
#include <vector>

#include "viz/MeasureLabels.H"

namespace {
struct Box { float x, y, w; };
std::vector<Box> placed;
bool drawing = false;

bool isFree(const Box &b)
{
  for (const Box &o : placed)
    if (b.x < o.x + o.w && o.x < b.x + b.w &&
        std::fabs(b.y - o.y) < MeasureLabels::HEIGHT) return false;
  return true;
}
}

void MeasureLabels::announce()
{
  if (drawing) placed.clear();
  drawing = false;
}

SbVec3f MeasureLabels::place(SoGLRenderAction *action, const SbVec3f &wanted,
                             int letters)
{
  drawing = true;
  SoState *state = action->getState();
  const SbViewVolume &vv = SoViewVolumeElement::get(state);
  const SbVec2s win = SoViewportRegionElement::get(state).getViewportSizePixels();
  // How many pixels up a small step along the view's up direction is; the
  // step stays in a plane parallel to the screen, so the ratio is constant.
  // From two points of a view plane: SGI's Inventor has no getViewUp().
  const float nearDist = vv.getNearDist();
  SbVec3f up = vv.getPlanePoint(nearDist, SbVec2f(0.5f, 1.0f)) -
               vv.getPlanePoint(nearDist, SbVec2f(0.5f, 0.0f));
  up.normalize();
  SbVec3f p, q;
  vv.projectToScreen(wanted, p);
  vv.projectToScreen(wanted + up, q);
  const float perUnit = (q[1] - p[1]) * win[1];

  Box b = {p[0] * win[0], p[1] * win[1], LETTER * letters};
  float shift = 0;
  if (perUnit > 1e-3f) {
    const float y0 = b.y, line = HEIGHT + 2;
    static const int tries[] = {0, 1, -1, 2, -2, 3, -3};
    for (int t : tries) {
      b.y = y0 + t * line;
      if (isFree(b)) { shift = t * line; break; }
    }
    b.y = y0 + shift;
  }
  placed.push_back(b);
  return shift == 0 ? wanted : wanted + (shift / perUnit) * up;
}
