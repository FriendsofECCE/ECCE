// The ray tracer on scenes whose pictures are known: a red ball over a grey
// floor, seen in perspective and orthographic cameras.  Pixel checks: the
// ball's centre is red, the top corners are the background, the key light
// casts a shadow on the floor, the ball is as wide as the camera says,
// a transparent pane blends, outlines are black, and the picture does not
// depend on the number of threads.
#include <cmath>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "util/RayTracer.H"

using namespace raytrace;

static int failures = 0;

static void check(bool ok, const std::string &what)
{
  printf("%s: %s\n", ok ? "ok" : "FAILED", what.c_str());
  if (!ok) failures++;
}

struct Px {
  int r, g, b;
};

static Px at(const std::vector<unsigned char> &img, int w, int x, int y)
{
  const size_t i = 3 * ((size_t)y * w + x);
  return Px{img[i], img[i + 1], img[i + 2]};
}

static std::string str(const Px &p)
{
  char buf[64];
  snprintf(buf, sizeof buf, "(%d,%d,%d)", p.r, p.g, p.b);
  return buf;
}

static void floorTo(Scene &s, float y, float half, const Vec3 &rgb)
{
  const Vec3 a(-half, y, -half), b(half, y, -half), c(half, y, half), d(-half, y, half);
  Triangle t;
  t.rgb[0] = t.rgb[1] = t.rgb[2] = rgb;
  t.p[0] = a; t.p[1] = c; t.p[2] = b;
  s.triangles.push_back(t);
  t.p[0] = a; t.p[1] = d; t.p[2] = c;
  s.triangles.push_back(t);
}

static Scene ballScene(bool ortho, int w, int h)
{
  Scene s;
  Sphere ball;
  ball.centre = Vec3(0, 0, 0);
  ball.radius = 1;
  ball.rgb = Vec3(0.9f, 0.1f, 0.1f);
  s.spheres.push_back(ball);
  floorTo(s, -1.0f, 30.0f, Vec3(0.8f, 0.8f, 0.8f));
  const Vec3 eye(0, 0, 6), target(0, 0, 0), up(0, 1, 0);
  s.camera = ortho ? orthographic(eye, target, up, 4.0f, (float)w / h)
                   : perspective(eye, target, up, 0.7f, (float)w / h);
  return s;
}

static Options draft(int w, int h)
{
  Options o;
  o.width = w;
  o.height = h;
  o.quality = DRAFT;
  o.background = Vec3(0, 0, 1);
  o.ambientOcclusion = false;
  o.threads = 2;
  return o;
}

