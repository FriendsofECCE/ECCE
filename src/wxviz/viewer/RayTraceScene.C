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
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <set>
#include <thread>
#include <vector>

#include "wx/wxprec.h"
#ifndef WX_PRECOMP
#include "wx/wx.h"
#endif
#include <wx/dcmemory.h>
#include <wx/image.h>
#include <wx/progdlg.h>

#include "inv/SbLinear.H"
#include "inv/SbViewportRegion.H"
#include "inv/SoPrimitiveVertex.H"
#include "inv/actions/SoCallbackAction.H"
#include "inv/nodes/SoCamera.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoShape.H"
#include "inv/nodes/SoSphere.H"
#include "inv/nodes/SoShapeHints.H"
#include "inv/nodes/SoText2.H"
#include "inv/nodes/SoVertexProperty.H"
#include "inv/nodes/SoVertexShape.H"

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
  int bondLabels = 0;
  std::vector<RayTraceScene::Label> *labels = 0;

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

SoCallbackAction::Response text2CB(void *data, SoCallbackAction *action, const SoNode *node)
{
  Collector *c = (Collector *)data;
  if (!c->labels || action->getDrawStyle() == SoDrawStyle::INVISIBLE)
    return SoCallbackAction::PRUNE;
  const SoText2 *t = (const SoText2 *)node;
  SbVec3f p;
  action->getModelMatrix().multVecMatrix(SbVec3f(0, 0, 0), p);
  RayTraceScene::Label l;
  l.pos = v3(p);
  float alpha;
  material(action, 0, l.rgb, alpha);
  l.size = std::max(4.0f, action->getFontSize());
  switch (t->justification.getValue()) {
    case SoText2::RIGHT: l.lr = 1; break;
    case SoText2::CENTER: l.lr = 0; break;
    default: l.lr = -1; break;
  }
  //  Lines go down from the first, as SoText2 sets them.
  for (int i = 0; i < t->string.getNum(); i++) {
    l.text = t->string[i].getString();
    l.line = i;
    if (!l.text.empty()) c->labels->push_back(l);
  }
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

// The packed colours of the shape's own SoVertexProperty (isosurface lobes
// keep their colour there), or 0.
const SoMFUInt32 *packedColours(SoCallbackAction *action)
{
  const SoNode *tail = action->getCurPathTail();
  if (!tail || !tail->isOfType(SoVertexShape::getClassTypeId())) return 0;
  const SoNode *vp = ((const SoVertexShape *)tail)->vertexProperty.getValue();
  if (!vp || !vp->isOfType(SoVertexProperty::getClassTypeId())) return 0;
  const SoMFUInt32 &rgba = ((const SoVertexProperty *)vp)->orderedRGBA;
  return rgba.getNum() > 0 ? &rgba : 0;
}

void unpack(uint32_t c, Vec3 &rgb, float &alpha)
{
  rgb = Vec3(((c >> 24) & 255) / 255.0f, ((c >> 16) & 255) / 255.0f, ((c >> 8) & 255) / 255.0f);
  alpha = (c & 255) / 255.0f;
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
  const SoMFUInt32 *packed = packedColours(action);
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
    const int mi = v[k]->getMaterialIndex();
    if (packed)
      unpack((*packed)[packed->getNum() == 1 ? 0 : std::min(std::max(mi, 0), packed->getNum() - 1)],
             t.rgb[k], a);
    else
      material(action, mi, t.rgb[k], a);
    alpha += a / 3;
  }
  t.alpha = alpha;
  t.hasNormals = normals;
  //  A solid shape with a known vertex order is culled by GL: only its
  //  front faces show, so a transparent lobe does not stack its inside.
  if (action->getShapeType() == SoShapeHints::SOLID &&
      action->getVertexOrdering() != SoShapeHints::UNKNOWN_ORDERING) {
    t.cullBack = true;
    if (action->getVertexOrdering() == SoShapeHints::CLOCKWISE) {
      std::swap(t.p[1], t.p[2]);
      std::swap(t.n[1], t.n[2]);
      std::swap(t.rgb[1], t.rgb[2]);
    }
  }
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
  auto world = [&](const SbVec3f &o) {
    SbVec3f p;
    m.multVecMatrix(o, p);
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
      ChemDisplay::BondPiece pieces[4];
      const int np = cd->getBondPieces(b, chem, cdp, sticks, pieces);
      if (np > 0) {
        //  Parallel cylinders or lines, placed by ChemDisplay itself; each
        //  ends inside the ball where it would show, as renderMultiBondCylinders.
        Vec3 cf, ct;
        bondColours(b, from, to, cf, ct);
        if (!balls) {
          bonded.insert(from);
          bonded.insert(to);
        }
        const bool trim = sticks && balls;
        const float R1 = trim ? atomRadius(from) : 0, R2 = trim ? atomRadius(to) : 0;
        for (int k = 0; k < np; k++) {
          const ChemDisplay::BondPiece &pc = pieces[k];
          SbVec3f axis = pc.to - pc.from;
          const float len = axis.length();
          if (len < 1e-6f) continue;
          axis *= 1.0f / len;
          float z1 = pc.cutback, z2 = pc.cutback;
          if (R1 > pc.lateral) z1 += 0.9f * std::sqrt(R1 * R1 - pc.lateral * pc.lateral);
          if (R2 > pc.lateral) z2 += 0.9f * std::sqrt(R2 * R2 - pc.lateral * pc.lateral);
          if (z1 + z2 > 0.9f * len) {
            const float f = 0.9f * len / (z1 + z2);
            z1 *= f;
            z2 *= f;
          }
          const Vec3 pa = world(pc.from + axis * z1), pe = world(pc.to - axis * z2);
          const float pr = sticks ? pc.radius * scale : r;
          const Vec3 mid = (pa + pe) * 0.5f;
          cylinder(pa, mid, pr, cf, sticks);
          cylinder(mid, pe, pr, ct, sticks);
        }
        return;
      }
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
  if (wires) {
    //  The wireframe's circles in aromatic rings.
    std::vector<std::vector<SbVec3f> > rings;
    cd->getAromaticRingPolygons(cdp, rings);
    const float r = bondRad * scale;
    const Vec3 rgb = v3(cdp->aromaticRingColor.getValue());
    for (const std::vector<SbVec3f> &ring : rings)
      for (size_t k = 0; k < ring.size(); k++) {
        const Vec3 p = world(ring[k]), q = world(ring[(k + 1) % ring.size()]);
        cylinder(p, q, r, rgb, false);
        sphere(p, r, rgb, 1.0f);
      }
  }
  if (cdp->showBondLabels.getValue() && cd->bondLabelIndex.getNum() > 0) c->bondLabels++;
  if (c->labels && cdp->showAtomLabels.getValue()) {
    const char *format = cdp->atomLabelString.getValue().getString();
    const int lr = cdp->atomLabelLeftRightJustification.getValue();
    const int tb = cdp->atomLabelTopBottomJustification.getValue();
    eachIndex(cd->atomLabelIndex, nAtoms, [&](int i) {
      if (!doH && chem->getAtomicNumber(i) == 1) return;
      RayTraceScene::Label l;
      l.pos = pos(i);
      l.text = ChemDisplay::atomLabelText(format, i, chem).getString();
      if (l.text.empty()) return;
      const int n = colors->atomLabelColor.getNum();
      l.rgb = colors->atomLabelColorBinding.getValue() == ChemColor::ATOM_LABEL_PER_ATOM || n == 0
                  ? atomColour(i) : v3(colors->atomLabelColor[0]);
      l.lr = lr == ChemDisplayParam::LABEL_LR_RIGHT ? 1 : (lr == ChemDisplayParam::LABEL_LR_CENTER ? 0 : -1);
      l.tb = tb == ChemDisplayParam::LABEL_TB_TOP ? 1 : (tb == ChemDisplayParam::LABEL_TB_MIDDLE ? 0 : -1);
      l.size = std::max(4.0f, cdp->fontSize.getValue());
      c->labels->push_back(l);
    });
  }
  return SoCallbackAction::PRUNE;
}

}

