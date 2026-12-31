#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <utility>

#include "util/MdAnalysis.H"
#include "util/MdWhole.H"

namespace {

typedef std::vector<double> Coords;

//  With more molecules than this the group is a solvent or an ion cloud, not
//  a complex whose parts belong next to each other.
const size_t kComplex = 64;

//  Frames of the chosen atoms, whole and followed; one object per pass.
class Whole
{
  public:
    explicit Whole(const MdWholeAtoms& a) : p_a(a) {}

    bool place(const MdFrame& f, Coords& x, std::string& error)
    {
      if (f.natoms != p_a.natoms) {
        error = "the trajectory has " + std::to_string(f.natoms) + " atoms and the topology " +
                std::to_string(p_a.natoms);
        return false;
      }
      p_all.assign(f.x.begin(), f.x.end());
      for (const std::pair<int, int>& s : p_a.steps) {
        double d[3];
        for (int k = 0; k < 3; k++) d[k] = p_all[3 * s.second + k] - p_all[3 * s.first + k];
        mdMinimumImage(d, f.box);
        for (int k = 0; k < 3; k++) p_all[3 * s.second + k] = p_all[3 * s.first + k] + d[k];
      }
      const size_t n = p_a.atoms.size();
      x.resize(3 * n);
      for (size_t i = 0; i < n; i++)
        for (int k = 0; k < 3; k++) x[3 * i + k] = p_all[3 * p_a.atoms[i].index + k];
      const bool first = p_centres.empty();
      Coords now = centres(x);
      if (first) {
        p_centres = now;
        if (p_start.size() <= kComplex + 1) gather(f.box);
      } else {
        for (size_t m = 0; m + 1 < p_start.size(); m++) image(p_centres, m, now, m, f.box);
      }
      for (size_t m = 0; m + 1 < p_start.size(); m++)
        for (size_t i = p_start[m]; i < p_start[m + 1]; i++)
          for (int k = 0; k < 3; k++) x[3 * i + k] += p_centres[3 * m + k] - now[3 * m + k];
      return true;
    }

  private:
    //  p_centres[m] becomes the image of now[j] nearest to at[a].
    void image(const Coords& at, size_t a, const Coords& now, size_t j, const float box[3][3])
    {
      double d[3], base[3];
      for (int k = 0; k < 3; k++) { base[k] = at[3 * a + k]; d[k] = now[3 * j + k] - base[k]; }
      mdMinimumImage(d, box);
      for (int k = 0; k < 3; k++) p_centres[3 * j + k] = base[k] + d[k];
    }

    Coords centres(const Coords& x)
    {
      if (p_start.empty()) {
        for (size_t i = 0; i < p_a.atoms.size(); i++)
          if (i == 0 || p_a.atoms[i].molecule != p_a.atoms[i - 1].molecule) p_start.push_back(i);
        p_start.push_back(p_a.atoms.size());
      }
      Coords c(3 * (p_start.size() - 1), 0.0);
      for (size_t m = 0; m + 1 < p_start.size(); m++) {
        for (size_t i = p_start[m]; i < p_start[m + 1]; i++)
          for (int k = 0; k < 3; k++) c[3 * m + k] += x[3 * i + k];
        for (int k = 0; k < 3; k++) c[3 * m + k] /= (double)(p_start[m + 1] - p_start[m]);
      }
      return c;
    }

    double apart(const Coords& now, size_t i, size_t j, const float box[3][3])
    {
      double d[3];
      for (int k = 0; k < 3; k++) d[k] = now[3 * j + k] - p_centres[3 * i + k];
      mdMinimumImage(d, box);
      return d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
    }

    //  The nearest molecule still loose joins those already placed, so that a
    //  chain of molecules longer than half the box stays together.
    void link(std::vector<size_t>& placed, std::vector<size_t> loose, const Coords& now,
              const float box[3][3])
    {
      if (placed.empty() && !loose.empty()) {
        placed.push_back(loose.front());
        loose.erase(loose.begin());
      }
      while (!loose.empty()) {
        size_t from = 0, to = 0;
        double best = -1;
        for (size_t i : placed)
          for (size_t j = 0; j < loose.size(); j++) {
            const double r = apart(now, i, loose[j], box);
            if (best < 0 || r < best) { best = r; from = i; to = j; }
          }
        const Coords at = p_centres;
        image(at, from, now, loose[to], box);
        placed.push_back(loose[to]);
        loose.erase(loose.begin() + to);
      }
    }

