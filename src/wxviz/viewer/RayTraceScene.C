/**
 * @file
 *
 * The ray tracer's scene for what a viewer shows.  One SoCallbackAction
 * over the viewer's scene: ChemDisplay nodes give their atoms and bonds as
 * exact spheres and cylinders (radii, colours and styles from the same
 * elements ChemDisplay draws with), SoSphere nodes (cell images) give
 * spheres, and every other shape its triangles and line segments.
 */
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>
#include <vector>

#include "wx/wxprec.h"
#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif
#include <wx/image.h>

#include "inv/SbLinear.H"
#include "inv/SbViewportRegion.H"
#include "inv/SoPrimitiveVertex.H"
#include "inv/actions/SoCallbackAction.H"
#include "inv/nodes/SoCamera.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoShape.H"
#include "inv/nodes/SoSphere.H"
#include "inv/nodes/SoText2.H"

#include "inv/ChemKit/ChemBaseData.H"
#include "inv/ChemKit/ChemBaseDataElement.H"
#include "inv/ChemKit/ChemColor.H"
#include "inv/ChemKit/ChemColorElement.H"
#include "inv/ChemKit/ChemDisplay.H"
#include "inv/ChemKit/ChemDisplayParam.H"
#include "inv/ChemKit/ChemDisplayParamElement.H"
#include "inv/ChemKit/ChemRadii.H"
#include "inv/ChemKit/ChemRadiiElement.H"

#include "wxviz/SGViewer.H"
#include "wxviz/RayTraceScene.H"

using raytrace::Vec3;

namespace {

Vec3 v3(const SbVec3f &v) { return Vec3(v[0], v[1], v[2]); }

struct Collector {
  raytrace::Scene *scene = 0;
  SoCamera *camera = 0;
  SbViewVolume volume;
  float pixel = 0.01f;   // world size of one canvas pixel at the focal distance
  int refHeight = 500;
  int aspectW = 1, aspectH = 1;
  int residueStyles = 0;