void RayTraceScene::collect(SGViewer *viewer, int width, int height, int refHeight,
                            raytrace::Scene &scene, std::string *notes,
                            std::vector<Label> *labels)
{
  Collector c;
  c.scene = &scene;
  c.labels = labels;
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
  action.addPreCallback(SoText2::getClassTypeId(), text2CB, &c);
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
    if (c.bondLabels > 0)
      *notes += std::string(notes->empty() ? "" : "; ") + "bond labels are not drawn";
  }
}

bool RayTraceScene::project(const raytrace::Camera &cam, const Vec3 &p, int width, int height,
                            float &x, float &y)
{
  //  Onto the picture plane (corner, du, dv), along the ray through p.
  const Vec3 n = raytrace::cross(cam.du, cam.dv);
  const Vec3 d = cam.ortho ? cam.dir : p - cam.eye;
  const float dn = raytrace::dot(d, n);
  if (std::fabs(dn) < 1e-12f) return false;
  const float t = raytrace::dot(cam.corner - p, n) / dn;
  if (!cam.ortho && t > 0) return false;   // the plane lies between eye and p: t < 0
  const Vec3 q = p + d * t - cam.corner;
  const float u = raytrace::dot(q, cam.du) / std::max(1e-20f, raytrace::dot(cam.du, cam.du));
  const float v = raytrace::dot(q, cam.dv) / std::max(1e-20f, raytrace::dot(cam.dv, cam.dv));
  x = u * width;
  y = (1 - v) * height;
  return true;
}