int main()
{
  const int W = 200, H = 150;
  std::vector<unsigned char> img, noShadow;
  Stats st;
  std::string msg;

  Scene s = ballScene(false, W, H);
  Options o = draft(W, H);
  check(render(s, o, img, &st, &msg) && img.size() == (size_t)W * H * 3,
        "a 200x150 picture is rendered (" + msg + ")");
  const Px c = at(img, W, W / 2, H / 2);
  check(c.r > 120 && c.g < 60 && c.b < 60, "the ball's centre is red " + str(c));
  const Px tl = at(img, W, 0, 0), tr = at(img, W, W - 1, 0);
  check(tl.r == 0 && tl.g == 0 && tl.b == 255 && tr.r == 0 && tr.g == 0 && tr.b == 255,
        "the top corners are the background " + str(tl) + " " + str(tr));
  const Px bl = at(img, W, 0, H - 1);
  check(bl.r > 60 && std::abs(bl.r - bl.g) < 8 && bl.b < 250,
        "the floor is grey at the bottom left " + str(bl));

  // The key light is at the upper left, so the ball's shadow falls on the
  // floor to the lower right of the ball.
  o.shadows = false;
  render(s, o, noShadow);
  long darker = 0, darkerLeft = 0;
  for (int y = H / 2; y < H; y++)
    for (int x = 0; x < W; x++) {
      const Px a = at(img, W, x, y), b = at(noShadow, W, x, y);
      if (b.r - a.r > 40) {
        darker++;
        if (x < W / 2 - 20) darkerLeft++;
      }
    }
  check(darker > 60, "the ball casts a shadow on the floor (" + std::to_string(darker) + " px)");
  check(darkerLeft * 4 < darker, "the shadow lies to the right, away from the light (" +
                                     std::to_string(darkerLeft) + " of " +
                                     std::to_string(darker) + " px left)");

  // The same picture from 1 and 3 threads.
  std::vector<unsigned char> one, three;
  o.shadows = true;
  o.ambientOcclusion = true;
  o.quality = GOOD;
  o.threads = 1;
  render(s, o, one);
  o.threads = 3;
  render(s, o, three);
  check(one == three, "the picture does not depend on the number of threads");
  long sumAo = 0, sumPlain = 0;
  for (size_t i = 0; i < one.size(); i++) sumAo += one[i];
  o.ambientOcclusion = false;
  render(s, o, three);
  for (size_t i = 0; i < three.size(); i++) sumPlain += three[i];
  check(sumAo < sumPlain, "ambient occlusion darkens the picture");

  // Orthographic, 4 units high: the ball (2 units) fills half the height.
  Scene so = ballScene(true, W, H);
  so.triangles.clear();
  o = draft(W, H);
  render(so, o, img);
  int red = 0;
  for (int y = 0; y < H; y++) {
    const Px p = at(img, W, W / 2, y);
    if (p.r > p.b) red++;
  }
  check(std::abs(red - H / 2) <= 2, "orthographic: the ball is " + std::to_string(red) +
                                        " px high in " + std::to_string(H) + " (want " +
                                        std::to_string(H / 2) + ")");

  // A green pane, half transparent, in front of the ball: the centre mixes both.
  Scene sp = ballScene(false, W, H);
  Triangle pane;
  pane.alpha = 0.5f;
  pane.rgb[0] = pane.rgb[1] = pane.rgb[2] = Vec3(0.1f, 0.9f, 0.1f);
  pane.p[0] = Vec3(-3, -3, 2); pane.p[1] = Vec3(3, -3, 2); pane.p[2] = Vec3(0, 3, 2);
  sp.triangles.push_back(pane);
  o = draft(W, H);
  o.shadows = false;
  render(sp, o, img);
  const Px m = at(img, W, W / 2, H / 2);
  check(m.r > 50 && m.g > 50 && m.b < 60, "a half-transparent pane blends with the ball " + str(m));

  // A wide transparent pane between the key light and the ball casts no
  // shadow and hides no sky: the ball looks the same with shadows and
  // ambient occlusion on, as a viewer lobe never darkens what is behind it.
  Scene sw = ballScene(false, W, H);
  sw.triangles.clear();
  pane.alpha = 0.5f;
  pane.p[0] = Vec3(-20, -20, 2); pane.p[1] = Vec3(20, -20, 2); pane.p[2] = Vec3(0, 20, 2);
  sw.triangles.push_back(pane);
  std::vector<unsigned char> lit, flat;
  o = draft(W, H);
  o.shadows = true;
  o.ambientOcclusion = true;
  render(sw, o, lit);
  o.shadows = false;
  o.ambientOcclusion = false;
  render(sw, o, flat);
  const Px pl = at(lit, W, W / 2 - 10, H / 2 - 10), pf = at(flat, W, W / 2 - 10, H / 2 - 10);
  check(std::abs(pl.r - pf.r) + std::abs(pl.g - pf.g) + std::abs(pl.b - pf.b) <= 30,
        "a transparent pane casts no shadow on the ball " + str(pl) + " vs " + str(pf));

  // A cylinder across the view, in front of the ball.
  Scene sc = ballScene(false, W, H);
  Cylinder cy;
  cy.a = Vec3(-2, 0, 1.5f);
  cy.b = Vec3(2, 0, 1.5f);
  cy.radius = 0.2f;
  cy.rgb = Vec3(0.1f, 0.1f, 0.9f);
  sc.cylinders.push_back(cy);
  render(sc, o, img);
  const Px cc = at(img, W, W / 2, H / 2);
  check(cc.b > 120 && cc.r < 60, "the cylinder hides the ball's centre " + str(cc));

  // Outlines: the first pixel of the ball from the left on the middle row is black.
  o = draft(W, H);
  o.outlines = true;
  o.outlineWidth = 1;
  render(so, o, img);
  int x0 = -1;
  for (int x = 0; x < W && x0 < 0; x++) {
    const Px p = at(img, W, x, H / 2);
    if (!(p.r == 0 && p.g == 0 && p.b == 255)) x0 = x;
  }
  const Px edge = x0 >= 0 ? at(img, W, x0, H / 2) : Px{255, 255, 255};
  check(x0 > 0 && edge.r < 20 && edge.g < 20 && edge.b < 20,
        "the ball's outline is black " + str(edge));
  check(at(img, W, W / 2, H / 2).r > 120, "inside the outline the ball is red");

  // Cancel: set before the start, nothing is drawn; set from another thread
  // once rows are coming, render stops long before the last row.
  {
    Progress pr;
    pr.cancel = true;
    std::vector<unsigned char> out;
    std::string m;
    o = draft(W, H);
    check(!render(so, o, out, 0, &m, &pr) && m == "cancelled" && out.empty(),
          "a picture cancelled before it starts is refused: " + m);
    Progress pr2;
    Options big = draft(1600, 1600);
    big.quality = BEST;
    big.threads = 2;
    std::thread stopper([&]() {
      while (pr2.rows.load() < 1) std::this_thread::yield();
      pr2.cancel = true;
    });
    m.clear();
    const bool ok = render(so, big, out, 0, &m, &pr2);
    stopper.join();
    check(!ok && m == "cancelled" && out.empty() && pr2.rows.load() < 1600,
          "a picture cancelled while drawing stops (" + std::to_string(pr2.rows.load()) +
              " of 1600 rows)");
  }

  // An empty scene is the background; a bad size is refused.
  Scene empty;
  empty.camera = s.camera;
  o = draft(8, 8);
  check(render(empty, o, img) && at(img, 8, 4, 4).b == 255, "an empty scene is the background");
  o.width = 0;
  check(!render(empty, o, img, 0, &msg) && !msg.empty(), "a width of 0 is refused");

  printf("%s\n", failures ? "FAILED" : "PASSED");
  return failures ? 1 : 0;
}
