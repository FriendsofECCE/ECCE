/////////////////////////////////////////////////////////////////////////////
// ViewerScene: what the 3-D view draws, rebuilt for export (glTF).
/////////////////////////////////////////////////////////////////////////////

#include <math.h>
#include <algorithm>
#include <sstream>

#include "inv/SbColor.H"
#include "inv/SbLinear.H"
#include "inv/SoPrimitiveVertex.H"
#include "inv/actions/SoCallbackAction.H"
#include "inv/draggers/SoDragger.H"
#include "inv/nodes/SoAsciiText.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoShape.H"
#include "inv/nodes/SoNode.H"
#include "inv/nodes/SoText2.H"
#include "inv/nodes/SoText3.H"
#include "inv/nodes/SoVertexProperty.H"
#include "inv/nodes/SoVertexShape.H"

#include "inv/ChemKit/ChemDisplay.H"
#include "inv/ChemKit/ChemIso.H"
#include "inv/ChemKit/ChemLabel.H"
#include "inv/ChemKit/ChemMonitor.H"

#include "tdat/TAtm.H"
#include "tdat/TBond.H"
#include "viz/SGContainer.H"
#include "viz/SGFragment.H"
#include "viz/VRVector.H"

#include "wxviz/ViewerScene.H"

namespace {

// Radius (A) given to lines (wireframe bonds, cell edges): the viewer draws
// them a few pixels wide, a mesh needs a thickness.
const float LINE_RADIUS = 0.03f;

struct Walk {
  ViewerScene *scene;
};

// What the shape belongs to, for the node name Blender lists.
std::string shapeName(SoCallbackAction *a, bool& surface)
{
  static const char *known[][2] = {
    {"lattice", "Cell"}, {"cellimages", "Cell atom"}, {"polyhedra", "Polyhedron"},
    {"polyhedraimages", "Polyhedron"}, {"latticeplanes", "Lattice plane"}};
  surface = false;
  const SoPath *path = a->getCurPath();
  std::string kind;
  for (int i = path->getLength() - 1; i >= 0; i--) {
    const SoNode *n = path->getNode(i);
    if (n->isOfType(ChemIso::getClassTypeId())) surface = true;
    if (!kind.empty()) continue;
    if (n->isOfType(VRVector::getClassTypeId())) kind = "Arrow";
    const std::string name = n->getName().getString();
    for (const auto& k : known)
      if (name == k[0]) kind = k[1];
  }
  if (surface) return "Surface";
  if (!kind.empty()) return kind;
  std::string type = path->getTail()->getTypeId().getName().getString();
  return type.compare(0, 2, "So") == 0 ? type.substr(2) : type;
}

// What a node is drawn for: the pre-callback of every node, so that there is
// one answer per node (some of these are shapes too).
SoCallbackAction::Response visit(void *d, SoCallbackAction *a, const SoNode *node)
{
  //  Atoms and bonds come from the styles; text and draggers are no
  //  geometry to keep.
  static const SoType skip[] = {
    ChemDisplay::getClassTypeId(), ChemLabel::getClassTypeId(),
    ChemMonitor::getClassTypeId(), SoText2::getClassTypeId(),
    SoText3::getClassTypeId(), SoAsciiText::getClassTypeId(),
    SoDragger::getClassTypeId()};
  for (const SoType& t : skip)
    if (node->isOfType(t)) return SoCallbackAction::PRUNE;
  if (node->isOfType(SoShape::getClassTypeId())) {
    Walk *w = (Walk *)d;
    ViewerScene::Mesh m;
    m.name = shapeName(a, m.surface);
    w->scene->meshes.push_back(m);
  }
  return SoCallbackAction::CONTINUE;
}

bool invisible(SoCallbackAction *a)
{
  return (int)a->getDrawStyle() == (int)SoDrawStyle::INVISIBLE;
}

// The colour a vertex is drawn in: the shape's packed colours (isosurfaces)
// or the material.
void vertexColor(SoCallbackAction *a, const SoPrimitiveVertex *v, unsigned char out[4])
{
  const int mi = v->getMaterialIndex();
  const SoNode *tail = a->getCurPathTail();
  if (tail->isOfType(SoVertexShape::getClassTypeId())) {
    SoNode *p = ((SoVertexShape *)tail)->vertexProperty.getValue();
    if (p && p->isOfType(SoVertexProperty::getClassTypeId())) {
      const SoMFUInt32& c = ((SoVertexProperty *)p)->orderedRGBA;
      if (c.getNum() > 0) {
        const uint32_t rgba = c[mi >= 0 && mi < c.getNum() ? mi : 0];
        out[0] = (rgba >> 24) & 255; out[1] = (rgba >> 16) & 255;
        out[2] = (rgba >> 8) & 255;  out[3] = rgba & 255;
        return;
      }
    }
  }
  SbColor amb, dif, spec, emis;
  float shin, transp;
  a->getMaterial(amb, dif, spec, emis, shin, transp, mi >= 0 ? mi : 0);
  for (int k = 0; k < 3; k++) out[k] = (unsigned char)lrintf(255.0f * dif[k]);
  out[3] = (unsigned char)lrintf(255.0f * (1.0f - transp));
}

void triangle(void *d, SoCallbackAction *a, const SoPrimitiveVertex *v1,
              const SoPrimitiveVertex *v2, const SoPrimitiveVertex *v3)
{
  Walk *w = (Walk *)d;
  if (w->scene->meshes.empty() || invisible(a)) return;
  ViewerScene::Mesh& m = w->scene->meshes.back();
  const SbMatrix& mm = a->getModelMatrix();
  const SbMatrix nm = mm.inverse().transpose();
  const SoPrimitiveVertex *v[3] = {v1, v2, v3};
  SbVec3f p[3], n[3];
  for (int i = 0; i < 3; i++) {
    mm.multVecMatrix(v[i]->getPoint(), p[i]);
    nm.multDirMatrix(v[i]->getNormal(), n[i]);
  }
  SbVec3f face = (p[1] - p[0]).cross(p[2] - p[0]);
  if (face.length() <= 0.0f) return;          // degenerate
  face.normalize();
  //  Wind each triangle counter-clockwise about its normals, as glTF reads
  //  front faces; strips alternate and flipped isosurfaces are reversed.
  float side = 0;
  for (int i = 0; i < 3; i++) side += n[i].dot(face);
  if (side < 0) {
    std::swap(p[1], p[2]);
    std::swap(n[1], n[2]);
    std::swap(v[1], v[2]);
    face.negate();
  }
  for (int i = 0; i < 3; i++) {
    if (n[i].length() < 1e-6f) n[i] = face;
    else n[i].normalize();
    for (int k = 0; k < 3; k++) {
      m.pos.push_back(p[i][k]);
      m.nrm.push_back(n[i][k]);
    }
    unsigned char c[4];
    vertexColor(a, v[i], c);
    m.rgba.insert(m.rgba.end(), c, c + 4);
  }
}

void segment(void *d, SoCallbackAction *a, const SoPrimitiveVertex *v1,
             const SoPrimitiveVertex *v2)
{
  Walk *w = (Walk *)d;
  if (invisible(a)) return;
  ViewerScene::Line l;
  bool surface;
  l.name = shapeName(a, surface);
  SbVec3f p, q;
  a->getModelMatrix().multVecMatrix(v1->getPoint(), p);
  a->getModelMatrix().multVecMatrix(v2->getPoint(), q);
  if ((q - p).length() < 1e-6f) return;
  unsigned char c[4];
  vertexColor(a, v1, c);
  for (int k = 0; k < 3; k++) { l.a[k] = p[k]; l.b[k] = q[k]; }
  for (int k = 0; k < 4; k++) l.rgba[k] = c[k] / 255.0f;
  w->scene->lines.push_back(l);
}

void copy3(float *to, const double *from)
{
  for (int k = 0; k < 3; k++) to[k] = (float)from[k];
}

}  // namespace


