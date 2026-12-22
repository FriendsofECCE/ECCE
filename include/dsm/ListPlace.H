#ifndef LISTPLACE_HH
#define LISTPLACE_HH
/////////////////////////////////////////////////////////////////////////////
// Class: ListPlace
//
// Where a type stands in the lists of codes a user sees (#475), from the
// <ListPlace> elements of its <ResourceType>, so that ECCE needs no code
// names for it and the order packs are found in does not matter:
//   <ListPlace group="solids" order="10"/>                 every list
//   <ListPlace list="editor" group="solids" order="30"/>   one list only
// Lists: "new", "editor", "workflow", "preferences".  Header only and free of
// XML and wx, so a test can compile the rule alone.
/////////////////////////////////////////////////////////////////////////////
#include <algorithm>
#include <climits>
#include <string>
#include <utility>
#include <vector>

struct ListPlace
{
  std::string list;     // "" for every list
  std::string group;
  int order = INT_MAX;  // no number: the end of its group

  // The groups in their order, with the heading of the editor's code bar.
  static const std::vector<std::pair<std::string, std::string> >& groups()
  {
    static const std::vector<std::pair<std::string, std::string> > g = {
      {"folders", ""}, {"quantum", "DFT:"},
      {"semiempirical", "Semi-empirical:"}, {"solids", "Periodic:"},
      {"md", "MD:"}, {"tools", "Other:"} };
    return g;
  }

  // An entry for one list may leave the group out: that list has no groups,
  // and types without an entry of their own follow.  Any other type without
  // a known group goes with the molecular codes.
  int rank() const
  {
    if (!list.empty() && group.empty()) return -1;
    for (size_t i = 0; i < groups().size(); i++)
      if (groups()[i].first == group) return (int)i;
    return 1;
  }

  static ListPlace find(const std::vector<ListPlace>& places,
                        const std::string& list)
  {
    ListPlace all;
    for (const ListPlace& p : places) {
      if (p.list == list) return p;
      if (p.list.empty()) all = p;
    }
    return all;
  }

  bool operator<(const ListPlace& o) const
  {
    return rank() != o.rank() ? rank() < o.rank() : order < o.order;
  }

  // Sorts items by placeOf(item); equal places keep the order they had.
  template <class T, class F>
  static void sort(std::vector<T>& items, F placeOf)
  {
    std::vector<std::pair<ListPlace, T> > keyed;
    for (const T& t : items) keyed.push_back(std::make_pair(placeOf(t), t));
    std::stable_sort(keyed.begin(), keyed.end(),
        [](const std::pair<ListPlace, T>& a, const std::pair<ListPlace, T>& b)
        { return a.first < b.first; });
    for (size_t i = 0; i < items.size(); i++) items[i] = keyed[i].second;
  }
};

#endif
