#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>

#include "util/MdTrajectory.H"

namespace {

// XDR is big-endian; the reads below are byte-wise so the host order is moot.
bool readInt(FILE *f, int32_t& v)
{
  unsigned char b[4];
  if (fread(b, 1, 4, f) != 4) return false;
  v = (int32_t)(((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) |
                ((uint32_t)b[2] << 8) | (uint32_t)b[3]);
  return true;
}

bool readLine(FILE *f, std::string& line)
{
  line.clear();
  int c;
  while ((c = getc(f)) != EOF && c != '\n') line += (char)c;
  if (!line.empty() && line.back() == '\r') line.pop_back();
  return c != EOF || !line.empty();
}

bool readReal(FILE *f, bool dbl, double& v)
{
  unsigned char b[8];
  const int n = dbl ? 8 : 4;
  if (fread(b, 1, n, f) != (size_t)n) return false;
  uint64_t u = 0;
  for (int i = 0; i < n; i++) u = (u << 8) | b[i];
  if (dbl) {
    memcpy(&v, &u, 8);
  } else {
    uint32_t w = (uint32_t)u;
    float x;
    memcpy(&x, &w, 4);
    v = x;
  }
  return true;
}

bool readReals(FILE *f, bool dbl, size_t n, std::vector<float>& out)
{
  out.resize(n);
  std::vector<unsigned char> raw(n * (dbl ? 8 : 4));
  if (n && fread(&raw[0], 1, raw.size(), f) != raw.size()) return false;
  for (size_t i = 0; i < n; i++) {
    if (dbl) {
      uint64_t u = 0;
      for (int k = 0; k < 8; k++) u = (u << 8) | raw[i * 8 + k];
      double d;
      memcpy(&d, &u, 8);
      out[i] = (float)d;
    } else {
      uint32_t w = ((uint32_t)raw[i * 4] << 24) | ((uint32_t)raw[i * 4 + 1] << 16) |
                   ((uint32_t)raw[i * 4 + 2] << 8) | raw[i * 4 + 3];
      memcpy(&out[i], &w, 4);
    }
  }
  return true;
}

const int kMagicTrr = 1993;
const int kMagicXtc = 1995;

// The size table of the xtc coder: the integer ranges its small-delta
// codes can address.
const int kFirstIdx = 9;
const int kMagicInts[] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 8, 10, 12, 16, 20, 25, 32, 40, 50, 64, 80, 101,
  128, 161, 203, 256, 322, 406, 512, 645, 812, 1024, 1290, 1625, 2048, 2580,
  3250, 4096, 5060, 6501, 8192, 10321, 13003, 16384, 20642, 26007, 32768,
  41285, 52015, 65536, 82570, 104031, 131072, 165140, 208063, 262144, 330280,
  416127, 524287, 660561, 832255, 1048576, 1321122, 1664510, 2097152, 2642245,
  3329021, 4194304, 5284491, 6658042, 8388607, 10568983, 13316085, 16777216};
const int kLastIdx = (int)(sizeof(kMagicInts) / sizeof(kMagicInts[0])) - 1;

int sizeOfInt(unsigned size)
{
  unsigned num = 1;
  int bits = 0;
  while (size >= num && bits < 32) {
    bits++;
    num <<= 1;
  }
  return bits;
}

int sizeOfInts(int n, const unsigned *sizes)
{
  unsigned char bytes[32];
  unsigned tmp;
  int nbytes = 1, bits = 0, cnt;
  bytes[0] = 1;
  for (int i = 0; i < n; i++) {
    tmp = 0;
    for (cnt = 0; cnt < nbytes; cnt++) {
      tmp = bytes[cnt] * sizes[i] + tmp;
      bytes[cnt] = (unsigned char)(tmp & 0xff);
      tmp >>= 8;
    }
    while (tmp != 0) {
      bytes[cnt++] = (unsigned char)(tmp & 0xff);
      tmp >>= 8;
    }
    nbytes = cnt;
  }
  unsigned num = 1;
  nbytes--;
  while (bytes[nbytes] >= num) {
    bits++;
    num *= 2;
  }
  return bits + nbytes * 8;
}

struct BitReader
{
  const unsigned char *buf;
  size_t size, cnt;
  unsigned lastbits, lastbyte;
  bool bad;
  BitReader(const unsigned char *b, size_t n)
    : buf(b), size(n), cnt(0), lastbits(0), lastbyte(0), bad(false) {}