    void groupCentre(int group, const std::map<int, size_t>& slot, const Coords& now, double c[3])
    {
      double total = 0;
      c[0] = c[1] = c[2] = 0;
      for (const MdWholeAtoms::Pulled& p : p_a.pulled) {
        const auto s = slot.find(p.molecule);
        if (p.group != group || s == slot.end()) continue;
        total += p.mass;
        for (int k = 0; k < 3; k++)
          c[k] += p.mass * (p_all[3 * p.index + k] + p_centres[3 * s->second + k] - now[3 * s->second + k]);
      }
      for (int k = 0; k < 3 && total > 0; k++) c[k] /= total;
    }

    //  Two groups held at a distance: GROMACS keeps that distance below half the
    //  box, so it decides their images.  Linked by neighbours, a chain pulled off
    //  one end of a stack would come back at the other end.
    void gather(const float box[3][3])
    {
      const Coords now = p_centres;
      std::map<int, size_t> slot;
      for (size_t m = 0; m + 1 < p_start.size(); m++) slot[p_a.atoms[p_start[m]].molecule] = m;
      std::vector<int> in(p_start.size() - 1, 0);      // bit 1, bit 2: holds atoms of that group
      for (const MdWholeAtoms::Pulled& p : p_a.pulled) {
        const auto s = slot.find(p.molecule);
        if (s != slot.end()) in[s->second] |= p.group;
      }
      std::vector<size_t> rest, side[2];
      bool shared = false;
      for (size_t m = 0; m < in.size(); m++) {
        (in[m] == 0 ? rest : side[in[m] == 2]).push_back(m);
        if (in[m] == 3) shared = true;
      }
      std::vector<size_t> placed;
      if (shared || side[0].empty() || side[1].empty()) {
        std::vector<size_t> all;
        for (size_t m = 0; m < in.size(); m++) all.push_back(m);
        link(placed, all, now, box);
        return;
      }
      link(placed, rest, now, box);
      double closest[2] = {-1, -1};
      for (int g = 0; g < 2; g++)
        for (size_t i : placed)
          for (size_t j : side[g]) {
            const double r = apart(now, i, j, box);
            if (closest[g] < 0 || r < closest[g]) closest[g] = r;
          }
      const int stays = closest[1] < closest[0] ? 1 : 0;
      link(placed, side[stays], now, box);
      std::vector<size_t> away;
      link(away, side[1 - stays], now, box);
      double c[3], d[3], to[3];
      groupCentre(stays + 1, slot, now, c);
      groupCentre(2 - stays, slot, now, to);
      for (int k = 0; k < 3; k++) d[k] = to[k] - c[k];
      mdMinimumImage(d, box);
      for (size_t m : away)
        for (int k = 0; k < 3; k++) p_centres[3 * m + k] += c[k] + d[k] - to[k];
    }

    const MdWholeAtoms& p_a;
    std::vector<size_t> p_start;
    Coords p_all, p_centres;
};

//  Calls use(frame, number) for each frame with positions until it returns false.
template <class Use>
bool eachFrame(const MdSource& traj, std::string& error, Use use)
{
  MdTrajectoryReader rd;
  MdFrame f;
  if (!rd.open(traj, error)) return false;
  int n = 0;
  while (rd.next(f, error)) {
    if (f.x.empty()) continue;
    if (!use(f, n++)) break;
  }
  if (!error.empty()) return false;
  if (n == 0) { error = traj.path + " has no frames with positions"; return false; }
  return true;
}

void put(std::string& out, uint32_t v)
{
  for (int s = 24; s >= 0; s -= 8) out += (char)(v >> s & 255);
}

void put(std::string& out, float v)
{
  uint32_t u;
  memcpy(&u, &v, 4);
  put(out, u);
}

std::string trrFrame(const MdFrame& f, const Coords& x)
{
  std::string s;
  put(s, (uint32_t)1993);
  put(s, (uint32_t)13);
  put(s, (uint32_t)12);
  s += "GMX_trn_file";
  const uint32_t natoms = (uint32_t)(x.size() / 3);
  for (uint32_t v : {0u, 0u, 36u, 0u, 0u, 0u, 0u, 12 * natoms, 0u, 0u, natoms, (uint32_t)f.step, 0u}) put(s, v);
  put(s, (float)f.time);
  put(s, 0.0f);
  for (int i = 0; i < 9; i++) put(s, f.box[i / 3][i % 3]);
  for (double v : x) put(s, (float)v);
  return s;
}

}  // namespace

