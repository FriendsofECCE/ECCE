#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "util/MdEnergy.H"

namespace {

const int NAMES_MAGIC = -55555, FRAME_MAGIC = -7777777, NEWEST = 5;
const int MAX_TERMS = 100000, MAX_NAME = 4096, MAX_BLOCKS = 100000;

//  Big-endian (XDR) numbers, read byte by byte.  Nothing seeks: a seek past the
//  end succeeds, and long has 32 bits on Windows.
class Reader
{
public:
  explicit Reader(FILE *f) : p_file(f) {}

  bool atEnd() const { return p_end; }

  uint64_t bits(int n)
  {
    unsigned char b[8] = { 0 };
    if (p_end || fread(b, 1, n, p_file) != (size_t)n) { p_end = true; return 0; }
    uint64_t u = 0;
    for (int i = 0; i < n; i++) u = (u << 8) | b[i];
    return u;
  }
  int32_t integer() { return (int32_t)(uint32_t)bits(4); }
  int64_t large() { return (int64_t)bits(8); }
  double real(bool dbl)
  {
    if (dbl) {
      const uint64_t u = bits(8);
      double d;
      memcpy(&d, &u, 8);
      return d;
    }
    const uint32_t w = (uint32_t)bits(4);
    float x;
    memcpy(&x, &w, 4);
    return x;
  }
  bool skip(uint64_t n)
  {
    char buf[4096];
    while (n && !p_end) {
      const size_t k = (size_t)std::min<uint64_t>(n, sizeof buf);
      if (fread(buf, 1, k, p_file) != k) p_end = true;
      n -= k;
    }
    return !p_end;
  }
  bool text(std::string& s)
  {
    const int32_t n = integer();
    if (p_end || n < 0 || n > MAX_NAME) return false;
    s.assign((n + 3) / 4 * 4, '\0');
    if (n && fread(&s[0], 1, s.size(), p_file) != s.size()) { p_end = true; return false; }
    s.resize(n);
    for (char& c : s) if (c < ' ' || c > '~') c = '?';   // damaged; also keeps a name on its line
    return true;
  }

private:
  FILE *p_file;
  bool p_end = false;
};

struct Header
{
  int version = 0;
  double time = 0;
  int64_t step = 0, nsum = 0, nsteps = 0;
  int nre = 0;
  int eSize = 0;
  std::vector<std::pair<int, int> > data;    // type and count of what follows the energies
};

bool readNames(Reader& in, MdEnergies& out)
{
  const int32_t first = in.integer();
  int32_t n = first;
  out.version = 1;                           // the oldest files start with the count
  if (first < 0) {
    if (first != NAMES_MAGIC) return false;
    out.version = in.integer();
    n = in.integer();
  }
  if (in.atEnd() || out.version < 1 || n <= 0 || n > MAX_TERMS) return false;
  if (out.version > NEWEST) return true;     // refused by the caller, by its number
  out.terms.clear();
  for (int32_t i = 0; i < n; i++) {
    MdEnergyTerm t;
    if (!in.text(t.name)) return false;
    t.unit = "kJ/mol";
    if (out.version >= 2 && !in.text(t.unit)) return false;
    out.terms.push_back(t);
  }
  return true;
}

//  False: no frame starts here (the end of the file, or damaged).
bool readHeader(Reader& in, bool dbl, size_t nterms, Header& h)
{
  h = Header();
  const double first = in.real(dbl);
  if (in.atEnd()) return false;
  int ndisre = 0;
  if (first > -1e10) {
    h.version = 1;
    h.time = first;
    h.step = in.integer();
    if (h.time < 0 || h.time > 1e20) return false;
  } else {
    if (in.integer() != FRAME_MAGIC) return false;
    h.version = in.integer();
    if (h.version < 2 || h.version > NEWEST) return false;
    h.time = in.real(true);
    h.step = in.large();
    h.nsum = in.integer();
    h.nsteps = h.version >= 3 ? in.large() : std::max<int64_t>(1, h.nsum);
    if (h.version >= 5) in.real(true);       // the time step
  }
  h.nre = in.integer();
  const int32_t reserved = in.integer();     // distance restraints before version 4
  if (h.version < 4) ndisre = reserved;
  const int32_t nblock = in.integer();
  if (in.atEnd() || !std::isfinite(h.time) || h.step < 0 || h.nsum < 0 || h.nsteps < 0 ||
      h.nre < 0 || (h.nre > 0 && (size_t)h.nre != nterms) || ndisre < 0 ||
      nblock < 0 || nblock > MAX_BLOCKS) return false;
  const int real = dbl ? 2 : 1;
  if (ndisre > 0) h.data.assign(2, std::make_pair(real, (int)ndisre));
  for (int b = 0; b < nblock; b++) {
    int nsub = 1;
    if (h.version >= 4) {
      in.integer();                          // what the block holds
      nsub = in.integer();
      if (in.atEnd() || nsub < 0 || nsub > MAX_BLOCKS) return false;
    }
    for (int i = 0; i < nsub; i++) {
      const int type = h.version >= 4 ? in.integer() : real;
      const int nr = in.integer();
      if (in.atEnd() || type < 0 || type > 5 || nr < 0) return false;
      h.data.push_back(std::make_pair(type, nr));
    }
  }
  h.eSize = in.integer();
  in.integer();
  in.integer();
  if (in.atEnd()) return false;
  return h.nre == 0 || h.eSize == h.nre * 4 * (dbl ? 8 : 4);
}

bool skipData(Reader& in, const Header& h)
{
  //  int, float, double, int64, char (four bytes each in XDR), string
  static const int SIZE[] = { 4, 4, 8, 8, 4 };
  for (const std::pair<int, int>& d : h.data) {
    if (d.first < 5) {
      if (!in.skip((uint64_t)d.second * SIZE[d.first])) return false;
    } else {
      std::string s;
      for (int i = 0; i < d.second; i++) {
        in.integer();                        // GROMACS writes the length twice
        if (!in.text(s)) return false;
      }
    }
  }
  return true;
}

//  Version 1 kept sums over the whole run; this makes them sums since the
//  frame before, as the later versions store them.
class OldSums
{
public:
  void header(Header& h)
  {
    if (!p_started) {
      p_started = true;
      p_first = p_prev = h.step;
    }
    h.nsum = h.step - p_first + 1;
    h.nsteps = h.step - p_prev;
  }
  void convert(Header& h, const std::vector<double>& e, std::vector<double>& sum,
               std::vector<double>& var)
  {
    if (!p_started) { p_started = true; p_first = p_prev = h.step; }
    auto any = [](const std::vector<double>& v) {
      return std::any_of(v.begin(), v.end(), [](double x) { return x != 0; });
    };
    if (h.nsum > 0 && any(e) && !any(sum)) h.nsum = 0;
    const int64_t all = h.step - p_first + 1;
    if (h.nsum > 1 && h.nsum == all && p_nsum > 0 && p_sum.size() == e.size() && h.step > p_prev) {
      h.nsum = h.step - p_prev;
      const double before = (double)(all - h.nsum);
      for (size_t i = 0; i < e.size(); i++) {
        const double s = sum[i], v = var[i];
        const double d = p_sum[i] / before - s / all;
        sum[i] = s - p_sum[i];
        var[i] = v - p_var[i] - d * d * before * all / (double)h.nsum;
        p_sum[i] = s;
        p_var[i] = v;
      }
      p_nsum = all;
    } else if (h.nsum > 0) {
      p_nsum = h.nsum == all ? all : 0;
      p_sum = sum;
      p_var = var;
    }
    p_prev = h.step;
  }

private:
  bool p_started = false;
  int64_t p_first = 0, p_prev = 0, p_nsum = 0;
  std::vector<double> p_sum, p_var;
};

struct File
{
  FILE *f;
  explicit File(const std::string& p) : f(fopen(p.c_str(), "rb")) {}
  ~File() { if (f) fclose(f); }
};

}  // namespace