  unsigned nextByte()
  {
    if (cnt >= size) { bad = true; return 0; }
    return buf[cnt++];
  }

  int bits(int nbits)
  {
    const int mask = (nbits >= 32) ? -1 : (1 << nbits) - 1;
    int num = 0;
    while (nbits >= 8) {
      lastbyte = (lastbyte << 8) | nextByte();
      num |= (int)(lastbyte >> lastbits) << (nbits - 8);
      nbits -= 8;
    }
    if (nbits > 0) {
      if ((int)lastbits < nbits) {
        lastbits += 8;
        lastbyte = (lastbyte << 8) | nextByte();
      }
      lastbits -= nbits;
      num |= (int)((lastbyte >> lastbits) & ((1u << nbits) - 1));
    }
    return num & mask;
  }

  void ints(int n, int nbits, const unsigned *sizes, int *nums)
  {
    unsigned char bytes[32];
    int nbytes = 0;
    bytes[0] = bytes[1] = bytes[2] = bytes[3] = 0;
    while (nbits > 8) {
      bytes[nbytes++] = (unsigned char)bits(8);
      nbits -= 8;
    }
    if (nbits > 0) bytes[nbytes++] = (unsigned char)bits(nbits);
    for (int i = n - 1; i > 0; i--) {
      unsigned num = 0;
      for (int j = nbytes - 1; j >= 0; j--) {
        num = (num << 8) | bytes[j];
        const unsigned p = num / sizes[i];
        bytes[j] = (unsigned char)p;
        num -= p * sizes[i];
      }
      nums[i] = (int)num;
    }
    nums[0] = bytes[0] | (bytes[1] << 8) | (bytes[2] << 16) | (bytes[3] << 24);
  }
};

// The compressed coordinates of one xtc frame (natoms > 9); false if the
// stream is inconsistent.
bool decompress(const std::vector<unsigned char>& data, int natoms,
                std::vector<float>& x, float precision, const int minint[3],
                const int maxint[3], int smallidx)
{
  BitReader r(&data[0], data.size());
  unsigned sizeint[3], bitsizeint[3] = {0, 0, 0};
  int bitsize = 0;
  for (int k = 0; k < 3; k++) sizeint[k] = (unsigned)(maxint[k] - minint[k] + 1);
  if ((sizeint[0] | sizeint[1] | sizeint[2]) > 0xffffff) {
    for (int k = 0; k < 3; k++) bitsizeint[k] = sizeOfInt(sizeint[k]);
    bitsize = 0;
  } else {
    bitsize = sizeOfInts(3, sizeint);
  }
  if (smallidx < kFirstIdx || smallidx > kLastIdx) return false;
  int smaller = kMagicInts[kFirstIdx > smallidx - 1 ? kFirstIdx : smallidx - 1] / 2;
  int smallnum = kMagicInts[smallidx] / 2;
  unsigned sizesmall[3] = {(unsigned)kMagicInts[smallidx],
                           (unsigned)kMagicInts[smallidx],
                           (unsigned)kMagicInts[smallidx]};
  const float inv = 1.0f / precision;
  x.assign((size_t)natoms * 3, 0.0f);
  size_t out = 0;
  int i = 0, run = 0;
  while (i < natoms) {
    int thiscoord[3], prev[3];
    if (bitsize == 0) {
      for (int k = 0; k < 3; k++) thiscoord[k] = r.bits((int)bitsizeint[k]);
    } else {
      r.ints(3, bitsize, sizeint, thiscoord);
    }
    i++;
    for (int k = 0; k < 3; k++) {
      thiscoord[k] += minint[k];
      prev[k] = thiscoord[k];
    }
    int flag = r.bits(1), isSmaller = 0;
    if (flag == 1) {
      run = r.bits(5);
      isSmaller = run % 3;
      run -= isSmaller;
      isSmaller--;
    }
    if (run > 0) {
      if (i + run / 3 > natoms) return false;
      int cur[3];
      for (int k = 0; k < run; k += 3) {
        r.ints(3, smallidx, sizesmall, cur);
        i++;
        for (int c = 0; c < 3; c++) cur[c] += prev[c] - smallnum;
        if (k == 0) {
          // The first small atom is stored before the large one (water).
          for (int c = 0; c < 3; c++) std::swap(cur[c], prev[c]);
          for (int c = 0; c < 3; c++) x[out++] = prev[c] * inv;
        } else {
          for (int c = 0; c < 3; c++) prev[c] = cur[c];
        }
        for (int c = 0; c < 3; c++) x[out++] = cur[c] * inv;
      }
    } else {
      for (int c = 0; c < 3; c++) x[out++] = thiscoord[c] * inv;
    }
    smallidx += isSmaller;
    if (isSmaller < 0) {
      smallnum = smaller;
      smaller = smallidx > kFirstIdx ? kMagicInts[smallidx - 1] / 2 : 0;
    } else if (isSmaller > 0) {
      smaller = smallnum;
      smallnum = kMagicInts[smallidx] / 2;
    }
    if (smallidx < kFirstIdx || smallidx > kLastIdx) return false;
    sizesmall[0] = sizesmall[1] = sizesmall[2] = (unsigned)kMagicInts[smallidx];
    if (r.bad) return false;
  }
  return out == (size_t)natoms * 3;
}

}  // namespace

