/////////////////////////////////////////////////////////////////////////////
// GltfWriter: the 3-D view as a binary glTF 2.0 file (.glb).
//
// One shared unit sphere and one unit cylinder are stored once and placed
// per atom and half bond by node transforms, so a large structure stays
// small and Blender lists the atoms by name.  glTF wants linear colours;
// the viewer's are sRGB, so they are converted.
/////////////////////////////////////////////////////////////////////////////

#include <math.h>
#include <cmath>
#include <stdint.h>
#include <algorithm>
#include <fstream>
#include <locale>
#include <map>
#include <sstream>
#include <vector>

#include "inv/SbColor.H"
#include "inv/SbLinear.H"
#include "inv/nodes/SoCamera.H"
#include "inv/nodes/SoOrthographicCamera.H"
#include "inv/nodes/SoPerspectiveCamera.H"

#include "util/Ecce.H"

#include "wxviz/GltfWriter.H"

namespace {

const int SPHERE_STACKS = 16, SPHERE_SLICES = 24, CYLINDER_SLICES = 24;
const int ARRAY_BUFFER = 34962, ELEMENT_ARRAY_BUFFER = 34963;
const int FLOAT = 5126, UNSIGNED_BYTE = 5121, UNSIGNED_SHORT = 5123;
const float LINE_RADIUS = 0.03f;
const float PI = 3.14159265358979f;

std::string num(double v)
{
  if (!std::isfinite(v)) v = 0;
  std::ostringstream o;
  o.imbue(std::locale::classic());
  o.precision(7);
  o << v;
  return o.str();
}

std::string str(const std::string& s)
{
  std::string o = "\"";
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
    else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }
    else o += (char)c;
  }
  return o + "\"";
}

std::string vec(const float *v, int n)
{
  std::string o = "[";
  for (int i = 0; i < n; i++) o += (i ? "," : "") + num(v[i]);
  return o + "]";
}

float linear(float c)
{
  c = std::min(1.0f, std::max(0.0f, c));
  return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

// Quaternion (x y z w) that turns +Y onto the unit vector d.
void yTo(const float d[3], float q[4])
{
  if (d[1] < -0.999999f) { q[0] = 1; q[1] = q[2] = q[3] = 0; return; }
  q[0] = d[2]; q[1] = 0; q[2] = -d[0]; q[3] = 1 + d[1];
  const float n = sqrtf(q[0]*q[0] + q[2]*q[2] + q[3]*q[3]);
  for (int k = 0; k < 4; k++) q[k] /= n;
}

struct Glb {
  std::string bin;
  std::vector<std::string> views, accessors, meshes, materials, nodes;
  std::map<std::string, int> materialOf;

  int view(const void *data, size_t bytes, int target)
  {
    const size_t at = bin.size();
    bin.append((const char *)data, bytes);
    while (bin.size() % 4) bin += '\0';
    views.push_back("{\"buffer\":0,\"byteOffset\":" + std::to_string(at) +
                    ",\"byteLength\":" + std::to_string(bytes) +
                    ",\"target\":" + std::to_string(target) + "}");
    return (int)views.size() - 1;
  }

  int accessor(int v, int type, size_t count, const char *kind,
               const std::string& extra = "")
  {
    accessors.push_back("{\"bufferView\":" + std::to_string(v) +
                        ",\"componentType\":" + std::to_string(type) +
                        ",\"count\":" + std::to_string(count) +
                        ",\"type\":\"" + kind + "\"" + extra + "}");
    return (int)accessors.size() - 1;
  }

  int positions(const std::vector<float>& p)
  {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t i = 0; i + 2 < p.size(); i += 3)
      for (int k = 0; k < 3; k++) {
        lo[k] = std::min(lo[k], p[i + k]);
        hi[k] = std::max(hi[k], p[i + k]);
      }
    return accessor(view(p.data(), p.size() * 4, ARRAY_BUFFER), FLOAT, p.size() / 3,
                    "VEC3", ",\"min\":" + vec(lo, 3) + ",\"max\":" + vec(hi, 3));
  }

  int normals(const std::vector<float>& n)
  {
    return accessor(view(n.data(), n.size() * 4, ARRAY_BUFFER), FLOAT, n.size() / 3, "VEC3");
  }

  int indices(const std::vector<uint16_t>& i)
  {
    return accessor(view(i.data(), i.size() * 2, ELEMENT_ARRAY_BUFFER), UNSIGNED_SHORT,
                    i.size(), "SCALAR");
  }

  // One material per colour shown; sRGB 0..1 in, linear out.
  int material(const float rgba[4], const std::string& name, bool twoSided,
               bool blend = false)
  {
    unsigned char b[4];
    for (int k = 0; k < 4; k++)
      b[k] = (unsigned char)lrintf(255.0f * std::min(1.0f, std::max(0.0f, rgba[k])));
    char key[32];
    blend = blend || b[3] < 255;
    snprintf(key, sizeof key, "%02x%02x%02x%02x%d%d", b[0], b[1], b[2], b[3], twoSided, blend);
    auto it = materialOf.find(key);
    if (it != materialOf.end()) return it->second;
    const float lin[4] = {linear(b[0] / 255.0f), linear(b[1] / 255.0f),
                          linear(b[2] / 255.0f), b[3] / 255.0f};
    std::string m = "{\"name\":" + str(name) +
        ",\"pbrMetallicRoughness\":{\"baseColorFactor\":" + vec(lin, 4) +
        ",\"metallicFactor\":0,\"roughnessFactor\":0.5}";
    if (blend) m += ",\"alphaMode\":\"BLEND\"";
    if (twoSided) m += ",\"doubleSided\":true";
    materials.push_back(m + "}");
    return materialOf[key] = (int)materials.size() - 1;
  }

  int mesh(const std::string& name, const std::string& primitives)
  {
    meshes.push_back("{\"name\":" + str(name) + ",\"primitives\":[" + primitives + "]}");
    return (int)meshes.size() - 1;
  }

  int node(const std::string& body)
  {
    nodes.push_back("{" + body + "}");
    return (int)nodes.size() - 1;
  }
};

