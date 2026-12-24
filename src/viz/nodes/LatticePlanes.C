#include "viz/LatticePlanes.H"
#include <cmath>
#include <cstdio>
#include "inv/nodes/SoCoordinate3.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoIndexedFaceSet.H"
#include "inv/nodes/SoIndexedLineSet.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoPickStyle.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoShapeHints.H"
#include "tdat/LatticeDef.H"
#include "util/LatticePlane.H"

LatticePlanes::LatticePlanes()
{
  p_root = new SoSeparator;
  p_root->ref();
  p_root->setName("latticeplanes");
}

LatticePlanes::~LatticePlanes() { p_root->unref(); }

void LatticePlanes::setSpecs(const std::vector<Spec>& s)
{
  // Collected apart: s may be our own list, as specs() returns it.
  std::vector<Spec> kept;
  for (const Spec& x : s) {
    if (!x.h && !x.k && !x.l) continue;
    if ((int)kept.size() < MAX_PLANES) kept.push_back(x);
  }
  p_specs.swap(kept);
}

// Magenta, lime, orange-brown and violet: none is an element colour.
void LatticePlanes::colour(int slot, float rgb[3])
{
  static const float c[4][3] = {{0.85f, 0.15f, 0.85f}, {0.45f, 0.9f, 0.1f},
                                {0.95f, 0.5f, 0.05f}, {0.4f, 0.3f, 1.0f}};
  for (int i = 0; i < 3; i++) rgb[i] = c[slot & 3][i];
}

const char *LatticePlanes::colourName(int slot)
{
  static const char *n[4] = {"magenta", "green", "orange", "violet"};
  return n[slot & 3];
}

void LatticePlanes::update(LatticeDef *lattice, const char *lengthSymbol)
{
  p_root->removeAllChildren();
  p_report.clear();
  p_polygons = 0;
  if (!lattice || p_specs.empty() || !p_visible) return;
  std::vector<MPoint> *vecs = lattice->toVectors();
  LatticePlane::Cell cell;
  for (int i = 0; i < 3; i++) {
    cell[i] = {(*vecs)[i].x(), (*vecs)[i].y(), (*vecs)[i].z()};
  }
  delete vecs;
  if (std::fabs(LatticePlane::volume(cell)) < 1e-9) return;
  MPoint corner = lattice->getLatticeCorner();

  SoPickStyle *pick = new SoPickStyle;
  pick->style.setValue(SoPickStyle::UNPICKABLE);
  p_root->addChild(pick);
  // Both sides drawn: the polygon is seen from either side.
  SoShapeHints *hints = new SoShapeHints;
  hints->vertexOrdering = SoShapeHints::UNKNOWN_ORDERING;
  hints->shapeType = SoShapeHints::UNKNOWN_SHAPE_TYPE;
  hints->faceType = SoShapeHints::CONVEX;
  p_root->addChild(hints);

  for (size_t s = 0; s < p_specs.size(); s++) {
    const Spec& sp = p_specs[s];
    std::vector<LatticePlane::Polygon> polys =
        LatticePlane::planes(cell, sp.h, sp.k, sp.l, sp.family);
    float col[3];
    colour((int)s, col);
    char line[160];
    snprintf(line, sizeof line, "(%d %d %d)%s  d = %.4f %s, %d in the cell, %s%s\n",
             sp.h, sp.k, sp.l, sp.family ? " family" : "", LatticePlane::dSpacing(cell, sp.h, sp.k, sp.l),
             lengthSymbol, (int)polys.size(), colourName((int)s), polys.empty() ? " (none cuts it)" : "");
    p_report += line;
    for (const auto& poly : polys) {
      SoSeparator *shape = new SoSeparator;
      SoMaterial *mat = new SoMaterial;
      mat->diffuseColor.setValue(col[0], col[1], col[2]);
      mat->ambientColor.setValue(0.4f*col[0], 0.4f*col[1], 0.4f*col[2]);
      mat->transparency.setValue(0.55f);
      shape->addChild(mat);
      SoCoordinate3 *xyz = new SoCoordinate3;
      const int n = (int)poly.corners.size();
      for (int i = 0; i < n; i++)
        xyz->point.set1Value(i, (float)(poly.corners[i][0] + corner.x()),
                             (float)(poly.corners[i][1] + corner.y()),
                             (float)(poly.corners[i][2] + corner.z()));
      shape->addChild(xyz);
      SoIndexedFaceSet *fs = new SoIndexedFaceSet;
      for (int i = 0; i < n; i++) fs->coordIndex.set1Value(i, i);
      fs->coordIndex.set1Value(n, -1);
      shape->addChild(fs);
      SoSeparator *edge = new SoSeparator;
      SoLightModel *flat = new SoLightModel;
      flat->model.setValue(SoLightModel::BASE_COLOR);
      edge->addChild(flat);
      SoMaterial *lm = new SoMaterial;
      lm->diffuseColor.setValue(0.6f*col[0], 0.6f*col[1], 0.6f*col[2]);
      edge->addChild(lm);
      SoDrawStyle *ds = new SoDrawStyle;
      ds->lineWidth.setValue(2.0f);
      edge->addChild(ds);
      SoIndexedLineSet *ls = new SoIndexedLineSet;
      for (int i = 0; i <= n; i++) ls->coordIndex.set1Value(i, i % n);
      ls->coordIndex.set1Value(n + 1, -1);
      edge->addChild(ls);
      shape->addChild(edge);
      p_root->addChild(shape);
      p_polygons++;
    }
  }
}