MdTrajectoryReader::MdTrajectoryReader() : p_file(0), p_xtc(false), p_gro(false), p_dump(false), p_frames(0)
{}

MdTrajectoryReader::~MdTrajectoryReader()
{
  if (p_file) fclose(p_file);
}

bool MdTrajectoryReader::open(const MdSource& source, std::string& error)
{
  p_source = source;
  const std::string& path = p_source.path;
  if (p_file) fclose(p_file);
  p_file = fopen(path.c_str(), "rb");
  if (!p_file) {
    error = "cannot open " + path;
    return false;
  }
  int32_t magic = 0;
  p_frames = 0;
  p_gro = p_dump = false;
  if (!readInt(p_file, magic) ||
      (magic != kMagicTrr && magic != kMagicXtc)) {
    //  .gro: a title and then a line with only the number of atoms.
    std::string line;
    int n = 0;
    char more = 0;
    rewind(p_file);
    if (!readLine(p_file, line)) line.clear();
    if (line.compare(0, 6, "ITEM: ") == 0) {
      p_xtc = false;
      p_dump = true;
      rewind(p_file);
      return true;
    }
    if (readLine(p_file, line) &&
        sscanf(line.c_str(), "%d %c", &n, &more) == 1 && n > 0) {
      p_xtc = false;
      p_gro = true;
      rewind(p_file);
      return true;
    }
    error = path + " is neither a .trr, an .xtc, a .gro file nor a LAMMPS dump";
    fclose(p_file);
    p_file = 0;
    return false;
  }
  p_xtc = magic == kMagicXtc;
  rewind(p_file);
  return true;
}

bool MdTrajectoryReader::next(MdFrame& frame, std::string& error)
{
  while (nextAny(frame, error))
    if (p_source.since <= 0 || frame.time > p_source.since - 1e-5) return true;
  return false;
}

bool MdTrajectoryReader::nextAny(MdFrame& frame, std::string& error)
{
  error.clear();
  if (!p_file) return false;
  if (p_dump) return nextDump(frame, error);
  if (p_gro) return nextGro(frame, error);
  return p_xtc ? nextXtc(frame, error) : nextTrr(frame, error);
}

namespace {

//  The columns of the coordinates by the best name the dump has for them:
//  unwrapped ones first, as they need no guess about how far an atom went.
struct DumpColumns
{
  int id = -1, x[3] = {-1, -1, -1}, v[3] = {-1, -1, -1}, image[3] = {-1, -1, -1};
  size_t count = 0;
  bool scaled = false, unwrapped = false, velocities = false;

