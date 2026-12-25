#include "wxviz/LineView.H"
#include <algorithm>
#include <cmath>
#include <vector>
#include "inv/SbLinear.H"
#include "inv/nodes/SoCamera.H"
#include "tdat/LatticeDef.H"
#include "viz/SGFragment.H"
#include "wxviz/SGViewer.H"

static bool layLineAcross(SGViewer& viewer, SGFragment& frag)
{
  SoCamera *cam = viewer.getCamera();
  const int n = frag.numAtoms();
  if (!cam || n < 2) return false;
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
  // A protein, a box of solvent or a crystal has no face to open from.
  if (frag.numAtoms() > 200 || frag.getLattice()) return false;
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
  if (away > 0.2f || across < 0.3f) return false;   // ammonia is not flat; water has 0.39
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
