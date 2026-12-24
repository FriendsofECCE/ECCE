// The numerics of ECCE's analysis scripts, text in and text out, so that they
// need nothing beyond Python's standard library.  The first argument names the
// analysis; the script that runs it says what the numbers mean.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "util/Wham.H"

namespace {

const char* kUsage =
  "usage: ecce-numerics wham < requests\n"
  "Requests, one per line, answered in turn:\n"
  "  settings K CENTRE RATE START  the next window's spring by its settings (nan: not given;\n"
  "                                START 1: the centre was left to grompp)\n"
  "  x BYTES | f BYTES             the next window's distances or forces: an .xvg table of that\n"
  "                                many bytes follows (ps; nm or kJ/mol/nm)\n"
  "  window BEGIN                  ends a window; its first BEGIN ps are left out. Answer:\n"
  "      window STATE K CENTRE SAMPLES LENGTH STEP MEAN DRIFT(0|1) MEAN SPREAD SHIFT TIME\n"
  "      or: badtable x|f\n"
  "  solve KT BINS BOOTSTRAPS BLOCKTAUS MINBLOCKS MAXBLOCKS SEED\n"
  "                                WHAM on all windows with STATE ok. Answer: change, mid, pmf (kT),\n"
  "                                counts, tau, blocks, short, replica (kT) lines, then end\n";

double number(const std::string& text)
{
  char* end = 0;
  const double v = std::strtod(text.c_str(), &end);
  if (text.empty() || *end) throw std::runtime_error("not a number: " + text);
  return v;
}

//  nan has a sign on some systems
void put(double v)
{
  if (std::isnan(v)) std::fputs(" nan", stdout);
  else std::printf(" %.17g", v);
}

void row(const char* name, const std::vector<double>& v)
{
  std::fputs(name, stdout);
  for (double x : v) put(x);
  std::putchar('\n');
}

int wham()
{
  static const char* const states[] = {"ok", "nodata", "moves", "forces", "nodistance", "short"};
  std::vector<Wham::Window> windows;
  Wham::Settings settings;
  Wham::Series x, f;
  std::string bad, line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::vector<std::string> w;
    for (std::string s; in >> s;) w.push_back(s);
    if (w.empty()) continue;
    if (w[0] == "settings" && w.size() == 5) {
      settings.k = number(w[1]);
      settings.centre = number(w[2]);
      settings.rate = number(w[3]);
      settings.startFromGrompp = number(w[4]) != 0;
    } else if ((w[0] == "x" || w[0] == "f") && w.size() == 2) {
      const double bytes = number(w[1]);
      if (!(bytes >= 0 && bytes < 4e9)) throw std::runtime_error("a table of " + w[1] + " bytes");
      std::string text(static_cast<size_t>(bytes), '\0');
      if (!text.empty() && !std::cin.read(&text[0], static_cast<std::streamsize>(text.size())))
        throw std::runtime_error("a table is cut short");
      if (!Wham::readTable(text, w[0] == "x" ? x : f) && bad.empty()) bad = w[0];
    } else if (w[0] == "window" && w.size() == 2) {
      if (!bad.empty()) {
        std::printf("badtable %s\n", bad.c_str());
      } else {
        Wham::Window one = Wham::window(x, f, settings, number(w[1]));
        double mean = 0;
        for (double v : one.x) mean += v / one.x.size();
        std::printf("window %s", states[one.state]);
        put(one.k);
        put(one.centre);
        std::printf(" %lu", static_cast<unsigned long>(one.x.size()));
        put(one.length);
        put(one.dt);
        put(mean);
        std::printf(" %d", one.drift.known ? 1 : 0);
        put(one.drift.mean);
        put(one.drift.spread);
        put(one.drift.shift);
        put(one.drift.time);
        std::putchar('\n');
        if (one.state == Wham::Window::OK) windows.push_back(std::move(one));
      }
      std::fflush(stdout);
      settings = Wham::Settings();
      x = f = Wham::Series();
      bad.clear();
    } else if (w[0] == "solve" && w.size() == 8) {
      Wham::Options o;
      o.kT = number(w[1]);
      o.bins = static_cast<int>(number(w[2]));
      o.bootstraps = static_cast<int>(number(w[3]));
      o.blockTaus = number(w[4]);
      o.minBlocks = static_cast<int>(number(w[5]));
      o.maxBlocks = static_cast<int>(number(w[6]));
      o.seed = static_cast<unsigned long long>(number(w[7]));
      if (windows.size() < 2) throw std::runtime_error("WHAM needs at least two windows with data");
      if (!(o.kT > 0) || o.bins < 1 || o.minBlocks < 2 || o.maxBlocks < o.minBlocks || !(o.blockTaus > 0))
        throw std::runtime_error("the settings of WHAM are out of range");
      Wham::Result r;
      if (!Wham::solve(windows, o, r)) throw std::runtime_error("the distance is the same in all windows");
      row("change", std::vector<double>(1, r.change));
      row("mid", r.mid);
      row("pmf", r.pmf);
      for (const std::vector<double>& c : r.counts) row("counts", c);
      std::vector<double> tau, blocks, few;
      for (const Wham::Window& one : windows) {
        tau.push_back(one.tau);
        blocks.push_back(one.blocks);
        few.push_back(one.isShort ? 1 : 0);
      }
      row("tau", tau);
      row("blocks", blocks);
      row("short", few);
      for (const std::vector<double>& p : r.replicas) row("replica", p);
      std::puts("end");
      std::fflush(stdout);
    } else {
      throw std::runtime_error("unknown request: " + line.substr(0, 60));
    }
  }
  return 0;
}

}

int main(int argc, char** argv)
{
  const std::string what = argc == 2 ? argv[1] : "";
#ifdef _WIN32
  _setmode(_fileno(stdin), _O_BINARY);
#endif
  std::ios::sync_with_stdio(false);
  try {
    if (what == "wham") return wham();
  } catch (const std::exception& e) {
    std::fprintf(stderr, "ecce-numerics: %s\n", e.what());
    return 1;
  }
  const bool asked = what == "--help" || what == "-h";
  std::fputs(kUsage, asked ? stdout : stderr);
  return asked ? 0 : 2;
}
