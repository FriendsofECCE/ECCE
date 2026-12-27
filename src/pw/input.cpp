#include "input.hpp"
#include "dispersion.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <istream>
#include <map>
#include <sstream>

namespace pw {
namespace {

std::string lower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// One input line as words, with errors that name the line.
class Line {
 public:
  Line(const std::string& text, int number) : no_(number) {
    std::istringstream is(text);
    std::string w;
    while (is >> w) w_.push_back(w);
  }
  std::size_t size() const { return w_.size(); }
  [[noreturn]] void fail(const std::string& why) const { throw Error("input line " + std::to_string(no_) + ": " + why); }
  const std::string& word(std::size_t i) const {
    if (i >= w_.size()) fail("a value is missing after '" + w_.back() + "'");
    return w_[i];
  }
  double real(std::size_t i) const {
    const std::string& t = word(i);
    std::size_t used = 0;
    double v = 0;
    try { v = std::stod(t, &used); } catch (const std::exception&) { used = 0; }
    if (used != t.size() || !std::isfinite(v)) fail("'" + t + "' is not a number");
    return v;
  }
  double positive(std::size_t i) const {
    const double v = real(i);
    if (!(v > 0)) fail("'" + word(i) + "' must be larger than zero");
    return v;
  }
  int integer(std::size_t i, int least) const {
    const double v = real(i);
    if (v != std::floor(v) || v > 1e6) fail("'" + word(i) + "' is not a whole number, or too large");
    if (v < least) fail("'" + word(i) + "' must be at least " + std::to_string(least));
    return static_cast<int>(v);
  }
  void noMore(std::size_t used, const std::string& hint = "") const {
    if (w_.size() > used) fail("'" + w_[used] + "' is not understood here" + hint);
  }
  // A cutoff with its unit; without one it would be a guess by a factor of two.
  double energy(std::size_t i) const {
    const double v = positive(i);
    if (w_.size() <= i + 1) fail("give the unit: ry, hartree or ev");
    noMore(i + 2);
    const std::string u = lower(word(i + 1));
    if (u == "ry" || u == "rydberg") return v / 2;
    if (u == "ha" || u == "hartree") return v;
    if (u == "ev") return v / kHartreeEv;
    fail("'" + word(i + 1) + "' is not a unit of energy: ry, hartree or ev");
  }
  double force(std::size_t i) const {
    const double v = positive(i);
    if (w_.size() <= i + 1) fail("give the unit: ry/bohr, hartree/bohr or ev/angstrom");
    noMore(i + 2);
    const std::string u = lower(word(i + 1));
    if (u == "ry/bohr") return v / 2;
    if (u == "hartree/bohr" || u == "ha/bohr") return v;
    if (u == "ev/angstrom") return v / kHartreeEv * kBohrAngstrom;
    fail("'" + word(i + 1) + "' is not a unit of force: ry/bohr, hartree/bohr or ev/angstrom");
  }
  double pressure(std::size_t i) const {
    const double v = real(i);
    if (w_.size() <= i + 1) fail("give the unit: kbar or gpa");
    noMore(i + 2);
    const std::string u = lower(word(i + 1));
    if (u == "kbar") return v / kHartreeBohr3Kbar;
    if (u == "gpa") return 10 * v / kHartreeBohr3Kbar;
    fail("'" + word(i + 1) + "' is not a unit of pressure: kbar or gpa");
  }
  double length(std::size_t i) const {
    const std::string u = lower(word(i));
    if (u == "angstrom") return 1 / kBohrAngstrom;
    if (u == "bohr") return 1;
    fail("'" + word(i) + "' is not a unit of length: angstrom or bohr");
  }
 private:
  int no_;
  std::vector<std::string> w_;
};

#ifdef _WIN32
const char* const kSlashes = "/\\";
#else
const char* const kSlashes = "/";
#endif

// file as seen from folder.
std::string inFolder(const std::string& folder, const std::string& file) {
  bool absolute = !file.empty() && std::string(kSlashes).find(file[0]) != std::string::npos;
#ifdef _WIN32
  absolute = absolute || (file.size() > 1 && file[1] == ':');
#endif
  if (folder.empty() || absolute) return file;
  if (file.empty()) return folder;
  return folder.find_last_of(kSlashes) == folder.size() - 1 ? folder + file : folder + "/" + file;
}

}  // namespace

std::string folderOf(const std::string& path) {
  const std::size_t at = path.find_last_of(kSlashes);
  return at == std::string::npos ? "" : path.substr(0, at + 1);
}

Input parseInput(std::istream& is, const std::string& folder) {
  Input in;
  ScfOptions& o = in.scf;
  struct Placed { std::string name; Vector3d x; bool fixed; };
  std::vector<Placed> atoms;
  std::vector<Vector3d> lattice;
  std::map<std::string, std::string> files;
  std::map<std::string, double> startMoments;
  std::string block, pseudoFolder, text;
  double latticeUnit = 0, atomUnit = 0;
  bool functionalGiven = false, pressureGiven = false, inFractions = false, gridGiven = false, stepGiven = false, symmetry = true;
  std::array<int, 3> grid{};
  std::string dosDetail;
  int no = 0;
  while (std::getline(is, text)) {
    ++no;
    const std::size_t hash = text.find('#');
    if (hash != std::string::npos) text.erase(hash);
    const Line l(text, no);
    if (l.size() == 0) continue;
    const std::string key = lower(l.word(0));

    if (!block.empty()) {
      if (key == "end") { block.clear(); continue; }
      if (block == "lattice") {
        lattice.push_back(latticeUnit * Vector3d(l.real(0), l.real(1), l.real(2)));
        l.noMore(3);
      } else if (block == "atoms") {
        atoms.push_back({l.word(0), Vector3d(l.real(1), l.real(2), l.real(3)), l.size() > 4});
        if (l.size() > 4 && lower(l.word(4)) != "fixed") l.fail("after the coordinates only 'fixed' may follow");
        l.noMore(5);
      } else if (block == "kpath") {
        // Only the last point has no number of steps; seen when the next line comes.
        if (!in.path.empty() && in.path.back().steps < 0)
          l.fail("the point before this one needs its number of steps (0 = jump)");
        PathCorner c;
        c.f = Vector3d(l.real(0), l.real(1), l.real(2));
        c.label = l.word(3);
        c.steps = l.size() > 4 ? l.integer(4, 0) : -1;
        l.noMore(5);
        in.path.push_back(c);
      } else {
        KPoint k;
        k.f = Vector3d(l.real(0), l.real(1), l.real(2));
        k.weight = l.positive(3);
        l.noMore(4);
        o.kpoints.push_back(k);
      }
      continue;
    }

    if (key == "title") {
      const std::size_t at = text.find_first_not_of(" \t", text.find_first_not_of(" \t") + 5);
      in.title = at == std::string::npos ? "" : text.substr(at);
      while (!in.title.empty() && std::isspace(static_cast<unsigned char>(in.title.back()))) in.title.pop_back();
    } else if (key == "functional") {
      const std::string v = lower(l.word(1));
      if (v == "pbe") o.functional = Functional::PBE;
      else if (v == "lda") o.functional = Functional::LDA_PW;
      else l.fail("the functional must be lda or pbe");
      functionalGiven = true;
      l.noMore(2);
    } else if (key == "dispersion") {
      const std::string v = lower(l.word(1));
      if (v == "d3bj") o.dispersion = true;
      else if (v == "none") o.dispersion = false;
      else l.fail("the dispersion must be d3bj or none");
      l.noMore(2);
    } else if (key == "pseudo_dir") {
      pseudoFolder = l.word(1);
      l.noMore(2);
    } else if (key == "pseudo") {
      files[l.word(1)] = l.word(2);
      l.noMore(3);
    } else if (key == "cutoff") {
      o.cutoff = l.energy(1);
    } else if (key == "density_cutoff") {
      o.densityCutoff = l.energy(1);
    } else if (key == "fft_grid") {
      for (std::size_t d = 0; d < 3; ++d) o.grid[d] = l.integer(1 + d, 1);
      l.noMore(4);
    } else if (key == "kpoints") {
      if (!o.kpoints.empty()) l.fail("the k-points are given twice");
      std::array<int, 3> n{};
      for (std::size_t d = 0; d < 3; ++d) n[d] = l.integer(1 + d, 1);
      Vector3d shift = Vector3d::Zero();
      if (l.size() > 4) {
        if (lower(l.word(4)) != "shift") l.fail("after the grid only 'shift s1 s2 s3' may follow");
        for (int d = 0; d < 3; ++d) {
          shift[d] = l.real(5 + static_cast<std::size_t>(d));
          if (shift[d] != 0 && shift[d] != 0.5) l.fail("a shift is 0 or 0.5 (of a step of the grid)");
        }
        l.noMore(8);
      }
      o.kpoints = monkhorstPack(n, shift);
      grid = n;
      std::ostringstream s;
      s << n[0] << " x " << n[1] << " x " << n[2] << " grid, shift " << shift[0] << " " << shift[1] << " " << shift[2];
      in.kpointText = s.str();
      gridGiven = true;
    } else if (key == "kpoint_list") {
      if (!o.kpoints.empty()) l.fail("the k-points are given twice");
      block = key;
      in.kpointText = "from a list";
      l.noMore(1);
    } else if (key == "kpath") {
      if (!in.path.empty()) l.fail("the path is given twice");
      block = key;
      l.noMore(1);
    } else if (key == "path_bands") {
      in.pathBands = l.integer(1, 1);
      l.noMore(2);
    } else if (key == "dos") {
      const std::string v = lower(l.word(1));
      if (v != "yes" && v != "no") l.fail("dos is yes or no");
      in.dos.wanted = v == "yes";
      l.noMore(2);
    } else if (key == "dos_grid") {
      for (std::size_t d = 0; d < 3; ++d) in.dos.grid[d] = l.integer(1 + d, 1);
      l.noMore(4);
      dosDetail = key;
    } else if (key == "dos_range") {
      if (lower(l.word(3)) != "ev") l.fail("the range is given in ev: dos_range LOWEST HIGHEST ev");
      in.dos.range = {l.real(1) / kHartreeEv, l.real(2) / kHartreeEv};
      if ((*in.dos.range)[1] <= (*in.dos.range)[0]) l.fail("the second energy must be higher than the first");
      l.noMore(4);
      dosDetail = key;
    } else if (key == "dos_step" || key == "dos_width") {
      (key == "dos_step" ? in.dos.step : in.dos.width) = l.energy(1);
      dosDetail = key;
    } else if (key == "dos_projected") {
      const std::string v = lower(l.word(1));
      if (v != "yes" && v != "no") l.fail("dos_projected is yes or no");
      in.dos.projected = v == "yes";
      l.noMore(2);
      dosDetail = key;
    } else if (key == "dos_sites") {
      for (std::size_t i = 1; i < l.size(); ++i) {
        if (l.word(i).find('/') != std::string::npos) l.fail("a site name cannot hold '/'");
        in.dos.sites.push_back(l.word(i));
      }
      if (l.size() < 2) l.fail("dos_sites needs a name for each atom");
      dosDetail = key;
    } else if (key == "dos_bands") {
      in.dos.bands = l.integer(1, 1);
      l.noMore(2);
      dosDetail = key;
    } else if (key == "bands") {
      o.bands = l.integer(1, 1);
      l.noMore(2);
    } else if (key == "convergence") {
      o.tolerance = l.energy(1);
    } else if (key == "max_iterations") {
      o.maxIterations = l.integer(1, 1);
      l.noMore(2);
    } else if (key == "symmetry") {
      const std::string v = lower(l.word(1));
      if (v != "yes" && v != "no") l.fail("symmetry is yes or no");
      symmetry = v == "yes";
      l.noMore(2);
    } else if (key == "compute_on") {
      const std::string v = lower(l.word(1));
      if (v != "automatic" && v != "processor" && v != "card") l.fail("compute_on is automatic, processor or card");
      o.device = v == "card" ? ScfOptions::Device::Card : v == "automatic" ? ScfOptions::Device::Automatic : ScfOptions::Device::Processor;
      l.noMore(2);
    } else if (key == "mixing") {
      o.mixing = l.positive(1);
      if (o.mixing > 1) l.fail("the mixing factor is between 0 and 1");
      l.noMore(2);
    } else if (key == "kerker") {
      o.kerker = l.real(1);
      if (o.kerker < 0) l.fail("kerker must not be negative");
      l.noMore(2);
    } else if (key == "smearing") {
      const std::string v = lower(l.word(1));
      if (v == "gaussian") o.smearing = Smearing::Gaussian;
      else if (v == "cold" || v == "marzari-vanderbilt") o.smearing = Smearing::Cold;
      else if (v == "methfessel-paxton") o.smearing = Smearing::MethfesselPaxton;
      else if (v != "none") l.fail("the smearing must be gaussian, cold (or marzari-vanderbilt), methfessel-paxton or none");
      l.noMore(2, "; the width is a line of its own, such as 'smearing_width 0.02 ry'");
    } else if (key == "forces" || key == "stress") {
      const std::string v = lower(l.word(1));
      if (v != "yes" && v != "no") l.fail(key + " is yes or no");
      (key == "forces" ? in.forces : in.stress) = v == "yes";
      l.noMore(2);
    } else if (key == "vibrations") {
      const std::string v = lower(l.word(1));
      if (v != "yes" && v != "no") l.fail("vibrations is yes or no");
      in.vibrations.wanted = v == "yes";
      l.noMore(2);
    } else if (key == "vibration_step") {
      in.vibrations.step = l.positive(1) * l.length(2);
      if (in.vibrations.step > 0.2) l.fail("vibration_step must not be larger than 0.2 bohr: the forces are no longer linear there");
      l.noMore(3);
      stepGiven = true;
    } else if (key == "charge") {
      in.crystal.charge = l.real(1);
      l.noMore(2);
    } else if (key == "spin") {
      const std::string v = lower(l.word(1));
      if (v != "yes" && v != "no") l.fail("spin is yes or no");
      o.spin = v == "yes";
      l.noMore(2);
    } else if (key == "start_moment") {
      startMoments[l.word(1)] = l.real(2);
      l.noMore(3);
    } else if (key == "total_moment") {
      o.totalMoment = l.real(1);
      l.noMore(2);
    } else if (key == "relax") {
      const std::string v = lower(l.word(1));
      if (v != "atoms" && v != "cell" && v != "no") l.fail("relax is atoms, cell (the atoms too) or no");
      in.relax.atoms = v != "no";
      in.relax.cell = v == "cell";
      l.noMore(2);
    } else if (key == "relax_energy") {
      in.relax.energy = l.energy(1);
    } else if (key == "relax_force") {
      in.relax.force = l.force(1);
    } else if (key == "relax_pressure") {
      in.relax.pressure = l.pressure(1);
      if (!(in.relax.pressure > 0)) l.fail("relax_pressure must be larger than zero");
    } else if (key == "pressure") {
      in.relax.target = l.pressure(1);
      pressureGiven = true;
    } else if (key == "relax_steps") {
      in.relax.maxSteps = l.integer(1, 1);
      l.noMore(2);
    } else if (key == "smearing_width") {
      o.width = l.energy(1);
    } else if (key == "lattice") {
      block = key;
      latticeUnit = l.length(1);
      l.noMore(2);
    } else if (key == "atoms") {
      block = key;
      inFractions = lower(l.word(1)) == "fractional";
      atomUnit = inFractions ? 1 : l.length(1);
      l.noMore(2);
    } else {
      l.fail("unknown keyword '" + l.word(0) + "'");
    }
  }
  if (!block.empty()) throw Error("the block '" + block + "' has no 'end'");
  if (lattice.size() != 3) throw Error("the lattice block needs three vectors");
  if (atoms.empty()) throw Error("no atoms");
  if (!functionalGiven) throw Error("no functional: lda or pbe");
  if (o.dispersion && !hasDispersion(o.functional))
    throw Error("dispersion d3bj has parameters for the functional pbe only: there are none for lda");
  if (o.cutoff <= 0) throw Error("no cutoff");
  if (o.densityCutoff > 0 && o.densityCutoff < o.cutoff) throw Error("density_cutoff is smaller than cutoff");
  if (o.kpoints.empty()) throw Error("no k-points");
  if (o.width > 0 && o.smearing == Smearing::None) throw Error("smearing_width without a smearing: add 'smearing cold' or another");
  if (stepGiven && !in.vibrations.wanted) throw Error("vibration_step without 'vibrations yes'");
  if (in.crystal.charge != 0 && (in.stress || in.relax.cell))
    throw Error("no stress and no relaxation of the cell with a charge: the energy of the uniform background changes "
                "with the volume, so the pressure is not that of the material");
  if (!in.path.empty()) {
    if (in.path.size() < 2) throw Error("the kpath block needs two points or more");
    if (in.path.back().steps >= 0) throw Error("the last point of the kpath block has no number of steps");
    in.path.back().steps = 0;
  } else if (in.pathBands) throw Error("path_bands without a kpath block");
  if (!in.dos.wanted && !dosDetail.empty()) throw Error(dosDetail + " without 'dos yes'");
  if (in.dos.wanted && !in.dos.grid[0]) {
    if (!gridGiven) throw Error("dos with a list of k-points: give the grid with dos_grid");
    for (int d = 0; d < 3; ++d) in.dos.grid[d] = 2 * grid[d];
  }
  if (!gridGiven) {
    double sum = 0;
    for (const KPoint& k : o.kpoints) sum += k.weight;
    for (KPoint& k : o.kpoints) k.weight /= sum;
  }

  Eigen::Matrix3d rows;
  for (int d = 0; d < 3; ++d) rows.row(d) = lattice[d];
  Crystal& c = in.crystal;
  c.cell = Cell(rows);
  const std::string base = inFolder(folder, pseudoFolder);
  for (const Placed& a : atoms) {
    std::size_t s = 0;
    while (s < c.species.size() && c.species[s].name != a.name) ++s;
    if (s == c.species.size()) {
      Species sp;
      sp.name = a.name;
      const auto f = files.find(a.name);
      sp.file = inFolder(base, f == files.end() ? a.name + ".upf" : f->second);
      sp.pseudo = readUpf(sp.file);
      // One functional for atoms and crystal; mixing them is an error nobody sees in the result.
      if (sp.pseudo.functional != o.functional && !(o.functional == Functional::LDA_PW && sp.pseudo.functional == Functional::LDA_PZ))
        throw Error(sp.file + " is made for another functional (" + sp.pseudo.functionalText + ") than the input asks for");
      if (sp.pseudo.functional == Functional::LDA_PZ) o.functional = Functional::LDA_PZ;
      sp.form = std::make_shared<FormFactors>(sp.pseudo);
      c.species.push_back(std::move(sp));
    }
    in.relax.fixed.push_back(a.fixed);
    c.atoms.push_back({static_cast<int>(s), inFractions ? c.cell.cartesian(a.x) : Vector3d(atomUnit * a.x)});
  }
  if (!in.dos.sites.empty() && !in.dos.projected) throw Error("dos_sites without 'dos_projected yes'");
  if (!in.dos.sites.empty() && in.dos.sites.size() != c.atoms.size())
    throw Error("dos_sites: " + std::to_string(in.dos.sites.size()) + " names for " + std::to_string(c.atoms.size()) + " atoms");
  if (in.dos.projected)
    for (const Species& sp : c.species)
      if (sp.pseudo.orbitals.empty()) throw Error(sp.file + " holds no atomic orbitals: leave out 'dos_projected'");
  if (!o.spin && (o.totalMoment || !startMoments.empty())) throw Error("start_moment and total_moment need 'spin yes'");
  if (o.spin) {
    // Without a word on it every atom starts with a moment: from zero none would ever appear.
    const double each = !startMoments.empty() ? 0 : o.totalMoment ? *o.totalMoment / static_cast<double>(c.atoms.size()) : 1;
    for (const Species& sp : c.species) o.startMoments.push_back(std::max(-sp.pseudo.zValence, std::min(sp.pseudo.zValence, each)));
    for (const auto& m : startMoments) {
      std::size_t s = 0;
      while (s < c.species.size() && c.species[s].name != m.first) ++s;
      if (s == c.species.size()) throw Error("start_moment for " + m.first + ", but there is no such atom");
      o.startMoments[s] = m.second;
    }
  }
  // Atoms with different start moments have different names, hence are different here too.
  // An atom held fixed cannot take the place of one that moves.
  if (symmetry) o.operations = symmetryOperations(c, in.relax.atoms ? in.relax.fixed : std::vector<bool>());
  if (pressureGiven && !in.relax.cell) throw Error("a pressure is given but the cell is not relaxed: add 'relax cell'");
  if (in.relax.atoms && !in.relax.cell && std::count(in.relax.fixed.begin(), in.relax.fixed.end(), false) == 0)
    throw Error("relax atoms, but every atom is fixed");
  for (const Species& sp : c.species)
    if (o.functional == Functional::LDA_PZ && sp.pseudo.functional != Functional::LDA_PZ)
      throw Error("the pseudopotentials use two forms of LDA correlation (Perdew-Wang and Perdew-Zunger)");
  return in;
}

}  // namespace pw