  void setVolume(const SbViewVolume &vv)
  {
    volume = vv;
    float h = vv.getHeight();
    if (vv.getProjectionType() == SbViewVolume::PERSPECTIVE && camera && vv.getNearDist() > 0)
      h *= camera->focalDistance.getValue() / vv.getNearDist();
    // The height spans the shorter side when the picture is taller than wide.
    pixel = h / std::max(1, refHeight);
  }
};

// Colour and opacity of material index mi in the traversal state.
void material(SoCallbackAction *action, int mi, Vec3 &rgb, float &alpha)
{
  SbColor amb, dif, spec, emi;
  float shin = 0, transp = 0;
  action->getMaterial(amb, dif, spec, emi, shin, transp, mi);
  rgb = Vec3(std::min(1.0f, dif[0] + emi[0]), std::min(1.0f, dif[1] + emi[1]),
             std::min(1.0f, dif[2] + emi[2]));
  alpha = std::min(1.0f, std::max(0.0f, 1.0f - transp));
}

float matrixScale(const SbMatrix &m)
{
  SbVec3f x;
  m.multDirMatrix(SbVec3f(1, 0, 0), x);
  return x.length();
}

void addLine(Collector *c, const Vec3 &a, const Vec3 &b, float radius, const Vec3 &rgb,
             float alpha)
{
  raytrace::Cylinder cy;
  cy.a = a;
  cy.b = b;
  cy.radius = radius;
  cy.rgb = rgb;
  cy.alpha = alpha;
  cy.unlit = true;   // GL draws lines without normals in their plain colour
  c->scene->cylinders.push_back(cy);
}

SoCallbackAction::Response cameraCB(void *data, SoCallbackAction *action, const SoNode *node)
{
  Collector *c = (Collector *)data;
#ifdef OIV_COIN
  //  What the camera set for this viewport, its mapping for the aspect included.
  if (node == c->camera) c->setVolume(action->getViewVolume());
#else
  (void)action;
  (void)node;
  (void)c;
#endif
  return SoCallbackAction::CONTINUE;
}

SoCallbackAction::Response pruneCB(void *, SoCallbackAction *, const SoNode *)
{
  return SoCallbackAction::PRUNE;
}

SoCallbackAction::Response sphereCB(void *data, SoCallbackAction *action, const SoNode *node)
{
  Collector *c = (Collector *)data;
  if (action->getDrawStyle() == SoDrawStyle::INVISIBLE) return SoCallbackAction::PRUNE;
  const SbMatrix &m = action->getModelMatrix();
  SbVec3f centre;
  m.multVecMatrix(SbVec3f(0, 0, 0), centre);
  raytrace::Sphere s;
  s.centre = v3(centre);
  s.radius = ((const SoSphere *)node)->radius.getValue() * matrixScale(m);
  material(action, 0, s.rgb, s.alpha);
  s.unlit = action->getLightModel() == SoLightModel::BASE_COLOR;
  c->scene->spheres.push_back(s);
  return SoCallbackAction::PRUNE;
}

void triangleCB(void *data, SoCallbackAction *action, const SoPrimitiveVertex *v1,
                const SoPrimitiveVertex *v2, const SoPrimitiveVertex *v3p)
{
  Collector *c = (Collector *)data;
  const SoDrawStyle::Style ds = action->getDrawStyle();
  if (ds == SoDrawStyle::INVISIBLE || ds == SoDrawStyle::POINTS) return;
  const SoPrimitiveVertex *v[3] = {v1, v2, v3p};
  const SbMatrix &m = action->getModelMatrix();
  raytrace::Triangle t;
  t.unlit = action->getLightModel() == SoLightModel::BASE_COLOR;
  float alpha = 0;
  bool normals = true;
  for (int k = 0; k < 3; k++) {
    SbVec3f p, n;
    m.multVecMatrix(v[k]->getPoint(), p);
    m.multDirMatrix(v[k]->getNormal(), n);
    t.p[k] = v3(p);
    if (n.length() > 0) {
      n.normalize();
      t.n[k] = v3(n);
    } else {
      normals = false;
    }
    float a;
    material(action, v[k]->getMaterialIndex(), t.rgb[k], a);
    alpha += a / 3;
  }
  t.alpha = alpha;
  t.hasNormals = normals;
  if (ds == SoDrawStyle::LINES) {
    //  A mesh surface: its edges (each shared edge twice; they coincide).
    const float r = 0.5f * std::max(1.0f, action->getLineWidth()) * c->pixel;
    for (int k = 0; k < 3; k++)
      addLine(c, t.p[k], t.p[(k + 1) % 3], r, t.rgb[k], t.alpha);
    return;
  }
  c->scene->triangles.push_back(t);
}

void lineCB(void *data, SoCallbackAction *action, const SoPrimitiveVertex *v1,
            const SoPrimitiveVertex *v2)
{
  Collector *c = (Collector *)data;
  if (action->getDrawStyle() == SoDrawStyle::INVISIBLE) return;
  const SbMatrix &m = action->getModelMatrix();
  SbVec3f a, b;
  m.multVecMatrix(v1->getPoint(), a);
  m.multVecMatrix(v2->getPoint(), b);
  Vec3 rgb;
  float alpha;
  material(action, v1->getMaterialIndex(), rgb, alpha);
  addLine(c, v3(a), v3(b), 0.5f * std::max(1.0f, action->getLineWidth()) * c->pixel, rgb, alpha);
}

// Index ranges of a ChemDisplay field: (start, count), count -1 for the rest.
template <class F>
void eachIndex(const MFVec2i &ranges, int total, F f)
{
  for (int i = 0; i < ranges.getNum(); i++) {
    int32_t start, count;
    ranges[i].getValue(start, count);
    const int end = count == CHEM_DISPLAY_USE_REST_OF_ATOMS ? total : std::min(total, start + count);
    for (int k = std::max(0, start); k < end; k++) f(k);
  }
}

SoCallbackAction::Response chemCB(void *data, SoCallbackAction *action, const SoNode *node)
{
  Collector *c = (Collector *)data;
  const ChemDisplay *cd = (const ChemDisplay *)node;
  SoState *state = action->getState();
  ChemBaseData *chem = ChemBaseDataElement::get(state);
  ChemDisplayParam *cdp = ChemDisplayParamElement::get(state);
  ChemRadii *radii = ChemRadiiElement::get(state);
  ChemColor *colors = ChemColorElement::get(state);
  if (!chem || !cdp || !radii || !colors) return SoCallbackAction::PRUNE;
  if (cdp->residueDisplayStyle.getValue() != ChemDisplayParam::DISPLAY_RESIDUES_NONE &&
      cd->residueIndex.getNum() > 0)
    c->residueStyles++;
  const int style = cdp->displayStyle.getValue();
  if (style == ChemDisplayParam::DISPLAY_NONE) return SoCallbackAction::PRUNE;

  const int nAtoms = chem->getNumberOfAtoms(), nBonds = chem->getNumberOfBonds();
  const SbMatrix &m = action->getModelMatrix();
  const float scale = matrixScale(m);
  const bool doH = cdp->showHydrogens.getValue();
  const bool balls = style == ChemDisplayParam::DISPLAY_CPK ||
                     style == ChemDisplayParam::DISPLAY_BALLSTICK ||
                     style == ChemDisplayParam::DISPLAY_BALLWIRE;
  const bool sticks = style == ChemDisplayParam::DISPLAY_STICK ||
                      style == ChemDisplayParam::DISPLAY_BALLSTICK;
  const bool wires = style == ChemDisplayParam::DISPLAY_WIREFRAME ||
                     style == ChemDisplayParam::DISPLAY_BALLWIRE;
  float radScale = cdp->atomRadiiScaleFactor.getValue();
  if (style == ChemDisplayParam::DISPLAY_BALLSTICK || style == ChemDisplayParam::DISPLAY_BALLWIRE)
    radScale *= cdp->ballStickSphereScaleFactor.getValue();
  const float opacity = std::min(1.0f, std::max(0.05f, cdp->atomOpacity.getValue()));
  const float bondRad = (sticks ? cdp->bondCylinderRadius.getValue()
                                : 0.5f * std::max(1.0f, cdp->bondWireframeLineWidth.getValue()) *
                                      c->pixel / std::max(scale, 1e-6f));

  auto pos = [&](int i) {
    SbVec3f p;
    m.multVecMatrix(chem->getAtomCoordinates(i), p);
    return v3(p);
  };
  auto atomColour = [&](int i) {
    const int n = colors->atomColor.getNum();
    int k = 0;
    switch (colors->atomColorBinding.getValue()) {
      case ChemColor::ATOM_PER_ATOM: k = i; break;
      case ChemColor::ATOM_PER_ATOM_INDEXED: k = chem->getAtomIndex(i); break;
      default: k = 0; break;
    }
    if (k < 0 || k >= n) k = 0;
    return n > 0 ? v3(colors->atomColor[k]) : Vec3(0.7f, 0.7f, 0.7f);
  };
  auto atomRadius = [&](int i) {
    const int n = radii->atomRadii.getNum();
    int k = 0;
    switch (radii->atomRadiiBinding.getValue()) {
      case ChemRadii::RADII_PER_ATOM: k = i; break;
      case ChemRadii::RADII_PER_ATOM_INDEXED: k = chem->getAtomIndex(i); break;
      default: k = 0; break;
    }
    if (k < 0 || k >= n) k = 0;
    return (n > 0 ? radii->atomRadii[k] : 1.0f) * radScale;
  };
  auto bondColours = [&](int b, int from, int to, Vec3 &cf, Vec3 &ct) {
    const int n = colors->bondColor.getNum();
    int k = -1;
    switch (colors->bondColorBinding.getValue()) {
      case ChemColor::BOND_OVERALL: k = 0; break;
      case ChemColor::BOND_PER_BOND: k = b; break;
      case ChemColor::BOND_PER_BOND_INDEXED: k = chem->getBondIndex(b); break;
      default: break;
    }
    if (k >= 0 && k < n) {
      cf = ct = v3(colors->bondColor[k]);
    } else {
      cf = atomColour(from);
      ct = atomColour(to);
    }
  };
  auto sphere = [&](const Vec3 &p, float r, const Vec3 &rgb, float alpha) {
    raytrace::Sphere s;
    s.centre = p;
    s.radius = r;
    s.rgb = rgb;
    s.alpha = alpha;
    c->scene->spheres.push_back(s);
  };
  auto cylinder = [&](const Vec3 &a, const Vec3 &b, float r, const Vec3 &rgb, bool caps) {
    raytrace::Cylinder cy;
    cy.a = a;
    cy.b = b;
    cy.radius = r;
    cy.rgb = rgb;
    cy.caps = caps;
    c->scene->cylinders.push_back(cy);
  };

  if (balls) {
    eachIndex(cd->atomIndex, nAtoms, [&](int i) {
      if (!doH && chem->getAtomicNumber(i) == 1) return;
      sphere(pos(i), atomRadius(i) * scale, atomColour(i), opacity);
    });
  }
  std::set<int> bonded;
  if (sticks || wires) {
    const float r = bondRad * scale;
    eachIndex(cd->bondIndex, nBonds, [&](int b) {
      const int from = chem->getBondFrom(b), to = chem->getBondTo(b);
      if (from < 0 || to < 0 || from >= nAtoms || to >= nAtoms) return;
      if (!doH && (chem->getAtomicNumber(from) == 1 || chem->getAtomicNumber(to) == 1)) return;
      Vec3 a = pos(from), e = pos(to);
      Vec3 cf, ct;
      bondColours(b, from, to, cf, ct);
      if (balls) {
        //  As ChemDisplay: the visible part runs from sphere to sphere, less
        //  5 % of the bond at each end, and the colours meet in its middle.
        const Vec3 d = e - a;
        const float len = std::sqrt(raytrace::dot(d, d));
        if (len <= 0) return;
        const float t1 = atomRadius(from) * scale / len - 0.05f;
        const float t2 = atomRadius(to) * scale / len - 0.05f;
        if (t1 > 0) a = a + d * t1;
        if (t2 > 0) e = e - d * t2;
        if (t1 + t2 >= 1) return;   // the spheres touch: no bond to see
      } else {
        bonded.insert(from);
        bonded.insert(to);
      }
      const Vec3 mid = (a + e) * 0.5f;
      const bool same = cf.x == ct.x && cf.y == ct.y && cf.z == ct.z;
      if (same) {
        cylinder(a, e, r, cf, balls);
      } else {
        cylinder(a, mid, r, cf, balls);
        cylinder(mid, e, r, ct, balls);
      }
    });
    if (!balls) {
      //  Round joints at the atoms, and a small ball for an atom without bonds.
      eachIndex(cd->atomIndex, nAtoms, [&](int i) {
        if (!doH && chem->getAtomicNumber(i) == 1) return;
        const bool joint = bonded.count(i) > 0;
        sphere(pos(i), joint ? r : std::max(3 * r, 0.1f * scale), atomColour(i), 1.0f);
      });
    }
  }
  return SoCallbackAction::PRUNE;
}

}

