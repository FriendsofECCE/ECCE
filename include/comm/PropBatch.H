// Blocks of one parse type that wait to be read by one script run (#545).
// Header only, no ECCE dependencies: tests/parsers compiles it with plain g++.
#ifndef PROPBATCH_H
#define PROPBATCH_H

#include <string>
#include <utility>
#include <vector>

struct PropBatch {
  std::string parseType, data;
  std::vector<std::pair<size_t, int> > blocks;   // end in data, call count

  void add(int callCount, const std::string& block)
  {
    data += block;
    blocks.push_back(std::make_pair(data.length(), callCount));
  }

  // store(data, call count, quiet) returns false when the script failed, in
  // which case it stored nothing.  Then the blocks go one by one, in order,
  // so that only those the script cannot read are lost.  Returns the call
  // counts of the lost ones; only the first MAX_REPORTED are not quiet.
  template <class Store> std::vector<int> store(Store store) const
  {
    std::vector<int> lost;
    if (blocks.empty()) return lost;
    const bool single = blocks.size() == 1;
    if (store(data, blocks.back().second, !single)) return lost;
    size_t begin = 0;
    for (size_t i = 0; i < blocks.size(); i++) {
      const size_t end = blocks[i].first;
      if (single || !store(data.substr(begin, end - begin), blocks[i].second,
                           lost.size() >= MAX_REPORTED))
        lost.push_back(blocks[i].second);
      begin = end;
    }
    return lost;
  }

  static const size_t MAX_REPORTED = 20;
};

#endif
