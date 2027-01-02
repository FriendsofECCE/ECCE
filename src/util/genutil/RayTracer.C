/**
 * @file
 *
 * A small ray tracer for molecular pictures (see util/RayTracer.H).
 *
 * One bounding volume hierarchy holds every primitive; each picture sample
 * follows its ray through transparent layers.  The plain look lights every
 * layer as the viewer does; the glossy look as POV-Ray lights ECCE's .pov
 * export (PovrayCmd), with soft shadows and ambient occlusion as options.
 * Random numbers come from the pixel's position, so a picture does not
 * depend on the number of threads.
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <tuple>
#include <thread>

#include "util/RayTracer.H"

namespace raytrace {

Vec3 normalize(const Vec3 &v)
{
  const float l = std::sqrt(dot(v, v));
  return l > 0 ? v * (1.0f / l) : Vec3(0, 0, 1);
}

Camera perspective(const Vec3 &eye, const Vec3 &target, const Vec3 &up,
                   float heightAngle, float aspect)
{
  Camera c;
  c.ortho = false;
  c.eye = eye;
  c.dir = normalize(target - eye);
  const Vec3 right = normalize(cross(c.dir, up));
  const Vec3 upv = cross(right, c.dir);
  const float halfH = std::tan(heightAngle * 0.5f);
  const float halfW = halfH * aspect;
  c.corner = eye + c.dir - right * halfW - upv * halfH;
  c.du = right * (2 * halfW);
  c.dv = upv * (2 * halfH);
  return c;
}

Camera orthographic(const Vec3 &eye, const Vec3 &target, const Vec3 &up,
                    float height, float aspect)
{
  Camera c;
  c.ortho = true;
  c.eye = eye;
  c.dir = normalize(target - eye);
  const Vec3 right = normalize(cross(c.dir, up));
  const Vec3 upv = cross(right, c.dir);
  c.corner = eye - right * (0.5f * height * aspect) - upv * (0.5f * height);
  c.du = right * (height * aspect);
  c.dv = upv * height;
  return c;
}

bool parseQuality(const std::string &word, Quality &q)
{
  if (word == "draft") q = DRAFT;
  else if (word == "good") q = GOOD;
  else if (word == "best") q = BEST;
  else return false;
  return true;
}

const char *qualityName(Quality q)
{
  return q == DRAFT ? "draft" : (q == BEST ? "best" : "good");
}

bool parseLook(const std::string &word, Look &look)
{
  if (word == "plain") look = PLAIN;
  else if (word == "glossy") look = GLOSSY;
  else if (word == "soft") look = SOFT;
  else if (word == "publication") look = PUBLICATION;
  else return false;
  return true;
}

const char *lookName(Look look)
{
  switch (look) {
    case PLAIN: return "plain";
    case SOFT: return "soft";
    case PUBLICATION: return "publication";
    default: return "glossy";
  }
}

void applyLook(Look look, Options &opt)
{
  opt.look = look;
  opt.shadows = look != PLAIN;
  opt.softShadows = look == SOFT || look == PUBLICATION;
  opt.ambientOcclusion = opt.softShadows;
  opt.outlines = look == PUBLICATION;
  opt.quality = look == PUBLICATION ? BEST : GOOD;
  opt.depthCue = 0;
}

void fitCamera(Scene &scene, float margin)
{
  Camera &c = scene.camera;
  const float wlen = std::sqrt(dot(c.du, c.du)), hlen = std::sqrt(dot(c.dv, c.dv));
  if (!(wlen > 0) || !(hlen > 0)) return;
  const Vec3 right = c.du * (1 / wlen), up = c.dv * (1 / hlen);
  const Vec3 fwd = normalize(cross(up, right));
  //  Coordinates on the picture plane about its foot point o (where the
  //  line of sight from the eye meets it); a sphere's silhouette reaches a
  //  little further out than its centre's distance plus its radius.
  const float dist = c.ortho ? 0 : dot(c.corner - c.eye, fwd);
  if (!c.ortho && !(dist > 0)) return;
  const Vec3 o = c.ortho ? c.corner : c.eye + fwd * dist;
  const float inf = std::numeric_limits<float>::infinity();
  float x0 = inf, x1 = -inf, y0 = inf, y1 = -inf;
  auto add = [&](const Vec3 &p, float r) {
    const Vec3 d = c.ortho ? p - o : p - c.eye;
    float x = dot(d, right), y = dot(d, up), grow = r;
    if (!c.ortho) {
      const float z = dot(d, fwd);
      if (!(z > r * 1.01f)) return;   // at or behind the eye: it cannot be framed
      x *= dist / z;
      y *= dist / z;
      grow = r * dist / std::sqrt(z * z - r * r);
    }
    x0 = std::min(x0, x - grow);
    x1 = std::max(x1, x + grow);
    y0 = std::min(y0, y - grow);
    y1 = std::max(y1, y + grow);
  };
  for (const Sphere &s : scene.spheres)
    if (s.radius > 0) add(s.centre, s.radius);
  for (const Cylinder &cy : scene.cylinders) {
    add(cy.a, cy.radius);
    add(cy.b, cy.radius);
  }
  for (const Triangle &t : scene.triangles)
    for (int k = 0; k < 3; k++) add(t.p[k], 0);
  if (!(x1 > x0) || !(y1 > y0)) return;
  const float aspect = wlen / hlen, keep = std::max(0.05f, 1 - 2 * margin);
  const float h = std::max(y1 - y0, (x1 - x0) / aspect) / keep, w = h * aspect;
  const float cx = 0.5f * (x0 + x1), cy = 0.5f * (y0 + y1);
  c.corner = o + right * (cx - 0.5f * w) + up * (cy - 0.5f * h);
  c.du = right * w;
  c.dv = up * h;
}

namespace {

const float INF = std::numeric_limits<float>::infinity();

struct Ray {
  Vec3 o, d;
};

struct Box {
  Vec3 lo{INF, INF, INF}, hi{-INF, -INF, -INF};
  void extend(const Vec3 &p)
  {
    lo = Vec3(std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z));
    hi = Vec3(std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z));
  }
  void extend(const Box &b)
  {
    if (b.lo.x > b.hi.x) return;   // empty
    extend(b.lo);
    extend(b.hi);
  }
  float area() const
  {
    if (lo.x > hi.x) return 0;
    const Vec3 e = hi - lo;
    return 2 * (e.x * e.y + e.y * e.z + e.z * e.x);
  }
};

enum { SPHERE, CYLINDER, TRIANGLE };

struct Prim {
  int type;
  unsigned index;
  Box box;
  Vec3 centroid;
};

struct Node {
  Box box;
  unsigned first = 0;   // leaf: first primitive; inner: left child (right is first + 1)
  unsigned count = 0;   // primitives in a leaf, 0 for an inner node
};

struct Hit {
  float t = INF;
  int type = -1;
  unsigned index = 0;
  float u = 0, v = 0;   // barycentric for a triangle
};

struct Surface {
  Vec3 p, n, rgb;
  float alpha = 1;
  bool unlit = false;
};

struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed) : s(seed ? seed : 0x9e3779b9u) {}
  float next()
  {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (s >> 8) * (1.0f / 16777216.0f);
  }
};

uint32_t mix(uint32_t h)
{
  h ^= h >> 16;
  h *= 0x85ebca6bu;
  h ^= h >> 13;
  h *= 0xc2b2ae35u;
  h ^= h >> 16;
  return h;
}

class Tracer
{
public:
  Tracer(const Scene &scene, const Options &opt);
  // False when cancel was set before the row was done.
  bool renderRow(int y, float *rowRgb, float *rowDepth, const std::atomic<bool> *cancel) const;
  size_t primitives() const { return p_prims.size(); }
  int samplesPerPixel() const { return p_grid * p_grid; }
  float diameter() const { return 2 * p_radius; }

private:
  const Scene &p_scene;
  const Options &p_opt;
  std::vector<Prim> p_prims;
  std::vector<Node> p_nodes;
  Vec3 p_centre;
  float p_radius = 0;
  float p_eps = 1e-6f;
  float p_aoDist = 1;
  int p_grid = 1;
  int p_aoSamples = 0;       // a hit
  int p_shadowSamples = 1;   // a hit
  bool p_plain = false;
  Vec3 p_key, p_back;   // towards the key light; towards the camera (orthographic)
  Vec3 p_keyU, p_keyV;  // across the key light's disc (soft shadows)
  Vec3 p_light;         // the point light beside the camera (glossy)
  Vec3 p_viewDir;
  float p_zNear = 0, p_zFar = 1;   // the scene along p_viewDir, for depth cueing

  unsigned build(unsigned node, unsigned start, unsigned end, int depth);
  bool closest(const Ray &r, float tmax, Hit &hit, int skipType, unsigned skipIndex) const;
  bool hitPrim(const Prim &p, const Ray &r, float tmax, Hit &hit) const;
  Surface surfaceAt(const Ray &r, const Hit &h) const;
  float alphaOf(const Hit &h) const;
  bool backOfTransparent(const Ray &r, const Hit &h) const;
  bool opaqueHit(Ray r, float tmax, Hit &hit, int skipType, unsigned skipIndex) const;
  Vec3 shade(const Surface &s, const Ray &r, const Hit &h, Rng &rng, Vec3 &spec) const;
  float ambientOcclusion(const Vec3 &from, const Vec3 &n, const Hit &h, Rng &rng) const;
  Ray primaryRay(float u, float v) const;
  Vec3 trace(Ray r, Rng &rng, const Vec3 &bg) const;
};

bool hitBox(const Box &b, const Ray &r, const Vec3 &inv, float tmax, float &tnear)
{
  float t0 = 0, t1 = tmax;
  for (int a = 0; a < 3; a++) {
    float ta = (b.lo[a] - r.o[a]) * inv[a];
    float tb = (b.hi[a] - r.o[a]) * inv[a];
    if (ta > tb) std::swap(ta, tb);
    // NaN (0 * inf, a ray in the slab's plane) leaves the bounds as they were.
    if (ta > t0) t0 = ta;
    if (tb < t1) t1 = tb;
    if (t0 > t1) return false;
  }
  tnear = t0;
  return true;
}

Tracer::Tracer(const Scene &scene, const Options &opt) : p_scene(scene), p_opt(opt)
{
  Box all;
  for (unsigned i = 0; i < scene.spheres.size(); i++) {
    const Sphere &s = scene.spheres[i];
    if (!(s.radius > 0)) continue;
    Prim p;
    p.type = SPHERE;
    p.index = i;
    const Vec3 r(s.radius, s.radius, s.radius);
    p.box.extend(s.centre - r);
    p.box.extend(s.centre + r);
    p.centroid = s.centre;
    p_prims.push_back(p);
  }
  for (unsigned i = 0; i < scene.cylinders.size(); i++) {
    const Cylinder &c = scene.cylinders[i];
    const Vec3 ax = c.b - c.a;
    if (!(c.radius > 0) || dot(ax, ax) <= 0) continue;
    Prim p;
    p.type = CYLINDER;
    p.index = i;
    const Vec3 r(c.radius, c.radius, c.radius);
    p.box.extend(c.a - r);
    p.box.extend(c.a + r);
    p.box.extend(c.b - r);
    p.box.extend(c.b + r);
    p.centroid = (c.a + c.b) * 0.5f;
    p_prims.push_back(p);
  }
  for (unsigned i = 0; i < scene.triangles.size(); i++) {
    const Triangle &t = scene.triangles[i];
    const Vec3 n = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
    if (!(dot(n, n) > 0)) continue;
    Prim p;
    p.type = TRIANGLE;
    p.index = i;
    for (int k = 0; k < 3; k++) p.box.extend(t.p[k]);
    p.centroid = (t.p[0] + t.p[1] + t.p[2]) * (1.0f / 3);
    p_prims.push_back(p);
  }
  for (const Prim &p : p_prims) all.extend(p.box);
  if (!p_prims.empty()) {
    p_centre = (all.lo + all.hi) * 0.5f;
    const Vec3 e = all.hi - all.lo;
    p_radius = 0.5f * std::sqrt(dot(e, e));
    p_nodes.reserve(2 * p_prims.size());
    p_nodes.push_back(Node());
    build(0, 0, (unsigned)p_prims.size(), 0);
  }
  p_eps = 1e-4f * std::max(p_radius, 1e-3f);
  p_plain = opt.look == PLAIN;
  //  Crevices between atoms and under bonds are a few Angstrom deep; a
  //  longer reach only greys whole molecules.
  p_aoDist = opt.aoDistance > 0 ? opt.aoDistance
                                : std::min(3.5f, std::max(p_radius, 1e-3f));
  p_grid = opt.quality == DRAFT ? 1 : (opt.quality == GOOD ? 4 : 5);
  //  With many samples a pixel, a few occlusion and shadow rays a sample
  //  already average out; a draft picture has one sample, so it takes more.
  p_aoSamples = !opt.ambientOcclusion ? 0 : (p_grid == 1 ? 16 : 6);
  p_shadowSamples = !opt.softShadows || p_plain ? 1 : (p_grid == 1 ? 6 : 3);

  const Camera &c = scene.camera;
  const Vec3 right = normalize(c.du), up = normalize(c.dv);
  //  Towards the camera along its axis (the window may be off-centre).
  p_back = normalize(cross(c.du, c.dv));
  //  Soft shadows: the key light 45 degrees up and 35 to the left of the
  //  view, so shadows fall on the atoms and bonds below and to the right.
  //  Plain: the viewer's light, a little up and to the left.
  p_key = p_plain ? normalize(right * -0.45f + up * 0.55f + p_back)
                  : normalize(right * -0.41f + up * 0.71f + p_back * 0.58f);
  p_keyU = normalize(cross(p_key, up));
  p_keyV = cross(p_keyU, p_key);
  //  Where ECCE's .pov export puts its light: the camera moved back by the
  //  viewer light's direction, about an Angstrom.
  p_light = c.eye + right * -0.2f + up * 0.2f + p_back * 0.98f;
  p_viewDir = -p_back;
  p_zNear = INF;
  p_zFar = -INF;
  for (const Prim &p : p_prims)
    for (int k = 0; k < 8; k++) {
      const Vec3 q((k & 1) ? p.box.hi.x : p.box.lo.x, (k & 2) ? p.box.hi.y : p.box.lo.y,
                   (k & 4) ? p.box.hi.z : p.box.lo.z);
      const float z = dot(q, p_viewDir);
      p_zNear = std::min(p_zNear, z);
      p_zFar = std::max(p_zFar, z);
    }
  if (!c.ortho) p_zNear = std::max(p_zNear, dot(c.eye, p_viewDir));   // nothing behind the eye is seen
  if (!(p_zFar > p_zNear)) p_zNear = 0, p_zFar = 1;
}

unsigned Tracer::build(unsigned node, unsigned start, unsigned end, int depth)
{
  Box box, cbox;
  for (unsigned i = start; i < end; i++) {
    box.extend(p_prims[i].box);
    cbox.extend(p_prims[i].centroid);
  }
  p_nodes[node].box = box;
  const unsigned n = end - start;
  if (n <= 4 || depth > 60) {
    p_nodes[node].first = start;
    p_nodes[node].count = n;
    return node;
  }
  // Binned surface area heuristic on the widest axis of the centroids.
  const Vec3 ext = cbox.hi - cbox.lo;
  const int axis = ext.x > ext.y ? (ext.x > ext.z ? 0 : 2) : (ext.y > ext.z ? 1 : 2);
  const float lo = cbox.lo[axis], width = ext[axis];
  unsigned mid = start + n / 2;
  if (width > 0) {
    const int BINS = 16;
    Box bins[BINS];
    unsigned counts[BINS] = {0};
    auto binOf = [&](const Prim &p) {
      int b = (int)(BINS * (p.centroid[axis] - lo) / width);
      return std::min(std::max(b, 0), BINS - 1);
    };
    for (unsigned i = start; i < end; i++) {
      const int b = binOf(p_prims[i]);
      counts[b]++;
      bins[b].extend(p_prims[i].box);
    }
    float rightArea[BINS];
    unsigned rightCount[BINS];
    Box acc;
    unsigned cnt = 0;
    for (int b = BINS - 1; b > 0; b--) {
      acc.extend(bins[b]);
      cnt += counts[b];
      rightArea[b] = acc.area();
      rightCount[b] = cnt;
    }
    float best = INF;
    int split = -1;
    acc = Box();
    cnt = 0;
    for (int b = 0; b < BINS - 1; b++) {
      acc.extend(bins[b]);
      cnt += counts[b];
      if (cnt == 0 || rightCount[b + 1] == 0) continue;
      const float cost = acc.area() * cnt + rightArea[b + 1] * rightCount[b + 1];
      if (cost < best) {
        best = cost;
        split = b;
      }
    }
    if (split >= 0) {
      auto it = std::partition(p_prims.begin() + start, p_prims.begin() + end,
                               [&](const Prim &p) { return binOf(p) <= split; });
      mid = (unsigned)(it - p_prims.begin());
    }
  }
  if (mid == start || mid == end) {
    // All centroids in one place: split the list in two halves.
    mid = start + n / 2;
    std::nth_element(p_prims.begin() + start, p_prims.begin() + mid, p_prims.begin() + end,
                     [axis](const Prim &a, const Prim &b) {
                       return a.centroid[axis] < b.centroid[axis];
                     });
  }
  const unsigned left = (unsigned)p_nodes.size();
  p_nodes.push_back(Node());
  p_nodes.push_back(Node());
  p_nodes[node].first = left;
  p_nodes[node].count = 0;
  build(left, start, mid, depth + 1);
  build(left + 1, mid, end, depth + 1);
  return node;
}

bool Tracer::hitPrim(const Prim &p, const Ray &r, float tmax, Hit &hit) const
{
  if (p.type == SPHERE) {
    const Sphere &s = p_scene.spheres[p.index];
    const Vec3 oc = r.o - s.centre;
    const float b = dot(oc, r.d);
    const float c = dot(oc, oc) - s.radius * s.radius;
    const float disc = b * b - c;
    if (disc < 0) return false;
    const float sq = std::sqrt(disc);
    float t = -b - sq;
    if (t <= 0) t = -b + sq;
    if (t <= 0 || t >= tmax) return false;
    hit.t = t;
    hit.type = SPHERE;
    hit.index = p.index;
    return true;
  }
  if (p.type == CYLINDER) {
    const Cylinder &cy = p_scene.cylinders[p.index];
    const Vec3 ax = cy.b - cy.a;
    const float len = std::sqrt(dot(ax, ax));
    const Vec3 w = ax * (1.0f / len);
    const Vec3 oc = r.o - cy.a;
    const float dw = dot(r.d, w), ow = dot(oc, w);
    const Vec3 dp = r.d - w * dw, op = oc - w * ow;
    const float A = dot(dp, dp), B = dot(dp, op), C = dot(op, op) - cy.radius * cy.radius;
    float best = tmax;
    bool found = false;
    if (A > 1e-12f) {
      const float disc = B * B - A * C;
      if (disc >= 0) {
        const float sq = std::sqrt(disc);
        const float ts[2] = {(-B - sq) / A, (-B + sq) / A};
        for (float t : ts) {
          if (t <= 0 || t >= best) continue;
          const float y = ow + t * dw;
          if (y >= 0 && y <= len) {
            best = t;
            found = true;
            break;
          }
        }
      }
    }
    if (cy.caps && std::fabs(dw) > 1e-12f) {
      const float ys[2] = {0, len};
      for (float yc : ys) {
        const float t = (yc - ow) / dw;
        if (t <= 0 || t >= best) continue;
        const Vec3 q = op + dp * t;
        if (dot(q, q) <= cy.radius * cy.radius) {
          best = t;
          found = true;
        }
      }
    }
    if (!found) return false;
    hit.t = best;
    hit.type = CYLINDER;
    hit.index = p.index;
    return true;
  }
  const Triangle &tr = p_scene.triangles[p.index];
  const Vec3 e1 = tr.p[1] - tr.p[0], e2 = tr.p[2] - tr.p[0];
  const Vec3 pv = cross(r.d, e2);
  const float det = dot(e1, pv);
  if (std::fabs(det) < 1e-14f) return false;
  if (tr.cullBack && det < 0) return false;   // the back of a solid shape
  const float inv = 1.0f / det;
  const Vec3 tv = r.o - tr.p[0];
  const float u = dot(tv, pv) * inv;
  // A little slack closes the cracks between neighbouring triangles, which
  // rounding leaves open and a ray can slip through.
  const float tol = 2e-5f;
  if (u < -tol || u > 1 + tol) return false;
  const Vec3 qv = cross(tv, e1);
  const float v = dot(r.d, qv) * inv;
  if (v < -tol || u + v > 1 + tol) return false;
  const float t = dot(e2, qv) * inv;
  if (t <= 0 || t >= tmax) return false;
  hit.t = t;
  hit.type = TRIANGLE;
  hit.index = p.index;
  hit.u = u;
  hit.v = v;
  return true;
}

bool Tracer::closest(const Ray &r, float tmax, Hit &hit, int skipType,
                     unsigned skipIndex) const
{
  if (p_nodes.empty()) return false;
  const Vec3 inv(1.0f / r.d.x, 1.0f / r.d.y, 1.0f / r.d.z);
  unsigned stack[128];
  int top = 0;
  stack[top++] = 0;
  bool found = false;
  float best = tmax;
  while (top > 0) {
    const Node &node = p_nodes[stack[--top]];
    float tn;
    if (!hitBox(node.box, r, inv, best, tn)) continue;
    if (node.count > 0) {
      for (unsigned i = node.first; i < node.first + node.count; i++) {
        const Prim &p = p_prims[i];
        if (p.type == skipType && p.index == skipIndex) continue;
        if (hitPrim(p, r, best, hit)) {
          best = hit.t;
          found = true;
        }
      }
    } else if (top < 126) {
      // The nearer child last, so it is taken first.
      float t0, t1;
      const bool h0 = hitBox(p_nodes[node.first].box, r, inv, best, t0);
      const bool h1 = hitBox(p_nodes[node.first + 1].box, r, inv, best, t1);
      if (h0 && h1) {
        if (t0 < t1) {
          stack[top++] = node.first + 1;
          stack[top++] = node.first;
        } else {
          stack[top++] = node.first;
          stack[top++] = node.first + 1;
        }
      } else if (h0) {
        stack[top++] = node.first;
      } else if (h1) {
        stack[top++] = node.first + 1;
      }
    }
  }
  return found;
}

Surface Tracer::surfaceAt(const Ray &r, const Hit &h) const
{
  Surface s;
  s.p = r.o + r.d * h.t;
  if (h.type == SPHERE) {
    const Sphere &sp = p_scene.spheres[h.index];
    s.n = (s.p - sp.centre) * (1.0f / sp.radius);
    s.rgb = sp.rgb;
    s.alpha = sp.alpha;
    s.unlit = sp.unlit;
  } else if (h.type == CYLINDER) {
    const Cylinder &cy = p_scene.cylinders[h.index];
    const Vec3 ax = cy.b - cy.a;
    const float len = std::sqrt(dot(ax, ax));
    const Vec3 w = ax * (1.0f / len);
    const float y = dot(s.p - cy.a, w);
    const Vec3 radial = s.p - (cy.a + w * y);
    const float rl2 = dot(radial, radial);
    if (cy.caps && rl2 < 0.98f * cy.radius * cy.radius && (y < p_eps || y > len - p_eps))
      s.n = y < len * 0.5f ? -w : w;
    else
      s.n = normalize(radial);
    s.rgb = cy.rgb;
    s.alpha = cy.alpha;
    s.unlit = cy.unlit;
  } else {
    const Triangle &t = p_scene.triangles[h.index];
    const float w0 = 1 - h.u - h.v;
    if (t.hasNormals) {
      s.n = normalize(t.n[0] * w0 + t.n[1] * h.u + t.n[2] * h.v);
    } else {
      s.n = normalize(cross(t.p[1] - t.p[0], t.p[2] - t.p[0]));
    }
    s.rgb = t.rgb[0] * w0 + t.rgb[1] * h.u + t.rgb[2] * h.v;
    s.alpha = t.alpha;
    s.unlit = t.unlit;
  }
  if (dot(s.n, r.d) > 0) s.n = -s.n;   // both sides are lit
  return s;
}

float Tracer::alphaOf(const Hit &h) const
{
  return h.type == SPHERE ? p_scene.spheres[h.index].alpha
       : (h.type == CYLINDER ? p_scene.cylinders[h.index].alpha
                             : p_scene.triangles[h.index].alpha);
}

// A see-through triangle whose own normals face away from the ray: the
// inside of a closed surface (surfaces come with outward normals).
bool Tracer::backOfTransparent(const Ray &r, const Hit &h) const
{
  const Triangle &t = p_scene.triangles[h.index];
  if (t.alpha >= 0.99f || t.unlit || !t.hasNormals) return false;
  const float w0 = 1 - h.u - h.v;
  return dot(t.n[0] * w0 + t.n[1] * h.u + t.n[2] * h.v, r.d) > 0;
}

// The first opaque primitive along r.  Transparent ones (orbital lobes, see-
// through atoms) are passed: they cast no shadow and hide no sky, as in the
// viewer, where a lobe never darkens what lies behind it.
bool Tracer::opaqueHit(Ray r, float tmax, Hit &hit, int skipType, unsigned skipIndex) const
{
  float travelled = 0;
  for (int layer = 0; layer < 16; layer++) {
    Hit h;
    if (!closest(r, tmax, h, skipType, skipIndex)) return false;
    if (alphaOf(h) >= 0.99f) {
      hit = h;
      hit.t += travelled;
      return true;
    }
    r.o = r.o + r.d * h.t;
    travelled += h.t;
    if (tmax < INF) tmax -= h.t;
    skipType = h.type;
    skipIndex = h.index;
  }
  return false;
}

float Tracer::ambientOcclusion(const Vec3 &from, const Vec3 &n, const Hit &h, Rng &rng) const
{
  if (p_aoSamples <= 0) return 1;
  const Vec3 a = std::fabs(n.x) > 0.9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0);
  const Vec3 t1 = normalize(cross(n, a)), t2 = cross(n, t1);
  float occ = 0;
  const float off = rng.next();
  for (int k = 0; k < p_aoSamples; k++) {
    // Cosine-weighted directions, stratified in angle.
    const float phi = 6.2831853f * ((k + off) / p_aoSamples);
    const float r2 = rng.next();
    const float sr = std::sqrt(r2);
    const Vec3 d = normalize(t1 * (std::cos(phi) * sr) + t2 * (std::sin(phi) * sr) +
                             n * std::sqrt(std::max(0.0f, 1 - r2)));
    Hit oh;
    if (opaqueHit(Ray{from, d}, p_aoDist, oh, h.type, h.index)) {
      // Near occluders count fully, those at the end of the range less.
      const float f = oh.t / p_aoDist;
      occ += 1 - f * f;
    }
  }
  return 1 - occ / p_aoSamples;
}

// The diffuse colour; the white highlight goes to spec, so the caller can
// keep it bright on a transparent surface.
Vec3 Tracer::shade(const Surface &s, const Ray &r, const Hit &h, Rng &rng, Vec3 &spec) const
{
  spec = Vec3();
  if (s.unlit) return s.rgb;
  const Vec3 from = s.p + s.n * p_eps;
  const Vec3 view = -r.d;
  // A primitive never shadows itself from the lit side; skipping it avoids
  // speckles where a ray grazes its own surface.
  Hit sh;
  if (p_plain) {
    // As the viewer: one light, hard shadows only when asked for.
    float lit = std::max(0.0f, dot(s.n, p_key));
    if (lit > 0 && p_opt.shadows && opaqueHit(Ray{from, p_key}, INF, sh, h.type, h.index))
      lit = 0;
    const float ao = ambientOcclusion(from, s.n, h, rng);
    const float fill = std::max(0.0f, dot(s.n, view));
    const Vec3 half = normalize(p_key + view);
    const float sp = lit > 0 ? 0.3f * std::pow(std::max(0.0f, dot(s.n, half)), 40.0f) *
                                   (lit / std::max(dot(s.n, p_key), 1e-6f))
                             : 0.0f;
    spec = Vec3(sp, sp, sp);
    return s.rgb * (0.22f * ao + 0.62f * lit + 0.28f * fill * (0.5f + 0.5f * ao));
  }
  //  POV-Ray's finishes from ECCE's .pov export: plastic for atoms and bonds,
  //  glassy (with its transmit) for see-through surfaces.  Colours stay as
  //  the viewer has them; a white highlight goes to spec.
  const bool glassy = s.alpha < 0.99f;
  const float ambient = glassy ? 0.8f : 0.4f, diffuse = glassy ? 0.7f : 0.8f;
  auto highlight = [&](const Vec3 &L) {
    if (glassy)   // specular 0.5, roughness 0.05
      return 0.5f * std::pow(std::max(0.0f, dot(s.n, normalize(L + view))), 20.0f);
    //  phong 1, phong_size 40: the light seen in the mirror direction
    const Vec3 refl = r.d - s.n * (2 * dot(r.d, s.n));
    return std::pow(std::max(0.0f, dot(refl, L)), 40.0f);
  };
  float lit = 0, gloss = 0;
  const Vec3 toLight = p_light - s.p;
  const float dist = std::sqrt(dot(toLight, toLight));
  const Vec3 L0 = toLight * (1 / std::max(dist, 1e-6f));
  const float c0 = dot(s.n, L0);
  if (c0 > 0 && !(p_opt.shadows && opaqueHit(Ray{from, L0}, dist, sh, h.type, h.index))) {
    lit = c0;
    gloss = highlight(L0);
  }
  if (p_opt.softShadows) {
    //  Part of the light moves to the upper left as an area light, a disc
    //  about 12 degrees across: its soft shadows fall on the neighbours,
    //  while the light at the camera keeps the colours and highlights.
    float key = 0, keyGloss = 0;
    for (int k = 0; k < p_shadowSamples; k++) {
      const float rr = 0.26f * std::sqrt(rng.next()), phi = 6.2831853f * rng.next();
      const Vec3 L = normalize(p_key + p_keyU * (rr * std::cos(phi)) + p_keyV * (rr * std::sin(phi)));
      const float c = dot(s.n, L);
      if (c <= 0) continue;
      if (p_opt.shadows && opaqueHit(Ray{from, L}, INF, sh, h.type, h.index)) continue;
      key += c;
      keyGloss += highlight(L);
    }
    lit = 0.45f * lit + 0.7f * key / p_shadowSamples;
    gloss += 0.3f * keyGloss / p_shadowSamples;
  }
  const float ao = ambientOcclusion(from, s.n, h, rng);
  spec = Vec3(gloss, gloss, gloss);
  return s.rgb * (ambient * ao + diffuse * lit);
}

Ray Tracer::primaryRay(float u, float v) const
{
  const Camera &c = p_scene.camera;
  const Vec3 p = c.corner + c.du * u + c.dv * v;
  Ray r;
  if (c.ortho) {
    r.d = normalize(c.dir);
    // Start in front of the scene, wherever the near plane of the view is.
    const float s = dot(p_centre - p, r.d) - 1.01f * p_radius;
    r.o = p + r.d * s;
  } else {
    r.o = c.eye;
    r.d = normalize(p - c.eye);
  }
  return r;
}

Vec3 Tracer::trace(Ray r, Rng &rng, const Vec3 &bg) const
{
  Vec3 acc;
  float T = 1;
  int skipType = -1;
  unsigned skipIndex = 0;
  for (int layer = 0; layer < 24; layer++) {
    Hit h;
    if (!closest(r, INF, h, skipType, skipIndex)) {
      acc += bg * T;
      return acc;
    }
    if (!p_plain && h.type == TRIANGLE && backOfTransparent(r, h)) {
      //  The far wall of a see-through surface, seen from inside: drawn, it
      //  doubles the tint and its highlights float in the middle as patches.
      r.o = r.o + r.d * (h.t + p_eps);
      skipType = h.type;
      skipIndex = h.index;
      continue;
    }
    const Surface s = surfaceAt(r, h);
    Vec3 spec;
    Vec3 c = shade(s, r, h, rng, spec);
    float a = s.alpha;
    if (!p_plain && a < 0.99f && !s.unlit) {
      // As POV-Ray's transmit: what lies behind shows through unfiltered,
      // the highlight keeps its full strength.
      c = c * a + spec;
    } else {
      c = (c + spec) * a;
    }
    if (p_opt.depthCue > 0 && !s.unlit) {
      // Depth cueing: the back of the scene fades toward the background.
      float z = (dot(s.p, p_viewDir) - p_zNear) / (p_zFar - p_zNear);
      z = std::min(1.0f, std::max(0.0f, z));
      const float f = std::min(1.0f, p_opt.depthCue) * z * z * (3 - 2 * z);
      c = c * (1 - f) + bg * (a * f);
    }
    acc += c * T;
    T *= 1 - a;
    if (T < 0.004f) return acc;
    // On through the transparent layer; the same convex primitive is not
    // met again on the way out.
    //  A step past a triangle, so its neighbour across the shared edge is
    //  not met again at once.
    r.o = h.type == TRIANGLE ? s.p + r.d * p_eps : s.p;
    skipType = h.type;
    skipIndex = h.index;
  }
  acc += bg * T;
  return acc;
}

bool Tracer::renderRow(int y, float *rowRgb, float *rowDepth,
                       const std::atomic<bool> *cancel) const
{
  const int W = p_opt.width, H = p_opt.height;
  const int g = p_grid;
  for (int x = 0; x < W; x++) {
    if (cancel && cancel->load(std::memory_order_relaxed)) return false;
    //  The gradient runs from white at the top to a light, slightly cool grey.
    const float down = (y + 0.5f) / H;
    const Vec3 bg = p_opt.gradient ? Vec3(1 - 0.15f * down, 1 - 0.14f * down, 1 - 0.12f * down)
                                   : p_opt.background;
    Rng rng(mix((uint32_t)x * 73856093u ^ mix((uint32_t)y * 19349663u + 0x1234567u)));
    Vec3 sum;
    for (int sy = 0; sy < g; sy++)
      for (int sx = 0; sx < g; sx++) {
        const float jx = g == 1 ? 0.5f : (sx + rng.next()) / g;
        const float jy = g == 1 ? 0.5f : (sy + rng.next()) / g;
        const float u = (x + jx) / W;
        const float v = 1 - (y + jy) / H;
        //  Each sample clipped, as POV-Ray does: a white atom's light
        //  beyond 1 does not bleed into its anti-aliased edge.
        const Vec3 t = trace(primaryRay(u, v), rng, bg);
        sum += Vec3(std::min(1.0f, t.x), std::min(1.0f, t.y), std::min(1.0f, t.z));
      }
    sum = sum * (1.0f / (g * g));
    rowRgb[3 * x] = sum.x;
    rowRgb[3 * x + 1] = sum.y;
    rowRgb[3 * x + 2] = sum.z;
    if (rowDepth) {
      Hit h;
      const Ray r = primaryRay((x + 0.5f) / W, 1 - (y + 0.5f) / H);
      rowDepth[x] = closest(r, INF, h, -1, 0) ? h.t : INF;
    }
  }
  return true;
}

// Vertex normals from the mesh itself, for the soft looks.  Meshes come
// with one normal a face, none, or normals from a coarse grid; surface
// meshes are also a little bumpy from triangle to triangle.  A glossy light
// shows all of that as facets or square patches, so each vertex takes the
// area-weighted mean of its faces, smoothed over a few rings of
// neighbours.  A corner whose face bends more than about 35 degrees from
// that keeps the mean of its own side only, so polyhedra keep sharp edges.
// Normals turn to the side the given ones face (outward for surfaces).
bool smoothNormals(std::vector<Triangle> &tris)
{
  typedef std::tuple<long, long, long> Key;
  auto key = [](const Vec3 &p) {
    return Key(std::lround(p.x * 1e4f), std::lround(p.y * 1e4f), std::lround(p.z * 1e4f));
  };
  const size_t n = tris.size();
  std::vector<Vec3> faceN(n);
  std::vector<unsigned> vid(3 * n, 0);
  std::map<Key, unsigned> ids;
  std::vector<std::vector<unsigned>> facesAt;
  std::vector<char> use(n, 0);
  for (size_t i = 0; i < n; i++) {
    const Triangle &t = tris[i];
    if (t.unlit) continue;
    Vec3 f = cross(t.p[1] - t.p[0], t.p[2] - t.p[0]);
    if (!(dot(f, f) > 0)) continue;
    if (t.hasNormals && dot(f, t.n[0] + t.n[1] + t.n[2]) < 0) f = -f;
    faceN[i] = f;
    use[i] = 1;
    for (int k = 0; k < 3; k++) {
      auto it = ids.emplace(key(t.p[k]), (unsigned)facesAt.size()).first;
      if (it->second == facesAt.size()) facesAt.emplace_back();
      vid[3 * i + k] = it->second;
      facesAt[it->second].push_back((unsigned)i);
    }
  }
  if (facesAt.empty()) return false;
  std::vector<Vec3> V(facesAt.size());
  for (size_t v = 0; v < V.size(); v++) {
    Vec3 s;
    for (unsigned j : facesAt[v]) s += faceN[j];
    V[v] = normalize(s);
  }
  for (int pass = 0; pass < 3; pass++) {
    std::vector<Vec3> W = V;
    for (size_t i = 0; i < n; i++) {
      if (!use[i]) continue;
      for (int k = 0; k < 3; k++) {
        const unsigned a = vid[3 * i + k];
        const unsigned b = vid[3 * i + (k + 1) % 3], c = vid[3 * i + (k + 2) % 3];
        //  Across a sharp edge the neighbour does not count.
        if (dot(V[a], V[b]) > 0.8f) W[a] += V[b];
        if (dot(V[a], V[c]) > 0.8f) W[a] += V[c];
      }
    }
    for (size_t v = 0; v < V.size(); v++) V[v] = normalize(W[v]);
  }
  for (size_t i = 0; i < n; i++) {
    if (!use[i]) continue;
    Triangle &t = tris[i];
    const Vec3 own = normalize(faceN[i]);
    for (int k = 0; k < 3; k++) {
      const unsigned v = vid[3 * i + k];
      Vec3 nv = V[v];
      if (dot(nv, own) < 0.8f) {
        Vec3 s;
        for (unsigned j : facesAt[v])
          if (dot(normalize(faceN[j]), own) > 0.8f) s += faceN[j];
        nv = normalize(s);
      }
      t.n[k] = nv;
    }
    t.hasNormals = true;
  }
  return true;
}

// Black lines along every jump in depth (silhouettes and overlaps), centred
// on the jump and about width pixels wide.  Each pixel darkens by how much
// of the line covers it, from its distance to the nearest jump, so the
// lines have smooth edges at any width.
void outline(std::vector<float> &rgb, const std::vector<float> &depth, int W, int H,
             float width, float jump)
{
  //  Bit k: a jump between the pixel and its neighbour at step[k]; the jump
  //  lies half way between the two pixel centres.
  static const int step[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
  auto jumps = [&](float a, float b, float scale) {
    if (a == INF && b == INF) return false;
    return a == INF || b == INF || std::fabs(a - b) > jump * scale;
  };
  std::vector<unsigned char> bits((size_t)W * H, 0);
  bool any = false;
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      for (int k = 0; k < 4; k++) {
        const int xx = x + step[k][0], yy = y + step[k][1];
        if (xx < 0 || xx >= W || yy >= H) continue;
        if (jumps(depth[(size_t)y * W + x], depth[(size_t)yy * W + xx], k < 2 ? 1.0f : 1.42f)) {
          bits[(size_t)y * W + x] |= 1 << k;
          any = true;
        }
      }
  if (!any) return;
  const float half = 0.5f * width;
  const int R = (int)std::ceil(half + 1.5f);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      float best = INF;
      for (int yy = std::max(0, y - R); yy <= std::min(H - 1, y + R); yy++)
        for (int xx = std::max(0, x - R); xx <= std::min(W - 1, x + R); xx++) {
          const unsigned char b = bits[(size_t)yy * W + xx];
          if (!b) continue;
          for (int k = 0; k < 4; k++) {
            if (!(b & (1 << k))) continue;
            const float dx = xx + 0.5f * step[k][0] - x, dy = yy + 0.5f * step[k][1] - y;
            best = std::min(best, dx * dx + dy * dy);
          }
        }
      if (best == INF) continue;
      const float cover = std::min(1.0f, std::max(0.0f, half + 0.5f - std::sqrt(best)));
      for (int c = 0; c < 3; c++) rgb[3 * ((size_t)y * W + x) + c] *= 1 - cover;
    }
}

}

bool render(const Scene &scene, const Options &opt, std::vector<unsigned char> &rgb,
            Stats *stats, std::string *msg, Progress *progress)
{
  const int W = opt.width, H = opt.height;
  if (W <= 0 || H <= 0 || W > 16384 || H > 16384 || (double)W * H > 1.2e8) {
    if (msg) *msg = "picture size must be 1 to 16384 pixels a side";
    return false;
  }
  const auto t0 = std::chrono::steady_clock::now();
  Scene smoothed;
  const Scene *use = &scene;
  if (opt.look != PLAIN) {
    smoothed.triangles = scene.triangles;
    if (smoothNormals(smoothed.triangles)) {
      smoothed.camera = scene.camera;
      smoothed.spheres = scene.spheres;
      smoothed.cylinders = scene.cylinders;
      use = &smoothed;
    }
  }
  Tracer tracer(*use, opt);
  std::vector<float> img((size_t)W * H * 3);
  std::vector<float> depth;
  if (opt.outlines) depth.assign((size_t)W * H, INF);

  int nt = opt.threads > 0 ? opt.threads : (int)std::thread::hardware_concurrency();
  nt = std::max(1, std::min(nt, H));
  std::atomic<int> next(0);
  const std::atomic<bool> *cancel = progress ? &progress->cancel : 0;
  auto work = [&]() {
    for (int y; (y = next++) < H;) {
      if (!tracer.renderRow(y, &img[(size_t)y * W * 3], opt.outlines ? &depth[(size_t)y * W] : 0,
                            cancel))
        return;
      if (progress) progress->rows++;
    }
  };
  std::vector<std::thread> pool;
  for (int i = 1; i < nt; i++) pool.emplace_back(work);
  work();
  for (std::thread &t : pool) t.join();
  if (cancel && cancel->load()) {
    rgb.clear();
    if (msg) *msg = "cancelled";
    return false;
  }

  if (opt.outlines) {
    //  About 2.5 pixels at 1200 x 900, in step with larger pictures.
    const float width = opt.outlineWidth > 0 ? (float)opt.outlineWidth
                                             : std::max(2.5f, std::min(W, H) / 360.0f);
    outline(img, depth, W, H, width, std::max(0.02f * tracer.diameter(), 1e-4f));
  }
  rgb.resize((size_t)W * H * 3);
  for (size_t i = 0; i < rgb.size(); i++) {
    const float v = std::min(1.0f, std::max(0.0f, img[i]));
    rgb[i] = (unsigned char)(v * 255.0f + 0.5f);
  }
  if (stats) {
    stats->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    stats->primitives = tracer.primitives();
    stats->samplesPerPixel = tracer.samplesPerPixel();
    stats->threads = nt;
  }
  return true;
}

namespace {

template <class T> bool writeVec(FILE *f, const std::vector<T> &v)
{
  const uint64_t n = v.size();
  return fwrite(&n, sizeof n, 1, f) == 1 && (n == 0 || fwrite(v.data(), sizeof(T), n, f) == n);
}

template <class T> bool readVec(FILE *f, std::vector<T> &v)
{
  uint64_t n = 0;
  if (fread(&n, sizeof n, 1, f) != 1 || n > (1u << 28)) return false;
  v.resize(n);
  return n == 0 || fread(v.data(), sizeof(T), n, f) == n;
}

}

bool writeScene(const Scene &scene, const std::string &path)
{
  FILE *f = fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = fwrite(&scene.camera, sizeof scene.camera, 1, f) == 1 &&
                  writeVec(f, scene.spheres) && writeVec(f, scene.cylinders) &&
                  writeVec(f, scene.triangles);
  return fclose(f) == 0 && ok;
}

bool readScene(Scene &scene, const std::string &path)
{
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) return false;
  const bool ok = fread(&scene.camera, sizeof scene.camera, 1, f) == 1 &&
                  readVec(f, scene.spheres) && readVec(f, scene.cylinders) &&
                  readVec(f, scene.triangles);
  fclose(f);
  return ok;
}

}