std::string primitive(int pos, int nrm, int idx, int mat, int color = -1)
{
  std::string p = "{\"attributes\":{\"POSITION\":" + std::to_string(pos) +
                  ",\"NORMAL\":" + std::to_string(nrm);
  if (color >= 0) p += ",\"COLOR_0\":" + std::to_string(color);
  p += "}";
  if (idx >= 0) p += ",\"indices\":" + std::to_string(idx);
  return p + ",\"material\":" + std::to_string(mat) + "}";
}

std::string children(const std::vector<int>& c)
{
  std::string o = "\"children\":[";
  for (size_t i = 0; i < c.size(); i++) o += (i ? "," : "") + std::to_string(c[i]);
  return o + "]";
}

// A shared unit shape: its accessors, and one mesh per material using them.
struct Shape {
  int pos = -1, nrm = -1, idx = -1;
  std::string name;
  std::map<int, int> meshOf;          // material -> mesh
  int meshFor(Glb& g, int mat)
  {
    auto it = meshOf.find(mat);
    if (it != meshOf.end()) return it->second;
    return meshOf[mat] = g.mesh(name, primitive(pos, nrm, idx, mat));
  }
};

Shape unitSphere(Glb& g)
{
  std::vector<float> p;
  std::vector<uint16_t> t;
  for (int i = 0; i <= SPHERE_STACKS; i++) {
    const float th = PI * i / SPHERE_STACKS;
    for (int j = 0; j <= SPHERE_SLICES; j++) {
      const float ph = 2.0f * PI * j / SPHERE_SLICES;
      p.push_back(sinf(th) * cosf(ph));
      p.push_back(cosf(th));
      p.push_back(-sinf(th) * sinf(ph));
    }
  }
  const int row = SPHERE_SLICES + 1;
  for (int i = 0; i < SPHERE_STACKS; i++)
    for (int j = 0; j < SPHERE_SLICES; j++) {
      const uint16_t a = i * row + j, b = a + row, c = b + 1, d = a + 1;
      if (i != SPHERE_STACKS - 1) t.insert(t.end(), {a, b, c});
      if (i != 0) t.insert(t.end(), {a, c, d});
    }
  Shape s;
  s.name = "Sphere";
  s.pos = g.positions(p);
  s.nrm = g.normals(p);                // a unit sphere's normals are its points
  s.idx = g.indices(t);
  return s;
}