ViewerScene ViewerScene::collect(SoNode *root, SGContainer *sg)
{
  ViewerScene scene;
  SGFragment *frag = sg ? sg->getFragment() : 0;
  //  Show Hydrogens is one switch for every style.
  const bool showH = !sg || sg->getNumDisplayStyles() == 0 ||
                     sg->getChemDisplayParam(0)->showHydrogens.getValue();
  std::vector<int> atomAt;                     // fragment index -> scene.atoms
  if (frag) {
    const int n = (int)frag->numAtoms();
    atomAt.assign(n, -1);
    for (int i = 0; i < n; i++) {
      TAtm *atm = frag->atomRef(i);
      //  Nubs (open valences) are a building aid, not part of the structure.
      if (atm->atomicNumber() <= 0 && !atm->isBead()) continue;
      if (!showH && atm->atomicNumber() == 1) continue;
      const double r = sg->displayedSphereRadius(i);
      if (r <= 0.0) continue;
      Sphere s;
      s.element = atm->atomicSymbol();
      s.name = s.element + std::to_string(i + 1);
      copy3(s.c, atm->coordinates());
      s.r = (float)r;
      sg->displayedAtomColor(i, s.rgba);
      atomAt[i] = (int)scene.atoms.size();
      scene.atoms.push_back(s);
    }
    std::vector<TBond*> *bonds = frag->bonds();
    for (TBond *b : *bonds) {
      DisplayStyle style = b->displayStyle();
      TAtm *a1 = b->atom1(), *a2 = b->atom2();
      const int i1 = a1->index(), i2 = a2->index();
      if (!style.isDisplayed() || style.getStyle() == DisplayStyle::CPK) continue;
      if (sg->isHiddenWater(i1) || sg->isHiddenWater(i2)) continue;
      if ((a1->atomicNumber() <= 0 && !a1->isBead()) ||
          (a2->atomicNumber() <= 0 && !a2->isBead())) continue;
      if (!showH && (a1->atomicNumber() == 1 || a2->atomicNumber() == 1)) continue;
      float r = (float)sg->displayedBondRadius(i1);
      if (r <= 0.0f) continue;                 // no display draws this style
      const DisplayStyle::Style s = style.getStyle();
      if (s == DisplayStyle::WIRE || s == DisplayStyle::BALLWIRE) r = LINE_RADIUS;
      else if (s != DisplayStyle::STICK && s != DisplayStyle::BALLSTICK) continue;
      Bond bd;
      bd.end1 = a1->atomicSymbol() + std::to_string(i1 + 1);
      bd.end2 = a2->atomicSymbol() + std::to_string(i2 + 1);
      bd.name = bd.end1 + "-" + bd.end2;
      copy3(bd.a, a1->coordinates());
      copy3(bd.b, a2->coordinates());
      for (int k = 0; k < 3; k++) bd.mid[k] = 0.5f * (bd.a[k] + bd.b[k]);
      bd.r = r;
      sg->displayedAtomColor(i1, bd.rgba1);
      sg->displayedAtomColor(i2, bd.rgba2);
      bd.rgba1[3] = bd.rgba2[3] = 1.0f;
      scene.bonds.push_back(bd);
    }
    delete bonds;
  }

  if (root) {
    Walk w;
    w.scene = &scene;
    SoCallbackAction ca;
    ca.addPreCallback(SoNode::getClassTypeId(), visit, &w);
    ca.addTriangleCallback(SoShape::getClassTypeId(), triangle, &w);
    ca.addLineSegmentCallback(SoShape::getClassTypeId(), segment, &w);
    ca.apply(root);
    std::vector<Mesh> kept;
    for (Mesh& m : scene.meshes)
      if (!m.pos.empty()) kept.push_back(std::move(m));
    scene.meshes.swap(kept);
  }

  //  The middle of the bounding box of what is drawn.
  float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
  auto grow = [&](const float *p, float r) {
    for (int k = 0; k < 3; k++) {
      lo[k] = std::min(lo[k], p[k] - r);
      hi[k] = std::max(hi[k], p[k] + r);
    }
  };
  for (const Sphere& s : scene.atoms) grow(s.c, s.r);
  if (scene.atoms.empty())
    for (const Mesh& m : scene.meshes)
      for (size_t i = 0; i + 2 < m.pos.size(); i += 3) grow(&m.pos[i], 0.0f);
  if (lo[0] <= hi[0])
    for (int k = 0; k < 3; k++) scene.center[k] = 0.5f * (lo[k] + hi[k]);
  return scene;
}


std::string ViewerScene::summary() const
{
  size_t tri = 0;
  int surfaces = 0;
  for (const Mesh& m : meshes) {
    tri += m.pos.size() / 9;
    if (m.surface) surfaces++;
  }
  std::ostringstream o;
  o << "atoms=" << atoms.size() << " bonds=" << bonds.size()
    << " meshes=" << meshes.size() << " surfaces=" << surfaces
    << " triangles=" << tri << " lines=" << lines.size();
  return o.str();
}
