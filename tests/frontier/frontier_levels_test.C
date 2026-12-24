// HOMO and LUMO of a spin channel, also when an orbital below the highest
// occupied one is empty.
#include <cstdio>
#include "tdat/FrontierLevels.H"

static int bad = 0;
static void check(const char *what, const std::vector<double>& occ, int homo, int lumo)
{
  int h = 9, l = 9;
  frontierLevels(occ, h, l);
  const bool ok = h == homo && l == lumo;
  printf("%s %s: HOMO %d, LUMO %d\n", ok ? "ok  " : "FAIL", what, h, l);
  if (!ok) bad++;
}

int main()
{
  check("closed shell", {2, 2, 0, 0}, 1, 2);
  check("a hole below the highest", {2, 0, 1, 0}, 2, 1);
  check("a spin channel", {1, 0, 1, 0}, 2, 1);
  check("open shell", {2, 1, 1, 0}, 2, 3);
  check("smeared", {2, 1.2, 0.8, 0.01, 0}, 2, 3);
  check("no electron of this spin", {0, 0}, -1, 0);
  check("no empty orbital", {2, 2}, 1, -1);
  check("nothing", {}, -1, -1);
  return bad ? 1 : 0;
}
