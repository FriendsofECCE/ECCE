// ECCE's own rule for the order of codes (ListPlace.H), for list_order_test.py.
// usage: listOrderTest LIST; stdin, one entry a line: type;list;group;order
// (a line with the type alone has no entry).  Prints the types in order, with
// "|" where the group changes.
#include <iostream>
#include <map>
#include <sstream>

#include "dsm/ListPlace.H"

int main(int argc, char **argv)
{
  if (argc != 2) return 2;
  std::vector<std::string> names;
  std::map<std::string, std::vector<ListPlace> > places;
  std::string line;
  while (std::getline(std::cin, line)) {
    std::istringstream in(line);
    std::string name, order;
    ListPlace p;
    std::getline(in, name, ';');
    if (!places.count(name)) names.push_back(name);
    std::vector<ListPlace>& mine = places[name];
    if (!std::getline(in, p.list, ';')) continue;
    std::getline(in, p.group, ';');
    std::getline(in, order, ';');
    if (!order.empty()) p.order = std::stoi(order);
    mine.push_back(p);
  }
  auto place = [&](const std::string& n) {
    return ListPlace::find(places[n], argv[1]); };
  ListPlace::sort(names, place);
  for (size_t i = 0; i < names.size(); i++) {
    if (i > 0)
      std::cout << (place(names[i]).rank() != place(names[i - 1]).rank()
                    ? " | " : " ");
    std::cout << names[i];
  }
  std::cout << std::endl;
  return 0;
}