bool readWholeAtoms(const std::string& path, MdWholeAtoms& a, std::string& error)
{
  a = MdWholeAtoms();
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot open " + path; return false; }
  std::map<int, std::vector<int>> bonded;
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    std::string what;
    if (!(ls >> what)) continue;
    int i = 0, j = 0;
    MdWholeAtoms::Atom at;
    bool ok = false;
    if (what == "natoms") ok = bool(ls >> a.natoms);
    else if (what == "atom") {
      ok = bool(ls >> at.index >> at.molecule >> at.mass) && at.index > 0 && at.index <= a.natoms;
      at.index--;
      a.atoms.push_back(at);
    } else if (what == "pull") {
      MdWholeAtoms::Pulled p;
      ok = bool(ls >> p.group >> p.index >> p.molecule >> p.mass) && (p.group == 1 || p.group == 2) &&
           p.index > 0 && p.index <= a.natoms;
      p.index--;
      a.pulled.push_back(p);
    } else if (what == "bond") {
      ok = bool(ls >> i >> j) && i > 0 && j > 0 && i <= a.natoms && j <= a.natoms;
      bonded[i - 1].push_back(j - 1);
      bonded[j - 1].push_back(i - 1);
    }
    if (!ok) { error = path + ": cannot read the line " + line; return false; }
  }
  if (a.atoms.empty()) { error = path + " lists no atoms"; return false; }
  std::vector<bool> seen(a.natoms, false);
  for (const auto& b : bonded) {
    if (seen[b.first]) continue;
    seen[b.first] = true;
    std::vector<int> queue(1, b.first);
    for (size_t q = 0; q < queue.size(); q++) {
      const int at = queue[q];              // a copy: the loop appends to queue
      for (int next : bonded[at]) {
        if (seen[next]) continue;
        seen[next] = true;
        a.steps.push_back(std::make_pair(at, next));
        queue.push_back(next);
      }
    }
  }
  return true;
}

bool writeWhole(const MdSource& traj, const MdWholeAtoms& atoms, bool firstOnly,
                const std::string& out, int& frames, std::string& error)
{
  FILE *h = fopen(out.c_str(), "wb");
  if (!h) { error = "cannot write " + out; return false; }
  Whole whole(atoms);
  Coords x;
  std::string bad;
  frames = 0;
  bool ok = eachFrame(traj, error, [&](const MdFrame& f, int) {
    if (!whole.place(f, x, bad)) return false;
    const std::string s = trrFrame(f, x);
    if (fwrite(s.data(), 1, s.size(), h) != s.size()) bad = "cannot write " + out + ": is the disk full?";
    frames++;
    return bad.empty() && !firstOnly;
  });
  if (fclose(h) != 0 && bad.empty()) bad = "cannot write " + out + ": is the disk full?";
  if (!bad.empty()) error = bad;
  return ok && bad.empty();
}