void RayTraceScene::collect(SGViewer *viewer, int width, int height, int refHeight,
                            raytrace::Scene &scene, std::string *notes)
{
  Collector c;
  c.scene = &scene;
  c.camera = viewer->getCamera();
  c.refHeight = refHeight;
  const float aspect = (float)width / std::max(1, height);
  if (c.camera) {
    //  The camera's own volume, as Coin's ADJUST_CAMERA mapping gives it for
    //  this aspect: a tall picture widens the height to keep the width.
    SbViewVolume vv = c.camera->getViewVolume(aspect);
    if (aspect < 1) vv.scale(1.0f / aspect);
    c.setVolume(vv);
  }

#ifdef OIV_COIN
  SoCallbackAction action(SbViewportRegion((short)std::min(width, 32767),
                                           (short)std::min(height, 32767)));
#else
  SoCallbackAction action;
#endif
  action.addPostCallback(SoCamera::getClassTypeId(), cameraCB, &c);
  action.addPreCallback(ChemDisplay::getClassTypeId(), chemCB, &c);
  action.addPreCallback(SoSphere::getClassTypeId(), sphereCB, &c);
  action.addPreCallback(SoText2::getClassTypeId(), pruneCB, &c);
  action.addTriangleCallback(SoShape::getClassTypeId(), triangleCB, &c);
  action.addLineSegmentCallback(SoShape::getClassTypeId(), lineCB, &c);
  action.apply(viewer->getTopNode());

  const SbViewVolume &vv = c.volume;
  SbLine l00, l10, l01;
  vv.projectPointToLine(SbVec2f(0, 0), l00);
  vv.projectPointToLine(SbVec2f(1, 0), l10);
  vv.projectPointToLine(SbVec2f(0, 1), l01);
  raytrace::Camera &cam = scene.camera;
  cam.ortho = vv.getProjectionType() == SbViewVolume::ORTHOGRAPHIC;
  cam.eye = v3(vv.getProjectionPoint());
  cam.dir = v3(vv.getProjectionDirection());
  cam.corner = v3(l00.getPosition());
  cam.du = v3(l10.getPosition()) - cam.corner;
  cam.dv = v3(l01.getPosition()) - cam.corner;

  if (notes) {
    notes->clear();
    if (c.residueStyles > 0) *notes = "residue styles (ribbons, tubes) are not ray-traced yet";
  }
}

bool RayTraceScene::image(SGViewer *viewer, const std::string &pngPath,
                          const raytrace::Options &opt, std::string &msg,
                          raytrace::Stats *stats)
{
  msg.clear();
  raytrace::Scene scene;
  std::string notes;
  collect(viewer, opt.width, opt.height, viewer->GetSize().GetHeight(), scene, &notes);
  std::vector<unsigned char> rgb;
  if (!raytrace::render(scene, opt, rgb, stats, &msg)) return false;
  wxImage img(opt.width, opt.height, false);
  memcpy(img.GetData(), rgb.data(), rgb.size());
  if (!img.SaveFile(wxString::FromUTF8(pngPath.c_str()), wxBITMAP_TYPE_PNG)) {
    msg = "cannot write " + pngPath;
    return false;
  }
  msg = notes;
  return true;
}