namespace {

// The labels over the picture, as the viewer draws them over the scene.
void drawLabels(wxImage &img, const raytrace::Camera &cam,
                const std::vector<RayTraceScene::Label> &labels, float scale)
{
  wxBitmap bmp(img);
  {
    wxMemoryDC dc(bmp);
    for (const RayTraceScene::Label &l : labels) {
      float x, y;
      if (!RayTraceScene::project(cam, l.pos, img.GetWidth(), img.GetHeight(), x, y)) continue;
      wxFont font(wxFontInfo().Family(wxFONTFAMILY_SWISS));
      font.SetPixelSize(wxSize(0, std::max(4, (int)std::lround(l.size * scale))));
      dc.SetFont(font);
      const wxString text = wxString::FromUTF8(l.text.c_str());
      wxCoord w, h;
      dc.GetTextExtent(text, &w, &h);
      x -= l.lr < 0 ? 0 : (l.lr == 0 ? w / 2 : w);
      y -= l.tb < 0 ? h : (l.tb == 0 ? h / 2 : 0);
      y += l.line * h;
      dc.SetTextForeground(wxColour((unsigned char)std::lround(255 * l.rgb.x),
                                    (unsigned char)std::lround(255 * l.rgb.y),
                                    (unsigned char)std::lround(255 * l.rgb.z)));
      dc.DrawText(text, (wxCoord)std::lround(x), (wxCoord)std::lround(y));
    }
  }
  img = bmp.ConvertToImage();
}

}

bool RayTraceScene::image(SGViewer *viewer, const std::string &pngPath,
                          const raytrace::Options &opt, std::string &msg,
                          raytrace::Stats *stats, Run *run)
{
  msg.clear();
  raytrace::Scene scene;
  std::string notes;
  std::vector<Label> labels;
  const int refHeight = viewer->GetSize().GetHeight();
  collect(viewer, opt.width, opt.height, refHeight, scene, &notes, &labels);
  if (opt.fit) raytrace::fitCamera(scene);
  if (const char *dump = getenv("ECCE_RAYTRACE_DUMP")) {
    //  Test hook: the scene beside the picture's name, for tuning the look.
    const size_t slash = pngPath.find_last_of("/\\");
    raytrace::writeScene(scene, std::string(dump) + "/" +
                                    pngPath.substr(slash == std::string::npos ? 0 : slash + 1) + ".scene");
  }

  //  The picture on worker threads; this thread only watches, so a long
  //  picture shows its progress and can be cancelled.
  std::vector<unsigned char> rgb;
  raytrace::Progress progress;
  std::atomic<bool> done(false);
  bool ok = false;
  std::string err;
  std::thread worker([&]() {
    ok = raytrace::render(scene, opt, rgb, stats, &err, &progress);
    done = true;
  });
  wxProgressDialog *dlg = 0;
  const wxLongLong t0 = wxGetLocalTimeMillis();
  while (!done) {
    wxMilliSleep(20);
    if (run && run->cancelOnceStarted && progress.rows > 0) progress.cancel = true;
    if (!dlg && run && run->parent && !progress.cancel && wxGetLocalTimeMillis() - t0 > 500)
      dlg = new wxProgressDialog(_("Ray-traced Image"), _("Drawing the picture..."), 1000,
                                 run->parent, wxPD_CAN_ABORT | wxPD_AUTO_HIDE |
                                 wxPD_ELAPSED_TIME | wxPD_REMAINING_TIME);
    if (dlg && !progress.cancel &&
        !dlg->Update(std::min(999, (int)(1000.0 * progress.rows / std::max(1, opt.height)))))
      progress.cancel = true;
  }
  worker.join();
  delete dlg;
  if (progress.cancel) {
    if (run) run->cancelled = true;
    msg = "cancelled";
    return false;
  }
  if (!ok) {
    msg = err;
    return false;
  }

  wxImage img(opt.width, opt.height, false);
  memcpy(img.GetData(), rgb.data(), rgb.size());
  if (!labels.empty())
    drawLabels(img, scene.camera, labels, (float)opt.height / std::max(1, refHeight));
  if (!img.SaveFile(wxString::FromUTF8(pngPath.c_str()), wxBITMAP_TYPE_PNG)) {
    msg = "cannot write " + pngPath;
    return false;
  }
  msg = notes;
  return true;
}

void RayTraceScene::defaultSize(int viewWidth, int viewHeight, int factor, int &width,
                                int &height)
{
  width = std::max(16, factor * viewWidth);
  height = std::max(16, factor * viewHeight);
  const int longest = std::max(width, height);
  if (longest > 3200) {
    width = std::max(16, (int)std::lround((double)width * 3200 / longest));
    height = std::max(16, (int)std::lround((double)height * 3200 / longest));
  }
}
