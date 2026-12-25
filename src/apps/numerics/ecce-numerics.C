// The numerics of ECCE's analysis scripts, text in and text out, so that they
// need nothing beyond Python's standard library.  The first argument names the
// analysis; the script that runs it says what the numbers mean.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "util/Diffraction.H"
#include "util/Latent.H"
#include "util/Wham.H"

namespace {

const char* kUsage =
  "usage: ecce-numerics wham < requests\n"
  "       ecce-numerics xrd-WHAT < blocks > blocks\n"
  "       ecce-numerics qsar-WHAT < blocks > blocks\n"
  "\n"
  "wham: requests, one per line, answered in turn:\n"
  "  settings K CENTRE RATE START  the next window's spring by its settings (nan: not given;\n"
  "                                START 1: the centre was left to grompp)\n"
  "  x BYTES | f BYTES             the next window's distances or forces: an .xvg table of that\n"
  "                                many bytes follows (ps; nm or kJ/mol/nm)\n"
  "  window BEGIN                  ends a window; its first BEGIN ps are left out. Answer:\n"
  "      window STATE K CENTRE SAMPLES LENGTH STEP MEAN DRIFT(0|1) MEAN SPREAD SHIFT TIME\n"
  "      or: badtable x|f\n"
  "  solve KT BINS BOOTSTRAPS BLOCKTAUS MINBLOCKS MAXBLOCKS SEED\n"
  "                                WHAM on all windows with STATE ok. Answer: change, mid, pmf (kT),\n"
  "                                counts, tau, blocks, short, replica (kT) lines, then end\n"
  "\n"
  "xrd-crystal, xrd-powder, xrd-peaks, xrd-debye, xrd-bessel, xrd-cylinder, xrd-lines, xrd-fibre,\n"
  "xrd-frame: the sums of ecce-xrd. In and out are blocks, a line NAME COUNT and that many\n"
  "doubles of this machine; the names are in ecce_xrd.py, which calls this program.\n"
  "\n"
  "qsar-pca, qsar-pls, qsar-permute: the models of ecce-qsar, in the same blocks; tables row by row,\n"
  "the names are in ecce_qsar_chemo.py.\n";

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

// ------------------------------------------------------------------ ecce-xrd

using Diffraction::Row;

class Blocks {
public:
  Blocks()
  {
    std::string line;
    while (std::getline(std::cin, line)) {
      std::istringstream in(line);
      std::string name;
      double count = -1;
      if (!(in >> name >> count) || !(count >= 0 && count < 5e8)) throw std::runtime_error("not a block: " + line.substr(0, 60));
      Row& v = blocks_[name];
      v.resize(static_cast<size_t>(count));
      const std::streamsize bytes = static_cast<std::streamsize>(v.size() * sizeof(double));
      if (bytes && !std::cin.read(reinterpret_cast<char*>(&v[0]), bytes)) throw std::runtime_error("block " + name + " is cut short");
    }
  }
  bool has(const char* name) const { return blocks_.count(name) != 0; }
  const Row& all(const char* name) const
  {
    const auto it = blocks_.find(name);
    if (it == blocks_.end()) throw std::runtime_error(std::string("no block ") + name);
    return it->second;
  }
  const Row& all(const char* name, size_t count) const
  {
    const Row& v = all(name);
    if (v.size() != count) throw std::runtime_error(std::string("block ") + name + " has the wrong size");
    return v;
  }
  double one(const char* name) const { return all(name, 1)[0]; }
  int whole(const char* name) const
  {
    const double v = one(name);
    if (!(v > -1e9 && v < 1e9)) throw std::runtime_error(std::string(name) + " is out of range");
    return static_cast<int>(v);
  }

private:
  std::map<std::string, Row> blocks_;
};

void put(const char* name, const Row& v)
{
  std::printf("%s d %lu\n", name, static_cast<unsigned long>(v.size()));
  if (!v.empty()) std::fwrite(&v[0], sizeof(double), v.size(), stdout);
}

//  "kind": of each atom, from 0; "factors": a1..a4 b1..b4 c of each kind
void readAtoms(const Blocks& in, Diffraction::Atoms& atoms)
{
  const Row& f = in.all("factors");
  if (f.size() % 9) throw std::runtime_error("a form factor has nine numbers");
  for (size_t i = 0; i < f.size(); i += 9) {
    Diffraction::FormFactor one;
    for (int k = 0; k < 4; k++) {
      one.a[k] = f[i + k];
      one.b[k] = f[i + 4 + k];
    }
    one.c = f[i + 8];
    atoms.kinds.push_back(one);
  }
  for (double v : in.all("kind")) atoms.kind.push_back(static_cast<int>(v));
}

Diffraction::Crystal readCrystal(const Blocks& in)
{
  Diffraction::Crystal c;
  readAtoms(in, c);
  const Row& lat = in.all("lattice", 9);
  for (int i = 0; i < 9; i++) c.lattice[i / 3][i % 3] = lat[i];
  c.frac = in.all("frac");
  c.occ = in.all("occ");
  return c;
}

Diffraction::Model readModel(const Blocks& in)
{
  Diffraction::Model m;
  readAtoms(in, m);
  m.r = in.all("r");
  m.phi = in.all("phi");
  m.z = in.all("z");
  return m;
}

Diffraction::Helix readHelix(const Blocks& in)
{
  Diffraction::Helix h;
  if (in.has("helix")) {
    const Row& v = in.all("helix", 4);
    h.repeat = v[0];
    h.units = static_cast<int>(v[1]);
    h.turns = static_cast<int>(v[2]);
    h.weight = v[3];
    if (h.units < 1 || h.units > 10000 || !(h.repeat > 0)) throw std::runtime_error("the helix has no repeat");
  }
  return h;
}

int xrd(const std::string& what)
{
  using namespace Diffraction;
  const Blocks in;
  if (what == "crystal") {
    const Crystal c = readCrystal(in);
    if (in.has("hkl")) {
      put("f2", structureFactors2(c, in.all("hkl"), in.all("s"), in.one("B")));
    } else if (in.has("strongest")) {
      put("strongest", Row(1, strongest(c, in.one("gmax"), in.one("B"))));
    } else {
      Sphere w;
      w.gmax = in.one("gmax");
      if ((w.hasZone = in.has("zone"))) {
        const Row& v = in.all("zone", 4);
        for (int i = 0; i < 3; i++) w.zone[i] = v[i];
        w.offset = v[3];
      }
      if ((w.hasLine = in.has("line"))) {
        const Row& v = in.all("line", 3);
        w.d = v[0];
        w.dtol = v[1];
        w.s = v[2];
      }
      const Reflections r = reflections(c, w, in.one("B"));
      put("hkl", r.hkl);
      put("g", r.g);
      put("f2", r.f2);
    }
  } else if (what == "powder") {
    PowderOptions o;
    o.wavelength = in.one("wavelength");
    const Row& range = in.all("range", 2);
    o.ttMin = range[0];
    o.ttMax = range[1];
    o.bfactor = in.one("B");
    o.dtol = in.one("dtol");
    if ((o.hasPref = in.has("pref"))) {
      const Row& v = in.all("pref", 4);
      for (int i = 0; i < 3; i++) o.pref[i] = v[i];
      o.prefR = v[3];
    }
    const PowderLines r = powder(readCrystal(in), o);
    put("hkl", r.hkl);
    put("d", r.d);
    put("tt", r.tt);
    put("F", r.f);
    put("mult", r.mult);
    put("I", r.intensity);
  } else if (what == "peaks") {
    put("y", peaks(in.all("tt"), in.all("position"), in.all("intensity"), in.one("fwhm"), in.one("eta")));
  } else if (what == "debye") {
    Atoms atoms;
    readAtoms(in, atoms);
    put("I", debye(atoms, in.all("xyz"), in.all("occ"), in.all("q"), in.one("B"), in.one("bin")));
  } else if (what == "bessel") {
    const int top = in.whole("nmax");
    if (top < 0 || top > 100000) throw std::runtime_error("the order is out of range");
    Row out;
    for (double x : in.all("x")) {
      out.resize(out.size() + top + 1);
      bessel(x, top, &out[out.size() - top - 1]);
    }
    put("J", out);
  } else if (what == "cylinder") {
    put("I", cylinder(readModel(in), in.all("R"), in.all("Z"), in.one("B")));
  } else if (what == "lines") {
    const Helix h = readHelix(in);
    if (in.has("layers")) put("I", layerLines(readModel(in), h, in.all("R"), in.all("layers"), in.one("B")));
    else put("I", helixGrid(readModel(in), h, in.all("R"), in.all("Z"), in.one("B"), in.one("length")));
  } else if (what == "fibre") {
    FibreOptions o;
    o.pixels = in.whole("pixels");
    if ((o.film = in.has("film"))) {
      const Row& v = in.all("film", 4);
      o.wavelength = v[0];
      o.distance = v[1];
      o.size = v[2];
      o.tilt = v[3];
    } else {
      const Row& v = in.all("plane", 2);
      o.rmax = v[0];
      o.zmax = v[1];
    }
    o.bfactor = in.one("B");
    o.length = in.one("length");
    o.misalignment = in.one("misalignment");
    o.step = in.one("step");
    const FibreImage p = fibre(readModel(in), readHelix(in), o);
    put("R", p.r);
    put("Z", p.z);
    put("I", p.intensity);
  } else if (what == "frame") {
    FrameOptions o;
    o.pixels = in.whole("pixels");
    o.size = in.one("size");
    o.distance = in.one("distance");
    o.mosaic = in.one("mosaic");
    o.gamma = in.one("gamma");
    o.noise = in.one("noise") != 0;
    o.beamstop = in.one("beamstop") != 0;
    o.dark = in.one("dark") != 0;
    o.seed = static_cast<unsigned long long>(in.one("seed"));
    const Row counts = frame(in.all("x"), in.all("y"), in.all("I"), o);
    put("counts", counts);
    const std::vector<unsigned char> rgb = frameColours(counts, o.gamma, o.dark);
    std::printf("rgb B %lu\n", static_cast<unsigned long>(rgb.size()));
    std::fwrite(&rgb[0], 1, rgb.size(), stdout);
  } else {
    throw std::runtime_error("unknown analysis: xrd-" + what);
  }
  return std::fflush(stdout) ? 1 : 0;
}

// ----------------------------------------------------------------- ecce-qsar

int qsar(const std::string& what)
{
  const Blocks in;
  Latent::Table x(in.whole("rows"), in.whole("columns"));
  if (x.rows < 2 || x.cols < 1) throw std::runtime_error("the table is too small");
  x.v = in.all("x", x.v.size());
  const int scaling = in.whole("scaling"), most = in.whole("components"), groups = in.whole("groups");
  if (scaling < 0 || scaling > Latent::NONE) throw std::runtime_error("unknown scaling");
  if (most < 1 || most > std::min(x.rows, x.cols)) throw std::runtime_error("the number of components is out of range");
  const Latent::Scaling s = static_cast<Latent::Scaling>(scaling);
  if (what == "pca") {
    const Latent::Components c = Latent::pca(x, s, most, groups);
    put("mean", c.data.mean);
    put("scale", c.data.scale);
    put("scores", c.scores.v);
    put("loadings", c.loadings.v);
    put("squares", c.squares);
    put("total", Row(1, c.total));
    put("rest", c.rest.v);
    put("press", c.press);
  } else if (what == "pls") {
    const Latent::Projection r = Latent::pls(x, in.all("y", x.rows), s, most, groups);
    put("mean", r.data.mean);
    put("scale", r.data.scale);
    put("ymean", Row(1, r.yMean));
    put("yscale", Row(1, r.yScale));
    put("weights", r.weights.v);
    put("scores", r.scores.v);
    put("loadings", r.loadings.v);
    put("star", r.star.v);
    put("coef", r.coef.v);
    put("q", r.yLoadings);
    put("rest", r.rest.v);
    put("crossed", r.crossed.v);
  } else if (what == "permute") {
    std::vector<int> orders;
    for (double v : in.all("orders")) {
      if (!(v >= 0 && v < x.rows)) throw std::runtime_error("no such row");
      orders.push_back(static_cast<int>(v));
    }
    const Latent::Chance c = Latent::permuted(x, in.all("y", x.rows), s, most, groups, orders);
    put("r2", c.r2);
    put("q2", c.q2);
  } else {
    throw std::runtime_error("unknown analysis: qsar-" + what);
  }
  return std::fflush(stdout) ? 1 : 0;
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
    const bool model = what.compare(0, 5, "qsar-") == 0;
    if (model || what.compare(0, 4, "xrd-") == 0) {
#ifdef _WIN32
      _setmode(_fileno(stdout), _O_BINARY);
#endif
      return model ? qsar(what.substr(5)) : xrd(what.substr(4));
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "ecce-numerics: %s\n", e.what());
    return 1;
  }
  const bool asked = what == "--help" || what == "-h";
  std::fputs(kUsage, asked ? stdout : stderr);
  return asked ? 0 : 2;
}