bool gyration(const MdSource& traj, const MdWholeAtoms& atoms, double from, double to,
              GyrationResult& out, std::string& error)
{
  out = GyrationResult();
  double total = 0;
  for (const MdWholeAtoms::Atom& a : atoms.atoms) total += a.mass;
  if (total <= 0) { error = "the group has no mass"; return false; }
  Whole whole(atoms);
  Coords x;
  std::string bad;
  if (!eachFrame(traj, error, [&](const MdFrame& f, int) {
        if (f.time > to + 1e-6) return false;
        if (!whole.place(f, x, bad)) return false;    // also before "from": the box is crossed there too
        if (f.time < from - 1e-6) return true;
        double c[3] = {0, 0, 0}, s[3] = {0, 0, 0};
        for (size_t i = 0; i < atoms.atoms.size(); i++)
          for (int k = 0; k < 3; k++) c[k] += atoms.atoms[i].mass * x[3 * i + k] / total;
        for (size_t i = 0; i < atoms.atoms.size(); i++)
          for (int k = 0; k < 3; k++) {
            const double d = x[3 * i + k] - c[k];
            s[k] += atoms.atoms[i].mass * d * d / total;
          }
        out.time.push_back(f.time);
        out.value.push_back(std::sqrt(s[0] + s[1] + s[2]));
        for (int k = 0; k < 3; k++) out.value.push_back(std::sqrt(s[(k + 1) % 3] + s[(k + 2) % 3]));
        return true;
      })) return false;
  if (!bad.empty()) { error = bad; return false; }
  if (out.time.empty()) { error = "no frames between the chosen times"; return false; }
  return true;
}

bool chainSizes(const MdSource& traj, const MdWholeAtoms& atoms, double from, double to,
                ChainResult& out, std::string& error)
{
  out = ChainResult();
  const std::vector<MdWholeAtoms::Atom>& at = atoms.atoms;
  std::vector<size_t> start;
  for (size_t i = 0; i <= at.size(); i++)
    if (i == at.size() || i == 0 || at[i].molecule != at[i - 1].molecule) start.push_back(i);
  std::vector<std::pair<int, int>> steps = atoms.steps;
  std::vector<bool> bonded(atoms.natoms, false);
  for (const std::pair<int, int>& s : steps) bonded[s.first] = bonded[s.second] = true;
  std::vector<size_t> chains;     // index into start of each chain kept
  for (size_t c = 0; c + 1 < start.size(); c++) {
    if (start[c + 1] - start[c] < 2) { out.single++; continue; }
    chains.push_back(c);
    bool any = false;
    for (size_t i = start[c]; i < start[c + 1] && !any; i++) any = bonded[at[i].index];
    //  No bonds known (a code that lists none): a bead follows the one before it.
    for (size_t i = start[c] + 1; !any && i < start[c + 1]; i++)
      steps.push_back(std::make_pair(at[i - 1].index, at[i].index));
  }
  out.chains = (int)chains.size();
  if (chains.empty()) { error = "no molecule has two or more of the chosen atoms"; return false; }
  for (size_t c : chains) {
    double m = 0;
    for (size_t i = start[c]; i < start[c + 1]; i++) m += at[i].mass;
    if (m <= 0) { error = "a chain of the group has no mass"; return false; }
  }
  std::vector<double> x;
  std::string bad;
  if (!eachFrame(traj, error, [&](const MdFrame& f, int) {
        if (f.time > to + 1e-6) return false;
        if (f.time < from - 1e-6) return true;
        if (f.natoms != atoms.natoms) {
          bad = "the trajectory has " + std::to_string(f.natoms) + " atoms and the topology " +
                std::to_string(atoms.natoms);
          return false;
        }
        x.assign(f.x.begin(), f.x.end());
        for (const std::pair<int, int>& s : steps) {
          double d[3];
          for (int k = 0; k < 3; k++) d[k] = x[3 * s.second + k] - x[3 * s.first + k];
          mdMinimumImage(d, f.box);
          for (int k = 0; k < 3; k++) x[3 * s.second + k] = x[3 * s.first + k] + d[k];
        }
        double sum[4] = {0, 0, 0, 0};
        for (size_t c : chains) {
          double m = 0, cm[3] = {0, 0, 0}, s2 = 0, e2 = 0;
          for (size_t i = start[c]; i < start[c + 1]; i++) {
            m += at[i].mass;
            for (int k = 0; k < 3; k++) cm[k] += at[i].mass * x[3 * at[i].index + k];
          }
          for (int k = 0; k < 3; k++) cm[k] /= m;
          for (size_t i = start[c]; i < start[c + 1]; i++)
            for (int k = 0; k < 3; k++) {
              const double d = x[3 * at[i].index + k] - cm[k];
              s2 += at[i].mass * d * d / m;
            }
          const int a = at[start[c]].index, b = at[start[c + 1] - 1].index;
          for (int k = 0; k < 3; k++) e2 += (x[3 * b + k] - x[3 * a + k]) * (x[3 * b + k] - x[3 * a + k]);
          sum[0] += std::sqrt(s2);
          sum[1] += std::sqrt(e2);
          sum[2] += s2;
          sum[3] += e2;
        }
        out.time.push_back(f.time);
        for (double v : sum) out.value.push_back(v / chains.size());
        return true;
      })) return false;
  if (!bad.empty()) { error = bad; return false; }
  if (out.time.empty()) { error = "no frames between the chosen times"; return false; }
  return true;
}