  bool find(const std::string& header)
  {
    std::istringstream in(header.substr(11));
    std::vector<std::string> names;
    std::string w;
    while (in >> w) names.push_back(w);
    count = names.size();
    auto at = [&](const std::string& n) {
      const auto i = std::find(names.begin(), names.end(), n);
      return i == names.end() ? -1 : (int)(i - names.begin());
    };
    id = at("id");
    for (const char *kind : {"u", "su", "", "s"}) {
      for (int k = 0; k < 3; k++) x[k] = at(std::string(1, (char)('x' + k)) + kind);
      if (x[0] < 0 || x[1] < 0 || x[2] < 0) continue;
      scaled = kind[0] == 's';
      unwrapped = kind[0] == 'u' || (kind[0] == 's' && kind[1] == 'u');
      break;
    }
    for (int k = 0; k < 3; k++) {
      v[k] = at(std::string("v") + (char)('x' + k));
      image[k] = unwrapped ? -1 : at(std::string("i") + (char)('x' + k));
    }
    velocities = v[0] >= 0 && v[1] >= 0 && v[2] >= 0;
    if (image[0] < 0 || image[1] < 0 || image[2] < 0) image[0] = -1;
    else unwrapped = true;
    return id >= 0 && x[0] >= 0 && x[1] >= 0 && x[2] >= 0;
  }
};

}  // namespace

