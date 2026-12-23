// The deck's way through Launch: lines of any length survive the copy, and
// only a complete, changed deck may replace the stored one (#957).
#include <cstdio>
#include <iostream>
#include <sstream>

#include "comm/DeckCopy.H"

static int failures = 0;
static void check(bool ok, const std::string& what)
{
  std::cout << (ok ? "  ok   " : "  FAIL ") << what << std::endl;
  if (!ok) failures++;
}

static void store(const std::string& path, const std::string& text)
{
  std::ofstream(path.c_str(), std::ios::binary) << text;
}

int main()
{
  const std::string path = "deck_copy_test.inp";
  const size_t lengths[] = {254, 255, 256, 1000, 20000};
  std::string all = "first\n";
  for (size_t n : lengths) {
    const std::string deck = "first\n" + std::string(n, 'x') + "\nlast\n";
    all += std::string(n, 'y') + "\n";
    std::istringstream in(deck);
    std::ofstream out(path.c_str(), std::ios::binary);
    const bool ok = DeckCopy::copy(in, out, false);
    out.close();
    check(ok && DeckCopy::compare(deck, path) == DeckCopy::SAME,
          "line of " + std::to_string(n) + " characters");
  }

  std::istringstream lines(all + "end"), whole(all + "end"), empty("");
  std::ostringstream a, b, c;
  check(DeckCopy::copy(lines, a, false) && a.str() == all + "end\n",
        "the line copy only adds the final newline");
  check(DeckCopy::copy(whole, b, true) && b.str() == all + "end",
        "the whole copy keeps every byte");
  check(DeckCopy::copy(empty, c, true) && c.str().empty(), "empty file");

  store(path, all + "added\n");
  check(DeckCopy::compare(all, path) == DeckCopy::CHANGED, "a changed deck");
  store(path, "");
  check(DeckCopy::compare(all, path) == DeckCopy::LOST, "an emptied deck");
  check(DeckCopy::compare("", path) == DeckCopy::SAME, "a deck empty before");
  std::remove(path.c_str());
  check(DeckCopy::compare(all, path) == DeckCopy::LOST, "a removed deck");

#ifdef __linux__
  std::istringstream full(all);
  std::ofstream disk("/dev/full");
  check(!DeckCopy::copy(full, disk, false), "a full disk is reported");
#endif
  return failures ? 1 : 0;
}