bool frameTimes(const MdSource& traj, std::vector<double>& times, std::string& error)
{
  times.clear();
  return eachFrame(traj, error, [&](const MdFrame& f, int) { times.push_back(f.time); return true; });
}

bool readGroAtoms(const std::string& path, std::vector<GroAtom>& atoms, std::string& error)
{
  atoms.clear();
  std::ifstream in(path.c_str());
  if (!in) { error = "cannot open " + path; return false; }
  std::string line;
  while (std::getline(in, line)) {
    std::istringstream ls(line);
    GroAtom a;
    if (!(ls >> a.residue >> a.resname >> a.name)) {
      error = path + ": cannot read the line " + line;
      return false;
    }
    atoms.push_back(a);
  }
  return true;
}

bool writeGroFrames(const MdSource& traj, const std::vector<GroAtom>& atoms,
                    const std::vector<std::pair<int, std::string>>& picks,
                    std::string& error)
{
  std::multimap<int, std::string> want;
  for (const auto& p : picks) want.insert(p);
  std::string bad;
  size_t made = 0;
  if (!eachFrame(traj, error, [&](const MdFrame& f, int n) {
        const auto range = want.equal_range(n);
        if (range.first == range.second) return true;
        if ((size_t)f.natoms != atoms.size()) {
          bad = "the trajectory has " + std::to_string(f.natoms) + " atoms and the topology " +
                std::to_string(atoms.size());
          return false;
        }
        for (auto p = range.first; p != range.second; ++p) {
          FILE *h = fopen(p->second.c_str(), "wb");
          if (!h) { bad = "cannot write " + p->second; return false; }
          fprintf(h, "Frame of a trajectory, t= %.5f step= %ld\n%5d\n", f.time, f.step, f.natoms);
          for (int i = 0; i < f.natoms; i++) {
            const GroAtom& a = atoms[i];
            fprintf(h, "%5d%-5.5s%5.5s%5d%8.3f%8.3f%8.3f", a.residue % 100000, a.resname.c_str(),
                    a.name.c_str(), (i + 1) % 100000, f.x[3 * i], f.x[3 * i + 1], f.x[3 * i + 2]);
            if (!f.v.empty())
              fprintf(h, "%8.4f%8.4f%8.4f", f.v[3 * i], f.v[3 * i + 1], f.v[3 * i + 2]);
            fputc('\n', h);
          }
          fprintf(h, "%10.5f%10.5f%10.5f", f.box[0][0], f.box[1][1], f.box[2][2]);
          if (f.box[0][1] != 0 || f.box[0][2] != 0 || f.box[1][0] != 0 || f.box[1][2] != 0 ||
              f.box[2][0] != 0 || f.box[2][1] != 0)
            fprintf(h, "%10.5f%10.5f%10.5f%10.5f%10.5f%10.5f", f.box[0][1], f.box[0][2],
                    f.box[1][0], f.box[1][2], f.box[2][0], f.box[2][1]);
          fputc('\n', h);
          const bool wrong = ferror(h) != 0;
          if (fclose(h) != 0 || wrong) { bad = "cannot write " + p->second + ": is the disk full?"; return false; }
          made++;
        }
        return made < want.size();
      })) return false;
  if (!bad.empty()) { error = bad; return false; }
  if (made < want.size()) { error = "the trajectory ends before the last chosen frame"; return false; }
  return true;
}
