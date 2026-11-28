#include "CameraFit.H"
#include <algorithm>
#include <cmath>
#include "inv/nodes/SoCamera.H"
#include "inv/nodes/SoOrthographicCamera.H"
#include "inv/nodes/SoPerspectiveCamera.H"
#include "wxviz/SGViewer.H"

// The box's corners are measured in the camera's own frame, which is what
// makes a box seen edge-on fit as tightly as one seen face-on.
float fitCameraToBox(SGViewer& viewer, const SbBox3f& bbox)
{
  SoCamera *cam = viewer.getCamera();
  if (!cam || bbox.isEmpty()) return -1;
  const SbVec3f centre = bbox.getCenter();
  const SbRotation rot = cam->orientation.getValue();
  SbVec3f right, up, back;
  rot.multVec(SbVec3f(1, 0, 0), right);
  rot.multVec(SbVec3f(0, 1, 0), up);
  rot.multVec(SbVec3f(0, 0, 1), back);
  const SbVec3f lo = bbox.getMin(), hi = bbox.getMax();
  float hx = 0, hy = 0, hz = 0;
  for (int i = 0; i < 8; i++) {
    const SbVec3f d = SbVec3f((i & 1) ? hi[0] : lo[0], (i & 2) ? hi[1] : lo[1],
                              (i & 4) ? hi[2] : lo[2]) - centre;
    hx = std::max(hx, std::fabs(d.dot(right)));
    hy = std::max(hy, std::fabs(d.dot(up)));
    hz = std::max(hz, std::fabs(d.dot(back)));
  }
  const float aspect = viewer.getViewportRegion().getViewportAspectRatio();
  // ADJUST_CAMERA maps the height angle onto the shorter side of the viewport.
  const float half = 1.05f * (aspect < 1 ? std::max(hx, hy * aspect)
                                         : std::max(hy, hx / aspect));
  float dist = hz + 1.0f;
  if (cam->isOfType(SoPerspectiveCamera::getClassTypeId())) {
    const float angle = ((SoPerspectiveCamera*)cam)->heightAngle.getValue();
    dist = hz + half / std::tan(angle / 2);
  } else if (cam->isOfType(SoOrthographicCamera::getClassTypeId())) {
    ((SoOrthographicCamera*)cam)->height = 2 * half;
  }
  cam->position = centre + back * dist;
  cam->focalDistance = dist;
  cam->nearDistance = std::max(0.1f, dist - 2 * hz);
  cam->farDistance = dist + 2 * hz;
  float dx, dy, dz;
  bbox.getSize(dx, dy, dz);
  return std::sqrt(dx * dx + dy * dy + dz * dz);
}
