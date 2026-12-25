#include "CameraFit.H"
#include <algorithm>
#include <cmath>
#include <vector>
#include "inv/nodes/SoCamera.H"
#include "inv/nodes/SoOrthographicCamera.H"
#include "inv/nodes/SoPerspectiveCamera.H"
#include "viz/SGFragment.H"
#include "wxviz/LineView.H"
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

namespace {
// Removes from `m` (symmetric) what lies along its largest axis, returned.
SbVec3f takeLargestAxis(double m[3][3])
{
  double v[3] = {0, 0, 0}, best = 0;
  for (int i = 0; i < 3; i++)
    if (m[i][i] > best) {
      best = m[i][i];
      for (int j = 0; j < 3; j++) v[j] = m[i][j];
    }
  double value = 0;
  for (int it = 0; it < 200; it++) {
    double w[3], n = 0;
    for (int i = 0; i < 3; i++) {
      w[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
      n += w[i] * w[i];
    }
    n = std::sqrt(n);
    if (n < 1e-9) return SbVec3f(0, 0, 0);
    for (int i = 0; i < 3; i++) v[i] = w[i] / n;
    value = n;
  }
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) m[i][j] -= value * v[i] * v[j];
  return SbVec3f((float)v[0], (float)v[1], (float)v[2]);
}
}

bool faceFlatStructure(SGViewer& viewer, SGFragment& frag)
{
  if (layLineAcross(viewer, frag)) return true;
  std::vector<SbVec3f> atoms;
  for (int i = 0; i < frag.numAtoms(); i++)
    atoms.push_back(frag.getAtomCoordinates(i));
  SoCamera *cam = viewer.getCamera();
  if (!cam || atoms.size() < 3) return false;
  SbVec3f centre(0, 0, 0);
  for (const SbVec3f& a : atoms) centre += a;
  centre /= (float)atoms.size();
  double m[3][3] = {{0}};
  for (const SbVec3f& a : atoms) {
    const SbVec3f d = a - centre;
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++) m[i][j] += d[i] * d[j];
  }
  SbVec3f right = takeLargestAxis(m);
  const SbVec3f second = takeLargestAxis(m);
  SbVec3f back = right.cross(second);
  if (back.length() < 0.5f) return false;
  back.normalize();
  float across = 0, away = 0;                   // in angstrom
  for (const SbVec3f& a : atoms) {
    away = std::max(away, std::fabs((a - centre).dot(back)));
    across = std::max(across, std::fabs((a - centre).dot(second)));
  }
  if (away > 0.3f || across < 0.5f) return false;   // not flat, or a line
  SbVec3f wasRight, wasBack;
  const SbRotation was = cam->orientation.getValue();
  was.multVec(SbVec3f(1, 0, 0), wasRight);
  was.multVec(SbVec3f(0, 0, 1), wasBack);
  if (std::fabs(back.dot(wasBack)) > 0.9f) return false;
  if (back.dot(wasBack) < 0) back = -back;
  if (right.dot(wasRight) < 0) right = -right;
  const SbVec3f up = back.cross(right);
  cam->orientation = SbRotation(SbMatrix(
      right[0], right[1], right[2], 0, up[0], up[1], up[2], 0,
      back[0], back[1], back[2], 0, 0, 0, 0, 1));
  viewer.viewAll();
  return true;
}
