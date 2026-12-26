#include "torchfile.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include "util/Filesystem.H"
#include <fstream>
#include <map>
#include <stdexcept>

namespace eccml {
namespace {

[[noreturn]] void bad(const std::string& why) {
  throw Damaged(why);
}

// Far above every published model (the largest have some 100 MB), and low
// enough that a damaged file cannot fill the memory.
constexpr uint64_t kMaxBytes = uint64_t(1) << 30;   // of the file, and unpacked
constexpr uint64_t kMaxPickle = uint64_t(1) << 24;
constexpr uint64_t kMaxNumbers = uint64_t(1) << 27; // in all tensors together
constexpr uint64_t kMaxNodes = 2000000;             // objects, and references copied
constexpr uint64_t kMaxEntries = 65535;

// The checksum of zip, eight bytes at a time.
uint32_t crc32(const char* p, uint64_t n) {
  static const auto table = [] {
    std::array<std::array<uint32_t, 256>, 8> t{};
    for (uint32_t k = 0; k < 256; ++k) {
      uint32_t c = k;
      for (int b = 0; b < 8; ++b) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1;
      t[0][k] = c;
    }
    for (size_t s = 1; s < 8; ++s) for (size_t k = 0; k < 256; ++k) t[s][k] = (t[s - 1][k] >> 8) ^ t[0][t[s - 1][k] & 255];
    return t;
  }();
  const auto* q = reinterpret_cast<const unsigned char*>(p);
  uint32_t c = 0xffffffffu;
  for (; n >= 8; n -= 8, q += 8) {
    c ^= uint32_t(q[0]) | uint32_t(q[1]) << 8 | uint32_t(q[2]) << 16 | uint32_t(q[3]) << 24;
    c = table[7][c & 255] ^ table[6][(c >> 8) & 255] ^ table[5][(c >> 16) & 255] ^ table[4][c >> 24] ^
        table[3][q[4]] ^ table[2][q[5]] ^ table[1][q[6]] ^ table[0][q[7]];
  }
  for (; n > 0; --n) c = (c >> 8) ^ table[0][(c ^ *q++) & 255];
  return ~c;
}

struct Entry { uint64_t offset, size; };

template <class T> T le(const std::string& b, uint64_t at) {
  if (at + sizeof(T) > b.size() || at + sizeof(T) < at) bad("it ends too early.");
  uint64_t v = 0;
  for (size_t k = 0; k < sizeof(T); ++k)
    v |= static_cast<uint64_t>(static_cast<unsigned char>(b[at + k])) << (8 * k);
  return static_cast<T>(v);
}

// DEFLATE (RFC 1951). PyTorch stores its files plain; a model somebody packed
// again, and the small models of the tests, are compressed.
class Inflate {
 public:
  Inflate(const std::string& b, uint64_t at, uint64_t end, uint64_t size) : b_(b), at_(at), end_(end), size_(size) {}
  std::string run() {
    out_.reserve(size_t(std::min<uint64_t>(size_, uint64_t(1) << 30)));
    for (bool last = false; !last;) {
      last = bits(1);
      switch (bits(2)) {
        case 0: stored(); break;
        case 1: {
          std::vector<int> l(288, 8);
          for (size_t k = 144; k < 280; ++k) l[k] = k < 256 ? 9 : 7;
          codes(Table(l, 0, 288), Table(std::vector<int>(30, 5), 0, 30));
          break;
        }
        case 2: dynamic(); break;
        default: damaged();
      }
    }
    if (out_.size() != size_) damaged();
    return std::move(out_);
  }

