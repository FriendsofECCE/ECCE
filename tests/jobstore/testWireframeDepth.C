// The wireframe's fade with distance and its mark for waters (#1005).
#include <cmath>
#include <cstdio>

#include "WireframeDepth.H"

using namespace wireframedepth;

static int failures = 0;

static void check(bool ok, const char* what, double got = 0)
{
  if (ok) return;
  failures++;
  fprintf(stderr, "FAIL %s: %g\n", what, got);
}

int main()
{
  // A protein 50 A deep in a clip range that is far deeper.
  Range r = fade(75, 125, 5, false);
  check(r.on && faded(r, 75) == 0, "the front is not faded", faded(r, 75));
  check(std::fabs(faded(r, 125) - 0.7) < 1e-4, "the back is 70 % faded", faded(r, 125));
  check(std::fabs(faded(r, 100) - 0.35) < 1e-4, "the middle is half of that", faded(r, 100));
  // The same molecule from further away looks the same.
  const Range far = fade(1075, 1125, 5, false);
  check(std::fabs(faded(far, 1125) - faded(r, 125)) < 1e-3, "zoom does not change the fade");
  // Shallow molecules fade less, flat ones not at all; no jump between.
  check(faded(fade(10, 15, 1, false), 15) < 0.35, "a small molecule fades less");
  check(!fade(10, 10, 1, false).on, "a flat molecule does not fade");
  check(faded(fade(10, 10.2f, 1, false), 10.2f) < 0.02, "no jump at the flat end");
  // Bonds between balls, and a camera inside the molecule.
  check(faded(fade(75, 125, 5, true), 125) < 0.45, "less beside balls");
  r = fade(-20, 30, 1, false);
  check(r.start == 1 && faded(r, 30) > 0.65, "inside the molecule", r.start);

  check(isWaterMark(8, 100) && !isWaterMark(11, 100) && !isWaterMark(8, 0),
        "a lone oxygen beside a molecule, not an ion nor an atom alone");
  const float red[3] = {1, 0, 0}, white[3] = {1, 1, 1};
  float out[3];
  waterColor(red, white, out);
  check(out[0] == 1 && out[1] == 0.5f && out[2] == 0.5f, "halfway to the background", out[1]);

  if (!failures) printf("ok wireframe depth\n");
  return failures ? 1 : 0;
}
