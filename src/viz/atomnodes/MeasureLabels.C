#include "inv/actions/SoGLRenderAction.H"
#include "inv/elements/SoViewVolumeElement.H"
#include "inv/elements/SoViewportRegionElement.H"

#include <algorithm>
#include <cmath>
#include <vector>

#include "viz/MeasureLabels.H"

namespace {
const float NEAR_EDGE = 4 * MeasureLabels::HEIGHT;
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
  // From points of a view plane: SGI's Inventor has no getViewUp().
  const float nearDist = vv.getNearDist();
  const SbVec3f corner = vv.getPlanePoint(nearDist, SbVec2f(0.0f, 0.0f));
  SbVec3f up = vv.getPlanePoint(nearDist, SbVec2f(0.0f, 1.0f)) - corner;
  SbVec3f right = vv.getPlanePoint(nearDist, SbVec2f(1.0f, 0.0f)) - corner;
  up.normalize();
  right.normalize();
  SbVec3f p, q;
  vv.projectToScreen(wanted, p);
  vv.projectToScreen(wanted + up, q);
  const float perUnit = (q[1] - p[1]) * win[1];

  Box b = {p[0] * win[0], p[1] * win[1], LETTER * letters};
  const float x = b.x, y = b.y;
  if (perUnit > 1e-3f) {
    // The middle of a short bond can lie just outside while its atoms show;
    // far outside there is nothing of the measure to see, and no number.
    const float maxX = win[0] - b.w, maxY = win[1] - HEIGHT;
    const float inX = std::max(0.0f, std::min(x, maxX));
    const float inY = std::max(0.0f, std::min(y, maxY));
    const bool inside = maxX > 0 && maxY > 0 && std::fabs(inX - x) <= NEAR_EDGE &&
                        std::fabs(inY - y) <= NEAR_EDGE;
    if (inside) { b.x = inX; b.y = inY; }
    const float y0 = b.y, line = HEIGHT + 2;
    bool found = false;
    static const int tries[] = {0, 1, -1, 2, -2, 3, -3};
    for (int t : tries) {
      b.y = y0 + t * line;
      if (inside && (b.y < 0 || b.y > maxY)) continue;
      if (isFree(b)) { found = true; break; }
    }
    if (!found) b.y = y0;
  }
  placed.push_back(b);
  if (b.x == x && b.y == y) return wanted;
  return wanted + ((b.x - x) / perUnit) * right + ((b.y - y) / perUnit) * up;
}