 private:
  struct Table {
    int count[16] = {};
    std::vector<int> symbol;
    Table(const std::vector<int>& len, size_t from, size_t n) : symbol(n) {
      for (size_t k = 0; k < n; ++k) ++count[len[from + k]];
      count[0] = 0;
      int at[16] = {};
      for (int k = 1; k < 15; ++k) at[k + 1] = at[k] + count[k];
      for (size_t k = 0; k < n; ++k) if (const int l = len[from + k]) symbol[size_t(at[l]++)] = int(k);
    }
  };
  [[noreturn]] static void damaged() { bad("its compressed data are damaged."); }
  int bits(int n) {
    while (have_ < n) {
      if (at_ >= end_) damaged();
      hold_ |= uint32_t(static_cast<unsigned char>(b_[at_++])) << have_;
      have_ += 8;
    }
    const int v = int(hold_ & ((1u << n) - 1));
    hold_ >>= n;
    have_ -= n;
    return v;
  }
  int symbol(const Table& t) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; ++l) {
      code |= bits(1);
      if (code - t.count[l] < first) return t.symbol[size_t(index + code - first)];
      index += t.count[l];
      first = (first + t.count[l]) << 1;
      code <<= 1;
    }
    damaged();
  }
  void put(char c) { if (out_.size() >= size_) damaged(); out_.push_back(c); }
  void stored() {
    hold_ = 0;
    have_ = 0;
    const int n = bits(16), inv = bits(16);
    if ((n ^ inv) != 0xffff || end_ - at_ < uint64_t(n)) damaged();
    for (int k = 0; k < n; ++k) put(b_[at_++]);
  }
  void dynamic() {
    const int nl = bits(5) + 257, nd = bits(5) + 1, nc = bits(4) + 4;
    static const int order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    std::vector<int> c(19, 0), len;
    for (int k = 0; k < nc; ++k) c[size_t(order[k])] = bits(3);
    const Table t(c, 0, 19);
    while (int(len.size()) < nl + nd) {
      const int s = symbol(t);
      if (s < 16) { len.push_back(s); continue; }
      if (s == 16 && len.empty()) damaged();
      const int v = s == 16 ? len.back() : 0, n = s == 16 ? 3 + bits(2) : s == 17 ? 3 + bits(3) : 11 + bits(7);
      len.insert(len.end(), size_t(n), v);
    }
    if (int(len.size()) != nl + nd) damaged();
    codes(Table(len, 0, size_t(nl)), Table(len, size_t(nl), size_t(nd)));
  }
  void codes(const Table& lit, const Table& dist) {
    static const int lb[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const int le[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    for (;;) {
      int s = symbol(lit);
      if (s < 256) { put(char(s)); continue; }
      if (s == 256) return;
      if ((s -= 257) >= 29) damaged();
      const int n = lb[s] + bits(le[s]), d = symbol(dist);
      if (d >= 30) damaged();
      const int e = d < 4 ? 0 : d / 2 - 1;
      const size_t back = size_t((d < 4 ? d : (2 + d % 2) << e) + 1 + bits(e));
      if (back > out_.size()) damaged();
      for (int k = 0; k < n; ++k) put(out_[out_.size() - back]);
    }
  }
  const std::string& b_;
  uint64_t at_, end_, size_;
  uint32_t hold_ = 0;
  int have_ = 0;
  std::string out_;
};

// Compressed entries are unpacked behind the end of b.
std::map<std::string, Entry> zipEntries(std::string& b) {
  if (b.size() < 22) bad("it is too short.");
  uint64_t end = std::string::npos;
  for (uint64_t p = b.size() - 22 + 1; p-- > 0 && b.size() - p < 70000;)
    if (le<uint32_t>(b, p) == 0x06054b50) { end = p; break; }
  if (end == std::string::npos) bad("it is not a PyTorch file (no zip directory).");
  uint64_t n = le<uint16_t>(b, end + 10), at = le<uint32_t>(b, end + 16);
  // PyTorch writes zip64 records for every archive.
  if (end >= 20 && le<uint32_t>(b, end - 20) == 0x07064b50) {
    const uint64_t z = le<uint64_t>(b, end - 20 + 8);
    if (le<uint32_t>(b, z) == 0x06064b50) { n = le<uint64_t>(b, z + 32); at = le<uint64_t>(b, z + 48); }
  }
  if (n > kMaxEntries) bad("its zip directory is damaged.");
  struct Part { uint64_t begin, end, size; uint32_t crc; bool packed; std::string name; };
  std::vector<Part> parts;
  uint64_t total = 0;
  for (uint64_t k = 0; k < n; ++k) {
    if (le<uint32_t>(b, at) != 0x02014b50) bad("its zip directory is damaged.");
    const uint16_t method = le<uint16_t>(b, at + 10);
    uint64_t size = le<uint32_t>(b, at + 24), packed = le<uint32_t>(b, at + 20), local = le<uint32_t>(b, at + 42);
    const uint16_t nl = le<uint16_t>(b, at + 28), xl = le<uint16_t>(b, at + 30), cl = le<uint16_t>(b, at + 32);
    if (at + 46 + nl + xl > b.size()) bad("it ends too early.");
    const std::string name = b.substr(at + 46, nl);
    const uint32_t usize32 = le<uint32_t>(b, at + 24), csize32 = le<uint32_t>(b, at + 20), off32 = le<uint32_t>(b, at + 42);
    for (uint64_t x = at + 46 + nl, e = x + xl; x + 4 <= e;) {
      const uint16_t id = le<uint16_t>(b, x), len = le<uint16_t>(b, x + 2);
      if (id == 1) {
        uint64_t q = x + 4;
        if (usize32 == 0xffffffffu) { size = le<uint64_t>(b, q); q += 8; }
        if (csize32 == 0xffffffffu) { packed = le<uint64_t>(b, q); q += 8; }
        if (off32 == 0xffffffffu) local = le<uint64_t>(b, q);
      }
      x += 4 + len;
    }
    if (method != 0 && method != 8) bad("it is compressed in a way ECCE does not know.");
    if (le<uint32_t>(b, local) != 0x04034b50) bad("its zip directory is damaged.");
    const uint64_t start = local + 30 + le<uint16_t>(b, local + 26) + le<uint16_t>(b, local + 28);
    if (method == 0) packed = size;
    if (start > b.size() || packed > b.size() - start) bad("it ends too early.");
    if (size > kMaxBytes || (total += size) > kMaxBytes) bad("its contents are larger than any model.");
    parts.push_back({local, start + packed, size, le<uint32_t>(b, at + 16), method == 8, name});
    at += 46 + nl + xl + cl;
  }
  // Everything is known to be apart and of bearable size before it is unpacked.
  std::sort(parts.begin(), parts.end(), [](const Part& x, const Part& y) { return x.begin < y.begin; });
  for (size_t k = 1; k < parts.size(); ++k)
    if (parts[k].begin < parts[k - 1].end) bad("two of its parts overlap.");
  std::map<std::string, Entry> out;
  for (const Part& p : parts) {
    Entry e{p.begin + 30 + le<uint16_t>(b, p.begin + 26) + le<uint16_t>(b, p.begin + 28), p.size};
    if (p.packed) {
      const std::string plain = Inflate(b, e.offset, p.end, p.size).run();
      e.offset = b.size();
      b += plain;
    }
    if (crc32(b.data() + e.offset, e.size) != p.crc) bad("the checksum of its part " + p.name + " is wrong.");
    if (!out.emplace(p.name, e).second) bad("two of its parts have the same name.");
  }
  return out;
}

Ref make(Node::Kind k) { auto r = std::make_shared<Node>(); r->kind = k; return r; }

class Unpickler {
 public:
  Unpickler(const std::string& file, const std::map<std::string, Entry>& zip, std::string root)
      : b_(file), zip_(zip), root_(std::move(root)) {
    const Entry e = zip_.at(root_ + "data.pkl");
    if (e.size > kMaxPickle) bad("its contents are larger than any model.");
    p_ = e.offset; end_ = e.offset + e.size;
  }

  Ref run() {
    for (;;) {
      spend(1);
      const unsigned char op = u<uint8_t>();
      switch (op) {
        case 0x80: u<uint8_t>(); break;                                  // PROTO
        case '.': return pop();
        case '(': st_.push_back(make(Node::Mark)); break;
        case '0': pop(); break;
        case '2': st_.push_back(top()); break;
        case 'N': st_.push_back(make(Node::None)); break;
        case 0x88: case 0x89: { auto r = make(Node::Bool); r->i = op == 0x88; st_.push_back(r); break; }
        case 'K': integer(u<uint8_t>()); break;
        case 'M': integer(u<uint16_t>()); break;
        case 'J': integer(u<int32_t>()); break;
        case 0x8a: {                                                     // LONG1
          const int n = u<uint8_t>();
          if (n > 8) { p_ += n; integer(0); break; }  // a hash or seed, not a size
          uint64_t v = 0;
          for (int k = 0; k < n; ++k) v |= static_cast<uint64_t>(u<uint8_t>()) << (8 * k);
          if (n > 0 && n < 8 && (v >> (8 * n - 1)) & 1) v |= ~uint64_t(0) << (8 * n);
          integer(static_cast<int64_t>(v));
          break;
        }
        case 'G': {                                                      // big-endian double
          uint64_t v = 0;
          for (int k = 0; k < 8; ++k) v = v << 8 | u<uint8_t>();
          auto r = make(Node::Float);
          std::memcpy(&r->f, &v, 8);
          st_.push_back(r);
          break;
        }
        case 'X': case 'T': case 'B': text(u<uint32_t>()); break;
        case 'U': case 'C': case 0x8c: text(u<uint8_t>()); break;
        case ')': st_.push_back(make(Node::Tuple)); break;
        case ']': st_.push_back(make(Node::List)); break;
        case '}': st_.push_back(make(Node::Dict)); break;
        case 0x8f: st_.push_back(make(Node::List)); break;               // EMPTY_SET
        case 't': case 'l': { auto v = popMark(); auto r = make(op == 't' ? Node::Tuple : Node::List); r->items = std::move(v); st_.push_back(r); break; }
        case 0x85: case 0x86: case 0x87: {
          auto r = make(Node::Tuple); r->items.resize(op - 0x84);
          for (size_t k = r->items.size(); k-- > 0;) r->items[k] = pop();
          st_.push_back(r);
          break;
        }
        case 'a': { Ref v = pop(); top()->items.push_back(v); break; }
        case 'e': case 0x90: { auto v = popMark(); auto& d = top()->items; d.insert(d.end(), v.begin(), v.end()); break; }
        case 's': { Ref v = pop(), k = pop(); top()->dict.emplace_back(k, v); break; }
        case 'u': { auto v = popMark(); for (size_t k = 0; k + 1 < v.size(); k += 2) top()->dict.emplace_back(v[k], v[k + 1]); break; }
        case 'c': { auto r = make(Node::Global); const std::string m = line(); r->s = name(m, line()); st_.push_back(r); break; }
        case 0x93: { Ref n = pop(), m = pop(); auto r = make(Node::Global); r->s = name(m->s, n->s); st_.push_back(r); break; }
        case 'R': case 0x81: { Ref a = pop(), f = pop(); st_.push_back(build(f, a)); break; }
        case 'b': { Ref s = pop(); top()->state = s; break; }
        case 'Q': st_.push_back(pop()); break;  // the storage tuple itself
        case 'q': memo_[u<uint8_t>()] = top(); break;
        case 'r': memo_[u<uint32_t>()] = top(); break;
        case 0x94: { const uint32_t n = static_cast<uint32_t>(memo_.size()); memo_[n] = top(); break; }
        case 'h': st_.push_back(recall(u<uint8_t>())); break;
        case 'j': st_.push_back(recall(u<uint32_t>())); break;
        case 0x95: u<uint64_t>(); break;                                 // FRAME
        default: bad("unknown pickle instruction " + std::to_string(op) + ".");
      }
    }
  }

 private:
  // Short instructions can copy long lists and tensors again and again.
  void spend(uint64_t n) { if ((spent_ += n) > kMaxNodes) bad("its contents are larger than any model."); }
  static std::string name(const std::string& module, const std::string& n) {
    if (module.size() + n.size() > 1000) bad("its pickle is damaged.");
    return module + "." + n;
  }
  template <class T> T u() {
    if (p_ + sizeof(T) > end_) bad("it ends too early.");
    const T v = le<T>(b_, p_); p_ += sizeof(T); return v;
  }
  Ref& top() { if (st_.empty()) bad("its pickle is damaged."); return st_.back(); }
  Ref pop() { Ref r = top(); st_.pop_back(); return r; }
  std::vector<Ref> popMark() {
    size_t k = st_.size();
    while (k > 0 && st_[k - 1]->kind != Node::Mark) --k;
    if (k == 0) bad("its pickle is damaged.");
    std::vector<Ref> v(st_.begin() + static_cast<std::ptrdiff_t>(k), st_.end());
    st_.resize(k - 1);
    return v;
  }
  Ref recall(uint32_t k) { auto it = memo_.find(k); if (it == memo_.end()) bad("its pickle is damaged."); return it->second; }
  void integer(int64_t v) { auto r = make(Node::Int); r->i = v; st_.push_back(r); }
  void text(uint64_t n) {
    if (n > end_ - p_) bad("it ends too early.");
    auto r = make(Node::Str); r->s = b_.substr(p_, n); p_ += n; st_.push_back(r);
  }
  std::string line() {
    std::string s;
    for (char c; (c = static_cast<char>(u<uint8_t>())) != '\n';) s += c;
    return s;
  }

  Ref build(const Ref& f, const Ref& a) {
    if (f->s == "torch._utils._rebuild_tensor_v2") return tensor(a);
    // A Parameter (or a subclass of it) is its tensor.
    if (f->s.rfind("torch._utils._rebuild_parameter", 0) == 0 && !a->items.empty()) return a->items[0];
    if (f->s == "collections.OrderedDict") return make(Node::Dict);
    auto r = make(Node::Object);
    spend(a->items.size());
    r->s = name("", f->s).substr(1); r->items = a->items;
    return r;
  }

  Ref tensor(const Ref& a) {
    if (a->items.size() < 4 || a->items[0]->items.size() < 5) bad("a tensor has an unknown form.");
    const auto& st = a->items[0]->items;
    if (st[1]->s.size() + st[2]->s.size() > 1000 || a->items[2]->items.size() > 16) bad("a tensor has an unknown form.");
    const std::string type = st[1]->s, key = st[2]->s;
    auto it = zip_.find(root_ + "data/" + key);
    if (it == zip_.end()) bad("tensor " + key + " is missing.");
    int width = 0; char what = 'f';
    if (type == "torch.DoubleStorage") width = 8;
    else if (type == "torch.FloatStorage") width = 4;
    else if (type == "torch.LongStorage") { width = 8; what = 'i'; }
    else if (type == "torch.IntStorage") { width = 4; what = 'i'; }
    else if (type == "torch.BoolStorage") { width = 1; what = 'i'; }
    else bad("number type " + type + " is not known.");
    auto r = make(Node::TensorK);
    int64_t n = 1;
    std::vector<int64_t> stride;
    for (auto& x : a->items[2]->items) { r->t.shape.push_back(x->i); if (x->i < 0 || x->i > (int64_t(1) << 40) || (x->i > 0 && n > (int64_t(1) << 40) / x->i)) bad("a tensor has an impossible size."); n *= x->i; }
    for (auto& x : a->items[3]->items) stride.push_back(x->i);
    if (stride.size() != r->t.shape.size()) bad("a tensor has an unknown form.");
    if (n > static_cast<int64_t>(it->second.size)) bad("tensor " + key + " is too short.");
    if ((numbers_ += uint64_t(n)) > kMaxNumbers) bad("its contents are larger than any model.");
    std::vector<int64_t> ix(stride.size(), 0);
    const int64_t have = static_cast<int64_t>(it->second.size) / width;
    int64_t at = a->items[1]->i;
    if (n > 0) {
      bool ok = at >= 0 && at < have;
      int64_t left = ok ? have - 1 - at : 0;  // elements behind the first one
      for (size_t d = 0; ok && d < stride.size(); ++d) {
        const int64_t steps = r->t.shape[d] - 1;
        if (steps == 0) { stride[d] = 0; continue; }
        ok = stride[d] >= 0 && stride[d] <= left / steps;
        if (ok) left -= stride[d] * steps;
      }
      if (!ok) bad("tensor " + key + " is too short.");
    }
    r->t.data.resize(static_cast<size_t>(n));
    for (int64_t k = 0; k < n; ++k) {
      const uint64_t q = it->second.offset + static_cast<uint64_t>(at) * width;
      double v;
      if (what == 'f' && width == 8) { const uint64_t w = le<uint64_t>(b_, q); std::memcpy(&v, &w, 8); }
      else if (what == 'f') { const uint32_t w = le<uint32_t>(b_, q); float g; std::memcpy(&g, &w, 4); v = g; }
      else if (width == 8) v = static_cast<double>(le<int64_t>(b_, q));
      else if (width == 4) v = static_cast<double>(le<int32_t>(b_, q));
      else v = le<uint8_t>(b_, q);
      r->t.data[static_cast<size_t>(k)] = v;
      for (size_t d = ix.size(); d-- > 0;) {
        at += stride[d];
        if (++ix[d] < r->t.shape[d]) break;
        at -= stride[d] * r->t.shape[d]; ix[d] = 0;
      }
    }
    return r;
  }

  const std::string& b_;
  const std::map<std::string, Entry>& zip_;
  std::string root_;
  uint64_t p_ = 0, end_ = 0, spent_ = 0, numbers_ = 0;
  std::vector<Ref> st_;
  std::map<uint32_t, Ref> memo_;
};

const std::vector<std::pair<Ref, Ref>>* stateDict(const Node& n) {
  Ref s = n.state;
  if (s && s->kind == Node::Tuple && !s->items.empty()) s = s->items[0];
  return s && s->kind == Node::Dict ? &s->dict : nullptr;
}

}  // namespace

Node::~Node() {
  std::vector<Ref> todo;
  const auto take = [&](Node& n) {
    for (Ref& r : n.items) if (r) todo.push_back(std::move(r));
    for (auto& r : n.dict) { if (r.first) todo.push_back(std::move(r.first)); if (r.second) todo.push_back(std::move(r.second)); }
    if (n.state) todo.push_back(std::move(n.state));
    n.items.clear();
    n.dict.clear();
  };
  take(*this);
  while (!todo.empty()) {
    const Ref r = std::move(todo.back());
    todo.pop_back();
    if (r.use_count() == 1) take(*r);
  }
}

int Node::integer(int lo, int hi) const {
  const double v = number();
  if (!(v >= lo && v <= hi) || v != std::floor(v)) bad("a size in it is impossible.");
  return static_cast<int>(v);
}

double Node::number() const {
  if (kind == Float) return f;
  if (kind == Int || kind == Bool) return static_cast<double>(i);
  if (kind == TensorK && t.size() == 1) return t.data[0];
  bad("it has something else where a number belongs.");
}

const std::vector<Ref>& Node::fields() const {
  if (kind == Object && items.size() == 1 && items[0]->kind == Tuple) return items[0]->items;
  return items;
}

Ref Node::get(const std::string& key) const {
  // A key set twice keeps its last value, as in Python.
  for (size_t k = dict.size(); k-- > 0;)
    if (dict[k].first->kind == Str && dict[k].first->s == key) return dict[k].second;
  return nullptr;
}

Ref Node::attr(const std::string& name) const {
  const auto* d = stateDict(*this);
  if (!d) return nullptr;
  for (size_t k = d->size(); k-- > 0;)
    if ((*d)[k].first->s == name) return (*d)[k].second;
  return nullptr;
}

Ref Node::child(const std::string& path) const {
  const size_t dot = path.find('.');
  const Ref m = attr("_modules");
  const Ref c = m ? m->get(path.substr(0, dot)) : nullptr;
  if (!c || c->kind == None) return nullptr;
  return dot == std::string::npos ? c : c->child(path.substr(dot + 1));
}

const Tensor* Node::tensor(const std::string& path) const {
  const size_t dot = path.rfind('.');
  if (dot != std::string::npos) {
    const Ref c = child(path.substr(0, dot));
    return c ? c->tensor(path.substr(dot + 1)) : nullptr;
  }
  for (const char* where : {"_parameters", "_buffers"})
    if (const Ref d = attr(where))
      if (const Ref t = d->get(path))
        if (t->kind == TensorK) return &t->t;
  return nullptr;
}

int Node::children() const {
  const Ref m = attr("_modules");
  return m ? static_cast<int>(m->dict.size()) : 0;
}

Ref readTorchFile(const std::string& path) {
  std::ifstream in(ecce::fs::u8path(path), std::ios::binary);
  if (!in) throw std::runtime_error("The model file cannot be opened: " + path);
  in.seekg(0, std::ios::end);
  const auto length = in.tellg();
  if (length < 0) throw std::runtime_error("The model file cannot be opened: " + path);
  if (uint64_t(length) > kMaxBytes) bad("it is larger than any model.");
  std::string b(size_t(length), '\0');
  in.seekg(0);
  if (!in.read(&b[0], length)) bad("it ends too early.");
  const auto zip = zipEntries(b);
  std::string root;
  bool found = false;
  for (const auto& e : zip) {
    const std::string& n = e.first;
    if (n.size() >= 8 && n.compare(n.size() - 8, 8, "data.pkl") == 0) { root = n.substr(0, n.size() - 8); found = true; }
    if (n.size() >= 13 && n.compare(n.size() - 13, 13, "constants.pkl") == 0) throw std::runtime_error("The model file " + path + " is a compiled TorchScript model; give the original model file.");
  }
  if (!found) bad("it has no data.pkl.");
  return Unpickler(b, zip, root).run();
}

}  // namespace eccml