bool MdTrajectoryReader::nextDump(MdFrame& fr, std::string& error)
{
  std::string line;
  long n = -1;
  bool boxed = false, timed = false;
  double lo[3] = {0, 0, 0}, h[3][3] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
  bool periodic[3] = {true, true, true};
  while (readLine(p_file, line)) {
    if (line.compare(0, 14, "ITEM: TIMESTEP") == 0) {
      if (!readLine(p_file, line)) return false;
      fr.step = atol(line.c_str());
      if (!timed) fr.time = fr.step * p_source.step;
    } else if (line == "ITEM: TIME") {
      if (!readLine(p_file, line)) return false;
      fr.time = atof(line.c_str()) * p_source.time;
      timed = true;
    } else if (line == "ITEM: UNITS") {
      if (!readLine(p_file, line)) return false;
    } else if (line.compare(0, 21, "ITEM: NUMBER OF ATOMS") == 0) {
      if (!readLine(p_file, line)) return false;
      n = atol(line.c_str());
    } else if (line.compare(0, 16, "ITEM: BOX BOUNDS") == 0) {
      if (line.find("abc") != std::string::npos) {
        error = p_source.path + ": general triclinic boxes are not read (dump_modify triclinic/general no)";
        return false;
      }
      const bool tilted = line.find("xy xz yz") != std::string::npos;
      std::istringstream words(line.substr(16));
      std::vector<std::string> flags;
      std::string w;
      while (words >> w) flags.push_back(w);
      double hi[3], tilt[3] = {0, 0, 0};
      for (int k = 0; k < 3; k++) {
        if (!readLine(p_file, line)) return false;
        if (sscanf(line.c_str(), "%lf %lf %lf", lo + k, hi + k, tilt + k) < (tilted ? 3 : 2)) {
          if (!feof(p_file)) error = "damaged box in " + p_source.path;
          return false;
        }
        if (flags.size() >= 3) periodic[k] = flags[flags.size() - 3 + k] == "pp";
      }
      const double xy = tilted ? tilt[0] : 0, xz = tilted ? tilt[1] : 0, yz = tilted ? tilt[2] : 0;
      //  The bounds of a tilted box are those of the box around it.
      lo[0] -= std::min({0.0, xy, xz, xy + xz});
      hi[0] -= std::max({0.0, xy, xz, xy + xz});
      lo[1] -= std::min(0.0, yz);
      hi[1] -= std::max(0.0, yz);
      const double b[3][3] = {{hi[0] - lo[0], 0, 0}, {xy, hi[1] - lo[1], 0}, {xz, yz, hi[2] - lo[2]}};
      memcpy(h, b, sizeof h);
      boxed = true;
    } else if (line.compare(0, 11, "ITEM: ATOMS") == 0) {
      break;
    } else if (line.compare(0, 6, "ITEM: ") != 0 && !line.empty()) {
      error = "damaged frame header in " + p_source.path;
      return false;
    }
  }
  if (feof(p_file)) return false;
  DumpColumns c;
  if (n < 1 || !boxed || !c.find(line)) {
    error = p_source.path + " lacks atoms, a box, or the columns id and x y z (or xu, xs, xsu ...)";
    return false;
  }
  std::vector<long> id(n);
  std::vector<double> x(3 * (size_t)n), v(c.velocities ? 3 * (size_t)n : 0);
  std::vector<double> f(c.count);
  for (long i = 0; i < n; i++) {
    if (!readLine(p_file, line)) return false;
    const char *s = line.c_str();
    size_t got = 0;
    for (; got < c.count; got++) {
      while (*s == ' ' || *s == '\t') s++;
      if (!*s) break;
      char *end = 0;
      f[got] = strtod(s, &end);
      while (*end && *end != ' ' && *end != '\t') end++;  // a name, such as an element
      s = end;
    }
    //  A stopped run can end inside a row, whose last number is then cut.
    if (feof(p_file)) return false;
    if (got < c.count) {
      if (getc(p_file) != EOF) error = "damaged atom row in " + p_source.path;
      return false;
    }
    id[i] = (long)f[c.id];
    double r[3];
    for (int k = 0; k < 3; k++) r[k] = f[c.x[k]];
    if (c.scaled) {
      const double q[3] = {r[0], r[1], r[2]};
      for (int k = 0; k < 3; k++) r[k] = lo[k] + q[0] * h[0][k] + q[1] * h[1][k] + q[2] * h[2][k];
    }
    if (c.image[0] >= 0)
      for (int m = 0; m < 3; m++)
        for (int k = 0; k < 3; k++) r[k] += f[c.image[m]] * h[m][k];
    for (int k = 0; k < 3; k++) {
      x[3 * i + k] = r[k] * p_source.length;
      if (c.velocities) v[3 * i + k] = f[c.v[k]] * p_source.velocity;
    }
  }
  std::vector<int> place(n);
  for (long i = 0; i < n; i++) place[i] = (int)i;
  std::sort(place.begin(), place.end(), [&](int a, int b) { return id[a] < id[b]; });
  if (!p_source.order.empty()) {
    if (p_source.order.size() != (size_t)n) {
      error = "the description has a different number of atoms than " + p_source.path;
      return false;
    }
    std::vector<int> by(n);
    for (long i = 0; i < n; i++) by[i] = place[p_source.order[i]];
    place.swap(by);
  }
  fr.natoms = (int)n;
  fr.unwrapped = c.unwrapped;
  fr.x.resize(x.size());
  fr.v.resize(v.size());
  for (long i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) {
      fr.x[3 * i + k] = (float)x[3 * place[i] + k];
      if (c.velocities) fr.v[3 * i + k] = (float)v[3 * place[i] + k];
    }
  //  No edge along an open direction: nothing repeats there.
  for (int m = 0; m < 3; m++) {
    fr.origin[m] = lo[m] * p_source.length;
    for (int k = 0; k < 3; k++) fr.box[m][k] = periodic[m] ? (float)(h[m][k] * p_source.length) : 0.f;
  }
  p_frames++;
  return true;
}

