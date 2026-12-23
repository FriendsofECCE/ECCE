/**
 * @file
 *
 * How Launch copies stored files to its cache and reads the deck back.
 * Lines have no length limit, and every function says whether it saw the
 * whole file: the deck is stored again over the user's own (#957).
 */
#ifndef DECKCOPY_H
#define DECKCOPY_H

#include <fstream>
#include <iterator>
#include <string>

namespace DeckCopy {

/**
 * Copies a stored file.  Line by line, the copy always ends with a newline;
 * whole keeps every byte.  False when the source or the disk failed midway.
 */
inline bool copy(std::istream& is, std::ostream& os, bool whole)
{
  if (whole) {
    if (is.peek() != std::char_traits<char>::eof()) os << is.rdbuf();
  } else {
    std::string line;
    while (std::getline(is, line)) os << line << '\n';
  }
  os.flush();
  return !is.bad() && os.good();
}

/** The whole file in text; false when it cannot be read to its end. */
inline bool read(const std::string& path, std::string& text)
{
  text.clear();
  std::ifstream is(path.c_str(), std::ios::in | std::ios::binary);
  if (!is) return false;
  text.assign(std::istreambuf_iterator<char>(is),
              std::istreambuf_iterator<char>());
  return !is.bad();
}

enum Change { SAME, CHANGED, LOST };

/**
 * What the launch script did to the deck.  LOST: it is gone, unreadable or
 * empty, and must not replace the stored one.
 */
inline Change compare(const std::string& before, const std::string& path)
{
  std::string after;
  if (!read(path, after) || (after.empty() && !before.empty())) return LOST;
  return after == before ? SAME : CHANGED;
}

}
#endif