bool readEnergies(const std::string& path, const std::vector<size_t>& picks,
                  double from, double to, MdEnergies& out, std::string& error)
{
  out = MdEnergies();
  error.clear();
  File file(path);
  if (!file.f) { error = "cannot open " + path; return false; }

  //  Nothing in the file says its precision; the first frame fits only one.
  Header h;
  bool found = false;
  for (int dbl = 0; dbl < 2 && !found; dbl++) {
    rewind(file.f);
    Reader in(file.f);
    if (!readNames(in, out)) {
      error = in.atEnd() ? path + " is empty or was cut off before its first energies"
                         : path + " is not a GROMACS energy file";
      return false;
    }
    if (out.version > NEWEST) {
      error = path + " has version " + std::to_string(out.version) +
              " of the format; ECCE reads versions 1 to " + std::to_string(NEWEST);
      return false;
    }
    //  An empty frame of version 1 would fit the wrong precision.
    found = readHeader(in, dbl != 0, out.terms.size(), h) && (h.version > 1 || h.nre > 0);
    out.doublePrecision = dbl != 0;
  }
  if (!found) {
    error = path + " has no readable energies: the run stopped before it wrote any, "
            "or the file is damaged";
    return false;
  }
  for (size_t p : picks)
    if (p >= out.terms.size()) { error = "no term " + std::to_string(p + 1); return false; }
  if (picks.empty()) return true;

  rewind(file.f);
  Reader in(file.f);
  readNames(in, out);
  const bool old = out.version == 1, dbl = out.doublePrecision;
  const size_t n = out.terms.size();
  std::vector<double> e(n), sum(n), var(n);
  OldSums sums;
  size_t whole = 0;
  double last = 0;
  bool complete = false;
  for (;;) {
    const int c = getc(file.f);
    if (c == EOF) { complete = true; break; }
    ungetc(c, file.f);
    if (!readHeader(in, dbl, n, h)) break;
    if (h.version == 1) {
      if (!old) break;
      sums.header(h);
    }
    const bool withSums = h.version == 1 || h.nsum > 0;
    for (int i = 0; i < h.nre; i++) {
      e[i] = in.real(dbl);
      var[i] = withSums ? in.real(dbl) : 0;
      sum[i] = withSums ? in.real(dbl) : 0;
      if (h.version == 1) in.real(dbl);      // unused
    }
    if (h.nre > 0 && old && !in.atEnd()) sums.convert(h, e, sum, var);
    if (!skipData(in, h) || in.atEnd()) break;
    whole++;
    last = h.time;
    //  mdrun's times are sums of steps: 1e-6 keeps a frame on the limit.
    if (h.time > to + 1e-6) { complete = true; break; }
    if (h.nre == 0 || h.time < from - 1e-6) continue;
    MdEnergyFrame fr;
    fr.time = h.time;
    fr.step = h.step;
    fr.nsteps = h.nsteps;
    fr.nsum = h.nsum;
    for (size_t p : picks) {
      fr.value.push_back(e[p]);
      fr.sum.push_back(sum[p]);
      fr.var.push_back(var[p]);
    }
    out.frames.push_back(fr);
  }
  if (!complete) {
    if (!whole) {
      error = path + " ends inside its first energies";
      return false;
    }
    char t[40];
    snprintf(t, sizeof t, "%.6g", last);
    out.note = std::string(in.atEnd() ? "The energy file ends inside a frame"
                                      : "The energy file is damaged") +
               " after " + t + " ps; the " + std::to_string(whole) +
               " whole frames before it are used.";
  }
  if (out.frames.empty()) {
    error = "the run has no energies in this time";
    return false;
  }
  return true;
}