//  A run that was stopped can end inside a frame: that is the end of the file.
bool MdTrajectoryReader::nextGro(MdFrame& fr, std::string& error)
{
  std::string line;
  if (!readLine(p_file, line)) return false;
  const size_t t = line.rfind("t=");
  fr.time = t == std::string::npos ? (double)p_frames : atof(line.c_str() + t + 2);
  if (!readLine(p_file, line)) return false;
  const int n = atoi(line.c_str());
  if (n < 1) {
    if (!feof(p_file)) error = "damaged .gro frame header";
    return false;
  }
  fr.natoms = n;
  fr.step = p_frames;
  fr.x.assign(3 * (size_t)n, 0.f);
  fr.v.assign(3 * (size_t)n, 0.f);
  fr.image.assign(3 * (size_t)n, 0);
  bool velocities = true, images = true;
  for (int i = 0; i < n; i++) {
    if (!readLine(p_file, line)) return false;
    //  The columns are as wide as the number of decimals makes them.
    const size_t dot = line.find('.', 20);
    const size_t dot2 = dot == std::string::npos ? dot : line.find('.', dot + 1);
    if (dot2 == std::string::npos || line.size() < 20 + 3 * (dot2 - dot)) {
      if (!feof(p_file)) error = "damaged .gro frame";
      return false;
    }
    const size_t w = dot2 - dot;
    velocities = velocities && line.size() >= 20 + 6 * w;
    for (int k = 0; k < (velocities ? 6 : 3); k++)
      (k < 3 ? fr.x[3 * i + k] : fr.v[3 * i + k - 3]) =
          (float)atof(line.substr(20 + k * w, w).c_str());
    //  ecce-md adds the box lengths each atom has crossed after the velocities.
    int *m = &fr.image[3 * i];
    images = images && velocities && line.size() > 20 + 6 * w &&
             sscanf(line.c_str() + 20 + 6 * w, "%d %d %d", m, m + 1, m + 2) == 3;
  }
  if (!velocities) fr.v.clear();
  if (!images) fr.image.clear();
  double b[9] = {0, 0, 0, 0, 0, 0, 0, 0, 0};
  if (!readLine(p_file, line)) return false;
  if (feof(p_file)) return false;  // no line end: the box may be cut
  if (sscanf(line.c_str(), "%lf %lf %lf %lf %lf %lf %lf %lf %lf", b, b + 1, b + 2, b + 3,
             b + 4, b + 5, b + 6, b + 7, b + 8) < 3) {
    error = "damaged .gro box";
    return false;
  }
  //  v1x v2y v3z v1y v1z v2x v2z v3x v3y
  const float box[3][3] = {{(float)b[0], (float)b[3], (float)b[4]},
                           {(float)b[5], (float)b[1], (float)b[6]},
                           {(float)b[7], (float)b[8], (float)b[2]}};
  memcpy(fr.box, box, sizeof box);
  p_frames++;
  return true;
}

namespace {
std::string& cutNote() { static std::string n; return n; }
}  // namespace

const std::string& trajectoryCutNote() { return cutNote(); }
void clearTrajectoryCutNote() { cutNote().clear(); }

//  A file cut inside a frame (run killed, disk full) is the end of the data
//  once a whole frame has been read; a cut in the first frame stays an error.
//  Every pass over the file gives the same note, so it is kept once.
bool MdTrajectoryReader::cutEnd(std::string& error, const char *what)
{
  if (p_frames > 0) {
    error.clear();
    cutNote() = "The trajectory ends inside a frame; the " + std::to_string(p_frames) +
                " whole frames before it are used.";
  } else {
    error = what;
  }
  return false;
}

//  The magic number of the next frame: false at a clean end, or at a cut
//  inside it (cut set), which is not an error once there are whole frames.
bool MdTrajectoryReader::nextMagic(int32_t& magic, std::string& error, bool& cut)
{
  cut = false;
  const long at = ftell(p_file);
  if (readInt(p_file, magic)) return true;
  if (ftell(p_file) != at) { cut = true; cutEnd(error, "truncated frame header"); }
  return false;
}

