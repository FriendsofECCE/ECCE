#include "viz/CoordPolyhedra.H"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <set>
#include <sstream>

#include "inv/nodes/SoCoordinate3.H"
#include "inv/nodes/SoDrawStyle.H"
#include "inv/nodes/SoIndexedFaceSet.H"
#include "inv/nodes/SoIndexedLineSet.H"
#include "inv/nodes/SoLightModel.H"
#include "inv/nodes/SoMaterial.H"
#include "inv/nodes/SoPickStyle.H"
#include "inv/nodes/SoSeparator.H"
#include "inv/nodes/SoShapeHints.H"
#include "inv/nodes/SoTranslation.H"
#include "inv/ChemKit/ChemColor.H"

#include "util/ConvexHull.H"
#include "tdat/LatticeDef.H"
#include "tdat/TAtm.H"
#include "tdat/TPerTab.H"
#include "viz/SGFragment.H"

namespace {

CoordPolyhedra::Settings g_settings;

const TPerTab& perTab()
{
  static TPerTab t;
  return t;
}

bool transitionMetal(int z)
{
  return (z >= 21 && z <= 30) || (z >= 39 && z <= 48) || z == 57 ||
         (z >= 72 && z <= 80) || z == 89 || (z >= 104 && z <= 112);
}

std::vector<std::string> tokens(const std::string& s)
{
  std::string t = s;
  for (char& c : t) if (c == ',' || c == ';') c = ' ';
  std::istringstream in(t);
  std::vector<std::string> out;
  for (std::string w; in >> w; ) out.push_back(w);
  return out;
}

}  // namespace

const CoordPolyhedra::Settings& CoordPolyhedra::settings() { return g_settings; }

void CoordPolyhedra::setSettings(const Settings& s) { g_settings = s; }

bool CoordPolyhedra::usesSelection()
{
  for (const std::string& t : tokens(g_settings.centres)) {
    std::string l = t;
    for (char& c : l) c = (char)tolower((unsigned char)c);
    if (l == "selection") return true;
  }
  return false;
}

double CoordPolyhedra::defaultCutoff(int z)
{
  // Most coordination polyhedra are of O, N or a halide; oxygen's radius
  // keeps a bonded-looking first shell and leaves out the next cation
  // (Ti-O 1.95 in, Ti-Sr 3.38 out; Si-O 1.62 in, Si-Si 3.1 out).
  double rc = perTab().covalentRadius(z);
  if (rc <= 0.0) rc = 1.5;
  return 1.25 * (rc + perTab().covalentRadius(8));
}

double CoordPolyhedra::cutoff(int z)
{
  auto it = g_settings.cutoffs.find(perTab().atomicSymbol(z));
  return it != g_settings.cutoffs.end() && it->second > 0 ? it->second
                                                          : defaultCutoff(z);
}

std::string CoordPolyhedra::cutoffsText(const std::map<std::string, double>& m)
{
  std::ostringstream o;
  for (const auto& kv : m) {
    if (o.tellp() > 0) o << " ";
    o << kv.first << "=" << kv.second;
  }
  return o.str();
}

bool CoordPolyhedra::parseCutoffs(const std::string& text,
                                  std::map<std::string, double>& m)
{
  std::map<std::string, double> out;
  for (const std::string& t : tokens(text)) {
    size_t eq = t.find('=');
    if (eq == std::string::npos || eq == 0) return false;
    std::string sym = t.substr(0, eq);
    for (char& c : sym) c = (char)tolower((unsigned char)c);
    sym[0] = (char)toupper((unsigned char)sym[0]);
    char *end = 0;
    double d = strtod(t.c_str() + eq + 1, &end);
    if (!perTab().isValid(sym) || !end || *end || !std::isfinite(d) ||
        d <= 0.0 || d > 10.0) return false;
    out[sym] = d;
  }
  m = out;
  return true;
}

CoordPolyhedra::CoordPolyhedra()
{
  p_root = new SoSeparator;
  p_root->ref();
  p_root->setName("polyhedra");
  p_images = new SoSeparator;
  p_images->ref();
  p_images->setName("polyhedraimages");
}

CoordPolyhedra::~CoordPolyhedra()
{
  p_root->unref();
  p_images->unref();
}

CoordPolyhedra::Drawn CoordPolyhedra::drawn(bool cellShown) const
{
  Drawn d;
  for (const Entry& e : p_entries) {
    if (e.image && !cellShown) continue;
    d.count++;
    d.faces += e.faces;
    d.edges += e.edges;
    d.report += e.line;
  }
  d.oversized = p_oversized;
  d.searched = p_searched;
  return d;
}