Shape unitCylinder(Glb& g)
{
  std::vector<float> p, n;
  std::vector<uint16_t> t;
  for (int j = 0; j <= CYLINDER_SLICES; j++) {
    const float ph = 2.0f * PI * j / CYLINDER_SLICES;
    const float x = cosf(ph), z = -sinf(ph);
    for (int y = 0; y < 2; y++) {
      p.insert(p.end(), {x, (float)y, z});
      n.insert(n.end(), {x, 0.0f, z});
    }
  }
  for (int j = 0; j < CYLINDER_SLICES; j++) {
    const uint16_t a = 2 * j, d = a + 1, b = a + 2, c = a + 3;
    t.insert(t.end(), {a, b, c, a, c, d});
  }
  Shape s;
  s.name = "Cylinder";
  s.pos = g.positions(p);
  s.nrm = g.normals(n);
  s.idx = g.indices(t);
  return s;
}

// A cylinder of radius r from a to b, as a node of the shared unit cylinder.
int rod(Glb& g, Shape& cyl, const std::string& name, const float a[3], const float b[3],
        float r, int mat)
{
  float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
  const float len = sqrtf(d[0]*d[0] + d[1]*d[1] + d[2]*d[2]);
  if (len < 1e-6f) return -1;
  for (int k = 0; k < 3; k++) d[k] /= len;
  float q[4];
  yTo(d, q);
  const float s[3] = {r, len, r};
  return g.node("\"name\":" + str(name) + ",\"mesh\":" + std::to_string(cyl.meshFor(g, mat)) +
                ",\"translation\":" + vec(a, 3) + ",\"rotation\":" + vec(q, 4) +
                ",\"scale\":" + vec(s, 3));
}

// The triangles of one shape: a primitive per colour when every triangle has
// one colour and there are few (the two lobes of an orbital), else vertex
// colours.
std::string meshPrimitives(Glb& g, const ViewerScene::Mesh& m, const std::string& name)
{
  const size_t nv = m.pos.size() / 3;
  auto colorAt = [&](size_t v) {
    const unsigned char *c = &m.rgba[4 * v];
    return (uint32_t)c[0] << 24 | (uint32_t)c[1] << 16 | (uint32_t)c[2] << 8 | c[3];
  };
  std::map<uint32_t, std::vector<size_t>> byColor;     // colour -> triangles
  bool uniform = true;
  for (size_t t = 0; t < nv / 3 && uniform; t++) {
    const uint32_t c = colorAt(3 * t);
    uniform = c == colorAt(3 * t + 1) && c == colorAt(3 * t + 2);
    byColor[c].push_back(t);
    if (byColor.size() > 8) uniform = false;
  }
  std::string prims;
  if (uniform) {
    int part = 0;
    for (auto& kv : byColor) {
      std::vector<float> p, n;
      for (size_t t : kv.second) {
        p.insert(p.end(), m.pos.begin() + 9 * t, m.pos.begin() + 9 * t + 9);
        n.insert(n.end(), m.nrm.begin() + 9 * t, m.nrm.begin() + 9 * t + 9);
      }
      const uint32_t c = kv.first;
      const float rgba[4] = {(c >> 24) / 255.0f, ((c >> 16) & 255) / 255.0f,
                             ((c >> 8) & 255) / 255.0f, (c & 255) / 255.0f};
      const int mat = g.material(rgba, name + (byColor.size() > 1 ?
                                 " colour " + std::to_string(++part) : ""), true);
      prims += (prims.empty() ? "" : ",") + primitive(g.positions(p), g.normals(n), -1, mat);
    }
    return prims;
  }
  std::vector<unsigned char> c(m.rgba);
  bool opaque = true;
  for (size_t v = 0; v < nv; v++) {
    for (int k = 0; k < 3; k++)
      c[4 * v + k] = (unsigned char)lrintf(255.0f * linear(m.rgba[4 * v + k] / 255.0f));
    opaque = opaque && m.rgba[4 * v + 3] == 255;
  }
  const int col = g.accessor(g.view(c.data(), c.size(), ARRAY_BUFFER), UNSIGNED_BYTE, nv,
                             "VEC4", ",\"normalized\":true");
  const float white[4] = {1, 1, 1, 1};
  return primitive(g.positions(m.pos), g.normals(m.nrm), -1,
                   g.material(white, name, true, !opaque), col);
}