//  The definitions of gmx energy: the sums of all energy steps between the
//  frames where the file has them for every frame, else the frames alone.
MdEnergyStats energyStats(const MdEnergies& en, size_t k)
{
  MdEnergyStats st;
  const std::vector<MdEnergyFrame>& fr = en.frames;
  if (fr.empty()) return st;
  const int64_t start = fr[0].step;
  bool sums = true, someSum = fr[0].value[k] != 0, allZero = true;
  int64_t steps = 1;                         // up to the frame before, as counted from the first
  for (size_t f = 0; f < fr.size(); f++) {
    allZero = allZero && fr[f].value[k] == 0;
    if (!f) continue;
    if (fr[f].nsum <= 1 || fr[f].step - start + 1 != steps + fr[f].nsteps) sums = false;
    someSum = someSum || fr[f].sum[k] != 0;
    steps = fr[f].step - start + 1;
  }
  st.exact = sums && (someSum || allZero);

  const int BLOCKS = 5;
  double sum = 0, sum2 = 0, sx = 0, sy = 0, sxx = 0, sxy = 0, np = 0;
  double blockSum = 0, blockN = 0, av = 0, av2 = 0;
  int64_t blockSteps = 0, shortest = 0;
  int blocks = 0;
  auto endBlock = [&]() {
    const double a = blockSum / blockN;
    av += a;
    av2 += a * a;
    if (!blocks++ || blockSteps < shortest) shortest = blockSteps;
    blockSum = blockN = 0;
    blockSteps = 0;
  };
  for (size_t f = 0; f < fr.size(); f++) {
    const bool useSum = st.exact && f > 0;   // the first frame counts as one point
    const double p = useSum ? (double)fr[f].nsum : 1;
    const double s = useSum ? fr[f].sum[k] : fr[f].value[k];
    if (useSum) sum2 += fr[f].var[k];
    if (np > 0) {
      const double d = sum / np - (sum + s) / (np + p);
      sum2 += d * d * np * (np + p) / p;
    }
    np += p;
    sum += s;

    //  Steps from the first one, so that long runs keep their digits.
    const double x = (double)(fr[f].step - start) - 0.5 * ((f ? fr[f].nsteps : 1) - 1);
    sx += p * x;
    sy += s;
    sxx += p * x * x;
    sxy += x * s;

    //  A block ends at the frame nearest to its share of the steps.
    const int64_t here = (fr[f].step - start + 1) * BLOCKS;
    if (f) {
      const int64_t before = (fr[f - 1].step - start + 1) * BLOCKS;
      const int64_t bound = steps * (blocks + 1);
      if (blockSteps > 0 && bound - before < here - bound) endBlock();
    }
    blockSteps += f ? fr[f].step - fr[f - 1].step : 1;
    blockSum += s;
    blockN += p;
    if (here >= steps * (blocks + 1)) endBlock();
  }
  st.points = (int64_t)np;
  st.average = sum / np;
  st.rmsd = sqrt(std::max(sum2 / np, 0.0));
  const double det = np * sxx - sx * sx;
  if (fr.size() > 1 && det > 0) st.drift = (steps - 1) * (np * sxy - sx * sy) / det;
  if (blocks == BLOCKS && 5 * BLOCKS * shortest >= 4 * steps)
    st.error = sqrt(std::max(av2 / BLOCKS - av / BLOCKS * (av / BLOCKS), 0.0) / (BLOCKS - 1));
  return st;
}
