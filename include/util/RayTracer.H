/**
 * @file
 *
 * ECCE's own ray tracer: exact spheres and cylinders for atoms and bonds,
 * triangle meshes for surfaces, POV-Ray's plastic and glassy finishes,
 * supersampling and, as options, soft shadows, ambient occlusion, depth
 * cueing and outlines. No GUI, no third-party
 * library, so the same pictures come out on every platform.
 */
#ifndef RAYTRACER_H_
#define RAYTRACER_H_

#include <atomic>
#include <string>
#include <vector>

namespace raytrace {

struct Vec3 {
  float x = 0, y = 0, z = 0;
  Vec3() {}
  Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
  Vec3 operator+(const Vec3 &o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
  Vec3 operator-(const Vec3 &o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
  Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
  Vec3 operator-() const { return Vec3(-x, -y, -z); }
  Vec3 &operator+=(const Vec3 &o) { x += o.x; y += o.y; z += o.z; return *this; }
  float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};

inline float dot(const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3 &a, const Vec3 &b)
{
  return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline Vec3 mul(const Vec3 &a, const Vec3 &b) { return Vec3(a.x * b.x, a.y * b.y, a.z * b.z); }
Vec3 normalize(const Vec3 &v);

// alpha 1 is opaque.  An unlit primitive shows its colour as it is (lines
// drawn with the base-colour light model, for example the cell edges).
struct Sphere {
  Vec3 centre;
  float radius = 1;
  Vec3 rgb{1, 1, 1};
  float alpha = 1;
  bool unlit = false;
};

struct Cylinder {
  Vec3 a, b;
  float radius = 0.1f;
  Vec3 rgb{1, 1, 1};
  float alpha = 1;
  bool caps = false;   // flat discs at both ends; off where spheres cover them
  bool unlit = false;
};

struct Triangle {
  Vec3 p[3];
  Vec3 n[3];           // vertex normals, used when hasNormals
  Vec3 rgb[3];
  float alpha = 1;
  bool hasNormals = false;
  bool unlit = false;
  bool cullBack = false;   // as GL culls a solid shape: seen only from the side p0 p1 p2 run anticlockwise
};

// A ray for the picture point (u, v), both 0..1 from the lower left, goes
// through corner + u du + v dv: from the eye (perspective) or along dir
// (orthographic).
struct Camera {
  bool ortho = false;
  Vec3 eye;
  Vec3 corner;
  Vec3 du, dv;
  Vec3 dir;
};

// heightAngle in radians; aspect is width / height.
Camera perspective(const Vec3 &eye, const Vec3 &target, const Vec3 &up,
                   float heightAngle, float aspect);
Camera orthographic(const Vec3 &eye, const Vec3 &target, const Vec3 &up,
                    float height, float aspect);

struct Scene {
  Camera camera;
  std::vector<Sphere> spheres;
  std::vector<Cylinder> cylinders;
  std::vector<Triangle> triangles;
};

enum Quality { DRAFT, GOOD, BEST };

// GLOSSY shades as POV-Ray draws ECCE's own .pov export: one white point
// light beside the camera, atoms and bonds with its plastic finish (ambient
// 0.4, diffuse 0.8, phong 1), see-through surfaces with its glassy finish
// (ambient 0.8, diffuse 0.7, specular 0.5, see-through), the colours as
// the viewer has them.  PLAIN is lit as the viewer is: a sharper copy of
// the view.  SOFT is GLOSSY with soft shadows and ambient occlusion;
// PUBLICATION adds outlines and more samples.
enum Look { PLAIN, GLOSSY, SOFT, PUBLICATION };

struct Options {
  int width = 800;
  int height = 600;
  Look look = GLOSSY;
  Quality quality = GOOD;
  bool shadows = true;        // hard shadows from the light (beside the camera: barely seen)
  bool softShadows = false;   // the light moves to the upper left and grows: soft shadows on the neighbours
  bool ambientOcclusion = false;
  bool outlines = false;
  float depthCue = 0;         // 0..1: how far the back of the scene fades toward the background
  Vec3 background{1, 1, 1};
  bool gradient = false;      // background from white at the top to a light grey below
  bool fit = true;            // fitCamera() before drawing (RayTraceScene::image)
  int threads = 0;           // 0: one per processor
  float aoDistance = 0;       // 0: a few Angstrom, less for a very small scene
  int outlineWidth = 0;       // pixels; 0: from the size of the picture
};

// Sets the look and what goes with it (shadows, occlusion, outlines,
// quality, depth cueing); single flags may be changed afterwards.
void applyLook(Look look, Options &opt);

// Narrows or widens the camera's picture window onto everything in the
// scene with margin (a fraction of each side) left free, keeping the
// window's aspect, the eye and the direction of view: the molecule fills
// the picture as it fills the viewer.
void fitCamera(Scene &scene, float margin = 0.04f);

struct Stats {
  double seconds = 0;
  size_t primitives = 0;
  int samplesPerPixel = 0;
  int threads = 0;
};

// "draft", "good" or "best"; "plain", "glossy", "soft" or "publication".
bool parseQuality(const std::string &word, Quality &q);
const char *qualityName(Quality q);
bool parseLook(const std::string &word, Look &look);
const char *lookName(Look look);

// Shared with the thread that started render(): rows finished so far, and
// a request to stop.  render() checks cancel between pixels, so it returns
// within about one pixel's work once it is set.
struct Progress {
  std::atomic<int> rows{0};
  std::atomic<bool> cancel{false};
};

// RGB, 8 bits a channel, rows from the top.  False (with msg) for a size
// that is not positive or too large to hold, and for a cancelled picture
// (msg "cancelled", rgb left empty).
bool render(const Scene &scene, const Options &opt, std::vector<unsigned char> &rgb,
            Stats *stats = 0, std::string *msg = 0, Progress *progress = 0);

// The scene as raw bytes, readable by the same build only: for tuning the
// look on a scene taken from ECCE (RayTraceScene, ECCE_RAYTRACE_DUMP).
bool writeScene(const Scene &scene, const std::string &path);
bool readScene(Scene &scene, const std::string &path);

}

#endif