bool MdTrajectoryReader::nextTrr(MdFrame& fr, std::string& error)
{
  int32_t magic;
  bool cut;
  if (!nextMagic(magic, error, cut)) return false;
  if (magic != kMagicTrr) { error = "damaged .trr frame header"; return false; }
  int32_t slen, n;
  if (!readInt(p_file, slen) || !readInt(p_file, n)) return cutEnd(error, "truncated .trr header");
  if (n < 0 || n > 64) {
    error = "damaged .trr frame header";
    return false;
  }
  fseek(p_file, (n + 3) / 4 * 4, SEEK_CUR);
  int32_t h[13];  // ir e box vir pres top sym x v f natoms step nre
  for (int i = 0; i < 13; i++)
    if (!readInt(p_file, h[i])) return cutEnd(error, "truncated .trr header");
  const int boxSize = h[2], xSize = h[7], vSize = h[8], fSize = h[9];
  fr.natoms = h[10];
  fr.step = h[11];
  int rs = 4;
  if (boxSize) rs = boxSize / 9;
  else if (fr.natoms && xSize) rs = xSize / (3 * fr.natoms);
  else if (fr.natoms && vSize) rs = vSize / (3 * fr.natoms);
  else if (fr.natoms && fSize) rs = fSize / (3 * fr.natoms);
  if (rs != 4 && rs != 8) { error = "unknown .trr precision"; return false; }
  const bool dbl = rs == 8;
  double t, lambda;
  if (!readReal(p_file, dbl, t) || !readReal(p_file, dbl, lambda)) return cutEnd(error, "truncated .trr header");
  fr.time = t;
  std::vector<float> tmp;
  for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) fr.box[i][j] = 0;
  if (boxSize) {
    if (!readReals(p_file, dbl, 9, tmp)) return cutEnd(error, "truncated .trr frame");
    for (int i = 0; i < 9; i++) fr.box[i / 3][i % 3] = tmp[i];
  }
  fseek(p_file, h[3] + h[4] + h[5] + h[6], SEEK_CUR);  // virial, pressure, top, sym
  fr.x.clear(); fr.v.clear();
  const size_t n3 = (size_t)fr.natoms * 3;
  if (xSize && !readReals(p_file, dbl, n3, fr.x)) return cutEnd(error, "truncated .trr frame");
  if (vSize && !readReals(p_file, dbl, n3, fr.v)) return cutEnd(error, "truncated .trr frame");
  if (fSize) {
    //  fseek goes past the end without complaint: read the last byte of the forces.
    if (fseek(p_file, fSize - 1, SEEK_CUR) || fgetc(p_file) == EOF)
      return cutEnd(error, "truncated .trr frame");
  }
  p_frames++;
  return true;
}

bool MdTrajectoryReader::nextXtc(MdFrame& fr, std::string& error)
{
  int32_t magic, natoms, step;
  bool cut;
  if (!nextMagic(magic, error, cut)) return false;
  if (magic != kMagicXtc) { error = "damaged .xtc frame header"; return false; }
  double t;
  std::vector<float> box;
  if (!readInt(p_file, natoms) || !readInt(p_file, step) ||
      !readReal(p_file, false, t) || !readReals(p_file, false, 9, box))
    return cutEnd(error, "truncated .xtc frame header");
  if (natoms < 1) { error = "damaged .xtc frame header"; return false; }
  fr.natoms = natoms;
  fr.step = step;
  fr.time = t;
  for (int i = 0; i < 9; i++) fr.box[i / 3][i % 3] = box[i];
  fr.v.clear();
  int32_t n2;
  if (!readInt(p_file, n2)) return cutEnd(error, "truncated .xtc frame");
  if (n2 != natoms) { error = "damaged .xtc frame"; return false; }
  if (natoms <= 9) {
    if (!readReals(p_file, false, (size_t)natoms * 3, fr.x)) return cutEnd(error, "truncated .xtc frame");
    p_frames++;
    return true;
  }
  double prec;
  int32_t minint[3], maxint[3], smallidx, nbytes;
  if (!readReal(p_file, false, prec)) return cutEnd(error, "truncated .xtc frame");
  for (int k = 0; k < 3; k++) if (!readInt(p_file, minint[k])) return cutEnd(error, "truncated .xtc frame");
  for (int k = 0; k < 3; k++) if (!readInt(p_file, maxint[k])) return cutEnd(error, "truncated .xtc frame");
  if (!readInt(p_file, smallidx) || !readInt(p_file, nbytes)) return cutEnd(error, "truncated .xtc frame");
  if (nbytes < 0) { error = "damaged .xtc frame"; return false; }
  std::vector<unsigned char> data((size_t)nbytes + 8, 0);
  if (nbytes && fread(&data[0], 1, nbytes, p_file) != (size_t)nbytes) return cutEnd(error, "truncated .xtc frame");
  unsigned char pad[4];
  const size_t padding = (4 - nbytes % 4) % 4;
  if (padding && fread(pad, 1, padding, p_file) != padding) return cutEnd(error, "truncated .xtc frame");
  data.resize(nbytes);
  if (!decompress(data, natoms, fr.x, (float)prec, minint, maxint, smallidx)) {
    error = "damaged .xtc coordinates";
    return false;
  }
  p_frames++;
  return true;
}
