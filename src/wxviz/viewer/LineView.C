#include "wxviz/LineView.H"
#include <cmath>
#include "inv/SbLinear.H"
#include "inv/nodes/SoCamera.H"
#include "tdat/LatticeDef.H"
#include "viz/SGFragment.H"
#include "wxviz/SGViewer.H"

bool layLineAcross(SGViewer& viewer, SGFragment& frag)
{
  SoCamera *cam = viewer.getCamera();
  const int n = frag.numAtoms();
  if (!cam || n < 2 || frag.getLattice()) return false;
  // The line runs through the first atom and the one farthest from it.
  const SbVec3f first = frag.getAtomCoordinates(0);
  SbVec3f right(0, 0, 0);
  for (int i = 1; i < n; i++) {
    const SbVec3f d = frag.getAtomCoordinates(i) - first;
    if (d.length() > right.length()) right = d;
  }
  if (right.length() < 0.1f) return false;
  right.normalize();
  for (int i = 1; i < n; i++) {
    const SbVec3f d = frag.getAtomCoordinates(i) - first;
    if ((d - right * d.dot(right)).length() > 0.1f) return false;   // angstrom
  }

  SbVec3f wasRight, wasUp, wasBack;
  const SbRotation was = cam->orientation.getValue();
  was.multVec(SbVec3f(1, 0, 0), wasRight);
  was.multVec(SbVec3f(0, 1, 0), wasUp);
  was.multVec(SbVec3f(0, 0, 1), wasBack);
  if (std::fabs(right.dot(wasRight)) > 0.98f) return false;
  if (right.dot(wasRight) < -0.01f) right = -right;
  // As little turning as the line allows: in the plane of the screen, or,
  // seen from its end, about the old vertical.
  SbVec3f up, back;
  if (std::fabs(right.dot(wasBack)) < 0.7f) {
    back = wasBack - right * wasBack.dot(right);
    back.normalize();
    up = back.cross(right);
  } else {
    up = wasUp - right * wasUp.dot(right);
    up.normalize();
    back = right.cross(up);
  }
  cam->orientation = SbRotation(SbMatrix(
      right[0], right[1], right[2], 0, up[0], up[1], up[2], 0,
      back[0], back[1], back[2], 0, 0, 0, 0, 1));
  viewer.viewAll();
  return true;
}