void CoordPolyhedra::update(SGFragment *frag, const ChemColor *elementColors)
{
  p_root->removeAllChildren();
  p_images->removeAllChildren();
  p_entries.clear();
  p_oversized = 0;
  p_searched = 0;
  if (!p_enabled || !g_settings.show || !frag) return;
  const int n = (int)frag->numAtoms();
  if (n == 0) return;

  // Which atoms are centres.
  std::set<int> elements;
  bool tm = false, sel = false;
  for (const std::string& t : tokens(g_settings.centres)) {
    std::string l = t;
    for (char& c : l) c = (char)tolower((unsigned char)c);
    if (l == "tm") tm = true;
    else if (l == "selection") sel = true;
    else {
      std::string sym = l;
      sym[0] = (char)toupper((unsigned char)sym[0]);
      if (perTab().isValid(sym)) elements.insert(perTab().atomicNumber(sym));
    }
  }
  std::vector<bool> centre(n, false);
  for (int i = 0; i < n; i++) {
    int z = frag->atomRef(i)->atomicNumber();
    centre[i] = z > 0 && (elements.count(z) || (tm && transitionMetal(z)));
  }
  if (sel)
    for (int i : frag->m_atomHighLight)
      if (i >= 0 && i < n && frag->atomRef(i)->atomicNumber() > 0) centre[i] = true;

  // The periodic box: after Replicate the replicas are real atoms, so the
  // repeat unit is the whole replicated block (as for the cell images).
  LatticeDef *lattice = frag->getLattice();
  double v[3][3] = {{0}}, cr[3][3] = {{0}}, vol = 0.0, corner[3] = {0, 0, 0};
  if (lattice) {
    int nrep[3];
    lattice->getReplicationFactors(nrep[0], nrep[1], nrep[2]);
    std::vector<MPoint> *vecs = lattice->toVectors();
    for (int k = 0; k < 3; k++) {
      double f = nrep[k] > 0 ? nrep[k] : 1;
      v[k][0] = (*vecs)[k].x() * f; v[k][1] = (*vecs)[k].y() * f; v[k][2] = (*vecs)[k].z() * f;
    }
    delete vecs;
    MPoint c = lattice->getLatticeCorner();
    corner[0] = c.x(); corner[1] = c.y(); corner[2] = c.z();
    for (int k = 0; k < 3; k++) {
      const double *p = v[(k+1)%3], *q = v[(k+2)%3];
      cr[k][0] = p[1]*q[2] - p[2]*q[1];
      cr[k][1] = p[2]*q[0] - p[0]*q[2];
      cr[k][2] = p[0]*q[1] - p[1]*q[0];
    }
    vol = v[0][0]*cr[0][0] + v[0][1]*cr[0][1] + v[0][2]*cr[0][2];
    if (std::fabs(vol) < 1e-9) lattice = 0;
  }
  auto frac = [&](const double d[3], int k) {
    return (d[0]*cr[k][0] + d[1]*cr[k][1] + d[2]*cr[k][2]) / vol;
  };
  // Neighbours are searched in a reduced basis of the same lattice: in a
  // skewed cell the nearest images can be many cells away along a long,
  // slanted vector, but in a reduced basis they are within a cell or two.
  double rv[3][3], rcr[3][3], rvol = vol, height[3] = {0, 0, 0};
  for (int k = 0; k < 3; k++) for (int x = 0; x < 3; x++) rv[k][x] = v[k][x];
  if (lattice) {
    for (int iter = 0; iter < 100; iter++) {
      bool changed = false;
      for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
          if (i == j) continue;
          double vj = rv[j][0]*rv[j][0] + rv[j][1]*rv[j][1] + rv[j][2]*rv[j][2];
          double mu = std::round((rv[i][0]*rv[j][0] + rv[i][1]*rv[j][1] + rv[i][2]*rv[j][2]) / vj);
          if (mu == 0.0) continue;
          for (int x = 0; x < 3; x++) rv[i][x] -= mu * rv[j][x];
          changed = true;
        }
      if (!changed) break;
    }
    for (int k = 0; k < 3; k++) {
      const double *p = rv[(k+1)%3], *q = rv[(k+2)%3];
      rcr[k][0] = p[1]*q[2] - p[2]*q[1];
      rcr[k][1] = p[2]*q[0] - p[0]*q[2];
      rcr[k][2] = p[0]*q[1] - p[1]*q[0];
    }
    rvol = rv[0][0]*rcr[0][0] + rv[0][1]*rcr[0][1] + rv[0][2]*rcr[0][2];
    for (int k = 0; k < 3; k++)
      height[k] = std::fabs(rvol) / std::sqrt(rcr[k][0]*rcr[k][0] +
                                              rcr[k][1]*rcr[k][1] + rcr[k][2]*rcr[k][2]);
  }

  // Bonded partners; a bond across a cell face does not exist, so a
  // periodic structure always uses the cut-off over neighbouring images.
  std::vector<std::vector<int>> bonded(n);
  if (!lattice)
    for (int b = 0; b < (int)frag->numBonds(); b++) {
      int i = frag->getBondFrom(b), j = frag->getBondTo(b);
      if (i < 0 || j < 0 || i >= n || j >= n) continue;
      bonded[i].push_back(j);
      bonded[j].push_back(i);
    }

  SoPickStyle *pick = new SoPickStyle;
  pick->style.setValue(SoPickStyle::UNPICKABLE);
  // Both sides lit: the far faces show through the near ones.
  SoShapeHints *hints = new SoShapeHints;
  hints->vertexOrdering = SoShapeHints::COUNTERCLOCKWISE;
  hints->shapeType = SoShapeHints::UNKNOWN_SHAPE_TYPE;
  hints->faceType = SoShapeHints::CONVEX;
  hints->creaseAngle = 0.0f;
  for (SoSeparator *top : {p_root, p_images}) {
    top->addChild(pick);
    top->addChild(hints);
  }

  for (int i = 0; i < n; i++) {
    if (!centre[i]) continue;
    TAtm *atm = frag->atomRef(i);
    if (!atm->displayStyle().isDisplayed()) continue;
    const int z = atm->atomicNumber();
    const double *r = atm->coordinates();
    std::vector<ConvexHull::Point> pts;
    std::vector<int> bondedReal;
    for (int j : bonded[i])
      if (frag->atomRef(j)->atomicNumber() > 0) bondedReal.push_back(j);
    if (!lattice && !bondedReal.empty()) {
      for (int j : bondedReal) {
        const double *q = frag->atomRef(j)->coordinates();
        pts.push_back({q[0] - r[0], q[1] - r[1], q[2] - r[2]});
      }
    } else {
      const double cut = cutoff(z);
      // Along reduced vector k an image a cells away is at least
      // |f_k + a| x height_k from the centre (f_k: the nearest image's
      // fractional offset), so only shifts with that within `cut` can hold
      // a ligand; an atom with none along some axis costs nothing more.
      // Shifts are walked from the nearest outward, so a shell too large to
      // draw is known after MAX_LIGANDS + 1 hits, however small the cell.
      auto step = [](long i) { return i % 2 ? (i + 1) / 2 : -(i / 2); };
      for (int j = 0; j < n && (int)pts.size() <= MAX_LIGANDS; j++) {
        if (frag->atomRef(j)->atomicNumber() <= 0) continue;
        const double *q = frag->atomRef(j)->coordinates();
        double d[3] = {q[0] - r[0], q[1] - r[1], q[2] - r[2]};
        long lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
        bool reach = true;
        if (lattice)
          for (int k = 0; k < 3 && reach; k++) {
            double f = (d[0]*rcr[k][0] + d[1]*rcr[k][1] + d[2]*rcr[k][2]) / rvol;
            double s = std::floor(f + 0.5);
            for (int x = 0; x < 3; x++) d[x] -= s * rv[k][x];
            f -= s;
            // A small margin: an image exactly at the cut-off is kept.
            const double w = std::min(1e6, cut / height[k] + 1e-9);
            lo[k] = (long)std::ceil(-w - f);
            hi[k] = (long)std::floor(w - f);
            reach = lo[k] <= hi[k];
          }
        if (!reach) continue;
        const long span[3] = {std::max(-lo[0], hi[0]), std::max(-lo[1], hi[1]),
                              std::max(-lo[2], hi[2])};
        for (long ia = 0; ia <= 2 * span[0] && (int)pts.size() <= MAX_LIGANDS; ia++) {
          const long a = step(ia);
          if (a < lo[0] || a > hi[0]) continue;
          for (long ib = 0; ib <= 2 * span[1] && (int)pts.size() <= MAX_LIGANDS; ib++) {
            const long b = step(ib);
            if (b < lo[1] || b > hi[1]) continue;
            for (long ic = 0; ic <= 2 * span[2] && (int)pts.size() <= MAX_LIGANDS; ic++) {
              const long c = step(ic);
              if (c < lo[2] || c > hi[2]) continue;
              p_searched++;
              double e[3];
              for (int x = 0; x < 3; x++) e[x] = d[x] + a*rv[0][x] + b*rv[1][x] + c*rv[2][x];
              double dd = std::sqrt(e[0]*e[0] + e[1]*e[1] + e[2]*e[2]);
              if (dd > 1e-3 && dd <= cut) pts.push_back({e[0], e[1], e[2]});
            }
          }
        }
      }
    }
    if ((int)pts.size() > MAX_LIGANDS) {
      p_oversized++;
      continue;
    }
    if (pts.size() < 4) continue;
    double meanDist = 0.0;
    for (const auto& q : pts) meanDist += std::sqrt(q[0]*q[0] + q[1]*q[1] + q[2]*q[2]) / pts.size();
    std::vector<std::vector<int>> faces = ConvexHull::faces(pts);
    if (faces.empty()) continue;
    std::vector<std::array<int, 2>> edges = ConvexHull::edges(faces);

    float col[3] = {0.7f, 0.7f, 0.7f};
    if (elementColors && z < elementColors->atomColor.getNum()) {
      SbColor c = elementColors->atomColor[z];
      col[0] = c[0]; col[1] = c[1]; col[2] = c[2];
    }
    // The geometry, relative to the centre; shared by its images.
    SoSeparator *shape = new SoSeparator;
    SoMaterial *mat = new SoMaterial;
    mat->diffuseColor.setValue(col[0], col[1], col[2]);
    mat->ambientColor.setValue(0.3f*col[0], 0.3f*col[1], 0.3f*col[2]);
    mat->specularColor.setValue(0.2f, 0.2f, 0.2f);
    mat->shininess.setValue(0.2f);
    mat->transparency.setValue(0.5f);
    shape->addChild(mat);
    SoCoordinate3 *xyz = new SoCoordinate3;
    for (size_t p = 0; p < pts.size(); p++)
      xyz->point.set1Value((int)p, (float)pts[p][0], (float)pts[p][1], (float)pts[p][2]);
    shape->addChild(xyz);
    SoIndexedFaceSet *fs = new SoIndexedFaceSet;
    int at = 0;
    for (const auto& f : faces) {
      for (int idx : f) fs->coordIndex.set1Value(at++, idx);
      fs->coordIndex.set1Value(at++, -1);
    }
    shape->addChild(fs);
    SoSeparator *lines = new SoSeparator;
    SoLightModel *flat = new SoLightModel;
    flat->model.setValue(SoLightModel::BASE_COLOR);
    lines->addChild(flat);
    SoMaterial *lmat = new SoMaterial;
    lmat->diffuseColor.setValue(0.45f*col[0], 0.45f*col[1], 0.45f*col[2]);
    lines->addChild(lmat);
    SoDrawStyle *ds = new SoDrawStyle;
    ds->lineWidth.setValue(1.5f);
    lines->addChild(ds);
    SoIndexedLineSet *ls = new SoIndexedLineSet;
    at = 0;
    for (const auto& e : edges) {
      ls->coordIndex.set1Value(at++, e[0]);
      ls->coordIndex.set1Value(at++, e[1]);
      ls->coordIndex.set1Value(at++, -1);
    }
    lines->addChild(ls);
    shape->addChild(lines);

    // Where it is drawn: at the centre, and with the cell shown also at
    // every boundary image of the centre (the rule of the cell images).
    std::vector<std::array<double, 3>> places(1, {r[0], r[1], r[2]});
    if (lattice) {
      double d[3] = {r[0] - corner[0], r[1] - corner[1], r[2] - corner[2]};
      int shift[3] = {0, 0, 0};
      for (int k = 0; k < 3; k++) {
        double f = frac(d, k), rf = std::floor(f + 0.5);
        if (std::fabs(f - rf) < 1e-3 && (rf == 0.0 || rf == 1.0))
          shift[k] = rf == 0.0 ? 1 : -1;
      }
      for (int m = 1; m < 8; m++) {
        bool ok = true;
        double pos[3] = {r[0], r[1], r[2]};
        for (int k = 0; k < 3; k++)
          if (m & (1 << k)) {
            if (!shift[k]) ok = false;
            for (int x = 0; x < 3; x++) pos[x] += shift[k] * v[k][x];
          }
        if (ok) places.push_back({pos[0], pos[1], pos[2]});
      }
    }
    for (size_t p = 0; p < places.size(); p++) {
      SoSeparator *sep = new SoSeparator;
      SoTranslation *tr = new SoTranslation;
      tr->translation.setValue((float)places[p][0], (float)places[p][1],
                               (float)places[p][2]);
      sep->addChild(tr);
      sep->addChild(shape);
      (p > 0 ? p_images : p_root)->addChild(sep);
      std::ostringstream rep;
      rep << "polyhedron " << i + 1 << " " << perTab().atomicSymbol(z)
          << " ligands " << pts.size() << " faces " << faces.size()
          << " edges " << edges.size() << " image " << (p > 0 ? 1 : 0)
          << " mean " << std::fixed << std::setprecision(3) << meanDist << "\n";
      p_entries.push_back({(int)faces.size(), (int)edges.size(), p > 0, rep.str()});
    }
  }
}
