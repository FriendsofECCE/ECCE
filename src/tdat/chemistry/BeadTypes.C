#include "tdat/BeadTypes.H"

#include <cctype>
#include <cmath>
#include <deque>
#include <mutex>

using std::string;

namespace {
std::mutex tableLock;
// A deque keeps references valid while types are added.
std::deque<BeadType>& table()
{
  static std::deque<BeadType> t;
  return t;
}
}

bool BeadTypes::valid(const BeadType& t)
{
  if (t.name.empty() || !std::isfinite(t.radius) || t.radius <= 0.0 ||
      !std::isfinite(t.mass) || t.mass < 0.0 ||
      t.color.size() != 7 || t.color[0] != '#')
    return false;
  for (size_t i = 1; i < t.color.size(); i++)
    if (!isxdigit((unsigned char)t.color[i])) return false;
  // The name is one word of a line in chemsys.mvm.
  for (char c : t.name)
    if ((unsigned char)c <= ' ' || c == ':' || c == '#') return false;
  return true;
}

int BeadTypes::add(const BeadType& t)
{
  if (!valid(t)) return 0;
  std::lock_guard<std::mutex> lock(tableLock);
  std::deque<BeadType>& all = table();
  for (size_t i = 0; i < all.size(); i++)
    if (all[i].name == t.name && all[i].radius == t.radius &&
        all[i].color == t.color && all[i].mass == t.mass)
      return (int)i + 1;
  all.push_back(t);
  return (int)all.size();
}

const BeadType& BeadTypes::get(int number)
{
  static const BeadType none = { "", 0.0, "#808080", 0.0 };
  std::lock_guard<std::mutex> lock(tableLock);
  const std::deque<BeadType>& all = table();
  return number > 0 && number <= (int)all.size() ? all[number - 1] : none;
}

int BeadTypes::count()
{
  std::lock_guard<std::mutex> lock(tableLock);
  return (int)table().size();
}
