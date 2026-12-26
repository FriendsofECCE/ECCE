#pragma once
// Reads a PyTorch ".model" / ".pt" file (a stored zip with a pickle and one
// raw file per tensor) without PyTorch.  The pickle is only turned into data;
// nothing in it is ever called, so an untrusted file cannot run code.
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace eccml {

// The file is damaged; what() is the reason alone, for the caller's sentence.
struct Damaged : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct Tensor {
  std::vector<int64_t> shape;
  std::vector<double> data;  // row-major
  int64_t size() const { return static_cast<int64_t>(data.size()); }
};

struct Node;
using Ref = std::shared_ptr<Node>;

struct Node {
  Node() = default;
  Node(const Node&) = delete;
  Node& operator=(const Node&) = delete;
  ~Node();  // without recursion: a damaged file can nest without end

  enum Kind { None, Bool, Int, Float, Str, Tuple, List, Dict, Global, Object, TensorK, Mark };
  Kind kind = None;
  int64_t i = 0;
  double f = 0;
  std::string s;                          // Str; class name for Global/Object
  std::vector<Ref> items;                 // Tuple, List; an Object's arguments
  std::vector<std::pair<Ref, Ref>> dict;  // Dict, and items set on an Object
  Ref state;                              // an Object's __setstate__ argument
  Tensor t;

  bool isObject(const std::string& cls) const { return kind == Object && s == cls; }
  double number() const;
  int integer(int lo, int hi) const;  // a whole number in lo..hi, or Damaged
  // The members of a tuple-like object (namedtuple or tuple subclass).
  const std::vector<Ref>& fields() const;
  Ref get(const std::string& key) const;  // Dict lookup, null when missing

  // torch.nn.Module access.
  Ref attr(const std::string& name) const;   // plain attribute, null when missing
  Ref child(const std::string& path) const;  // "interactions.0.linear", null when missing
  const Tensor* tensor(const std::string& path) const;  // parameter or buffer, null when missing
  int children() const;  // length of a ModuleList
};

// Throws Damaged, or std::runtime_error with a sentence for the user.
Ref readTorchFile(const std::string& path);

}  // namespace eccml
