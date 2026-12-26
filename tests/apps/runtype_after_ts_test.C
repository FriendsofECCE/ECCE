// The run type a copy gets that goes on from a transition state.
#include <cstdio>
#include "dsm/QstStructures.H"

static int failures = 0;
static void is(const std::string& got, const char *want)
{
  const bool ok = got == want;
  printf("%s: %s\n", ok ? "ok  " : "FAIL", want);
  if (!ok) { printf("  got %s\n", got.c_str()); failures++; }
}

int main()
{
  const std::vector<std::string> all = {"Energy", "Geometry", "Vibration", "IRC",
                                        "Transition State (NEB-TS)"};
  is(runTypeAfterTs("Transition State (NEB-TS) + Frequencies", all), "IRC");
  is(runTypeAfterTs("Transition State (QST)", all), "Vibration");
  is(runTypeAfterTs("Transition State (NEB)", {"Transition State (NEB)", "Energy"}), "Energy");
  is(tsImagesOnly("Transition State (NEB-CI)") ? "images" : "ts", "images");
  is(tsImagesOnly("Transition State (NEB-TS) + Frequencies") ? "images" : "ts", "ts");
  is(tsImagesOnly("Transition State (QST)") ? "images" : "ts", "ts");
  return failures != 0;
}