void put32(std::string& s, uint32_t v)
{
  for (int k = 0; k < 4; k++) s += (char)((v >> (8 * k)) & 255);
}

}  // namespace


GltfWriter::View GltfWriter::viewOf(SoCamera *camera, float aspect, const SbColor& background)
{
  View v;
  for (int k = 0; k < 3; k++) v.background[k] = background[k];
  if (!camera) return v;
  v.valid = true;
  const SbVec3f p = camera->position.getValue();
  for (int k = 0; k < 3; k++) v.position[k] = p[k];
  camera->orientation.getValue().getValue(v.orientation[0], v.orientation[1],
                                          v.orientation[2], v.orientation[3]);
  v.aspect = aspect > 0 ? aspect : 1;
  v.znear = std::max(0.01f, camera->nearDistance.getValue());
  v.zfar = std::max(v.znear * 2, camera->farDistance.getValue());
  if (camera->isOfType(SoOrthographicCamera::getClassTypeId())) {
    v.ortho = true;
    v.height = ((SoOrthographicCamera *)camera)->height.getValue();
  } else if (camera->isOfType(SoPerspectiveCamera::getClassTypeId())) {
    v.yfov = ((SoPerspectiveCamera *)camera)->heightAngle.getValue();
  }
  return v;
}


std::string GltfWriter::write(const std::string& path, const ViewerScene& scene,
                              const View& view)
{
  if (scene.atoms.empty() && scene.bonds.empty() && scene.meshes.empty() &&
      scene.lines.empty())
    return "nothing is drawn";
  Glb g;
  Shape sphere, cyl;
  if (!scene.atoms.empty()) sphere = unitSphere(g);
  if (!scene.bonds.empty() || !scene.lines.empty()) cyl = unitCylinder(g);

  std::vector<int> groups;
  if (!scene.atoms.empty()) {
    std::vector<int> kids;
    for (const ViewerScene::Sphere& a : scene.atoms) {
      const int mat = g.material(a.rgba, a.element, false);
      const float s[3] = {a.r, a.r, a.r};
      kids.push_back(g.node("\"name\":" + str(a.name) + ",\"mesh\":" +
                            std::to_string(sphere.meshFor(g, mat)) +
                            ",\"translation\":" + vec(a.c, 3) + ",\"scale\":" + vec(s, 3)));
    }
    groups.push_back(g.node("\"name\":\"Atoms\"," + children(kids)));
  }
  if (!scene.bonds.empty()) {
    std::map<std::string, std::string> elementOf;   // atom name -> element
    for (const ViewerScene::Sphere& a : scene.atoms) elementOf[a.name] = a.element;
    std::vector<int> kids;
    for (const ViewerScene::Bond& b : scene.bonds) {
      const std::string e1 = elementOf.count(b.end1) ? elementOf[b.end1] : b.end1;
      const std::string e2 = elementOf.count(b.end2) ? elementOf[b.end2] : b.end2;
      std::vector<int> halves;
      const int h1 = rod(g, cyl, b.name + " " + b.end1, b.a, b.mid, b.r,
                         g.material(b.rgba1, e1, false));
      const int h2 = rod(g, cyl, b.name + " " + b.end2, b.mid, b.b, b.r,
                         g.material(b.rgba2, e2, false));
      if (h1 >= 0) halves.push_back(h1);
      if (h2 >= 0) halves.push_back(h2);
      if (!halves.empty())
        kids.push_back(g.node("\"name\":" + str(b.name) + "," + children(halves)));
    }
    groups.push_back(g.node("\"name\":\"Bonds\"," + children(kids)));
  }
  if (!scene.meshes.empty()) {
    std::vector<int> kids;
    std::map<std::string, int> seen;
    for (const ViewerScene::Mesh& m : scene.meshes) {
      const std::string name = m.name + " " + std::to_string(++seen[m.name]);
      const int mesh = g.mesh(name, meshPrimitives(g, m, name));
      kids.push_back(g.node("\"name\":" + str(name) + ",\"mesh\":" + std::to_string(mesh)));
    }
    groups.push_back(g.node("\"name\":\"Surfaces\"," + children(kids)));
  }
  if (!scene.lines.empty()) {
    std::vector<int> kids;
    std::map<std::string, int> seen;
    for (const ViewerScene::Line& l : scene.lines) {
      const std::string name = l.name + " " + std::to_string(++seen[l.name]);
      const int n = rod(g, cyl, name, l.a, l.b, LINE_RADIUS, g.material(l.rgba, l.name, false));
      if (n >= 0) kids.push_back(n);
    }
    groups.push_back(g.node("\"name\":\"Lines\"," + children(kids)));
  }

  //  Turn the world so that the camera looks down -Z with +Y up, centred on
  //  the middle of the scene: R (p - c) = R p - R c.
  SbRotation r = SbRotation::identity();
  if (view.valid)
    r = SbRotation(view.orientation[0], view.orientation[1], view.orientation[2],
                   view.orientation[3]).inverse();
  SbVec3f t;
  r.multVec(SbVec3f(scene.center[0], scene.center[1], scene.center[2]), t);
  t.negate();
  float q[4], tr[3] = {t[0], t[1], t[2]};
  r.getValue(q[0], q[1], q[2], q[3]);
  std::vector<int> top;
  top.push_back(g.node("\"name\":\"ECCE scene\",\"rotation\":" + vec(q, 4) +
                       ",\"translation\":" + vec(tr, 3) + "," + children(groups)));
  std::string cameras;
  if (view.valid) {
    SbVec3f cp;
    r.multVec(SbVec3f(view.position[0] - scene.center[0], view.position[1] - scene.center[1],
                      view.position[2] - scene.center[2]), cp);
    const float cpos[3] = {cp[0], cp[1], cp[2]};
    if (view.ortho)
      cameras = "{\"name\":\"View\",\"type\":\"orthographic\",\"orthographic\":{\"xmag\":" +
                num(0.5 * view.height * view.aspect) + ",\"ymag\":" + num(0.5 * view.height) +
                ",\"znear\":" + num(view.znear) + ",\"zfar\":" + num(view.zfar) + "}}";
    else
      cameras = "{\"name\":\"View\",\"type\":\"perspective\",\"perspective\":{\"yfov\":" +
                num(view.yfov) + ",\"aspectRatio\":" + num(view.aspect) +
                ",\"znear\":" + num(view.znear) + ",\"zfar\":" + num(view.zfar) + "}}";
    top.push_back(g.node("\"name\":\"View\",\"camera\":0,\"translation\":" + vec(cpos, 3)));
  }

  auto list = [](const std::vector<std::string>& v) {
    std::string o = "[";
    for (size_t i = 0; i < v.size(); i++) o += (i ? "," : "") + v[i];
    return o + "]";
  };
  std::string top_s;
  for (size_t i = 0; i < top.size(); i++) top_s += (i ? "," : "") + std::to_string(top[i]);
  std::string json = "{\"asset\":{\"version\":\"2.0\",\"generator\":" +
      str(std::string("ECCE ") + Ecce::ecceVersion()) + "}"
      ",\"extras\":{\"units\":\"angstrom\",\"background\":" + vec(view.background, 3) + "}"
      ",\"scene\":0,\"scenes\":[{\"name\":\"ECCE\",\"nodes\":[" + top_s + "]}]"
      ",\"nodes\":" + list(g.nodes) + ",\"meshes\":" + list(g.meshes) +
      ",\"materials\":" + list(g.materials) + ",\"accessors\":" + list(g.accessors) +
      ",\"bufferViews\":" + list(g.views) +
      ",\"buffers\":[{\"byteLength\":" + std::to_string(g.bin.size()) + "}]" +
      (cameras.empty() ? "" : ",\"cameras\":[" + cameras + "]") + "}";
  while (json.size() % 4) json += ' ';

  std::string out;
  put32(out, 0x46546C67);                       // "glTF"
  put32(out, 2);
  put32(out, (uint32_t)(12 + 8 + json.size() + 8 + g.bin.size()));
  put32(out, (uint32_t)json.size());
  put32(out, 0x4E4F534A);                       // "JSON"
  out += json;
  put32(out, (uint32_t)g.bin.size());
  put32(out, 0x004E4942);                       // "BIN"
  out += g.bin;

  std::ofstream f(path.c_str(), std::ios::binary);
  if (!f) return "cannot write " + path;
  f.write(out.data(), out.size());
  f.close();
  return f.good() ? "" : "could not write " + path;
}
