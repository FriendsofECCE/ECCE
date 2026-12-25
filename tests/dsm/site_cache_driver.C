//  SiteCache::update with a folder as the server; see site_cache_test.py.
//    site_cache_driver CACHE PUBLISHED [FAIL_ON]
//  prints the result, the reason and the names asked for.
#include <cstdio>
#include <fstream>
#include <iterator>
#include "dsm/SiteCache.H"

int main(int argc, char** argv)
{
  if (argc < 3) return 2;
  const std::string pub = argv[2], failOn = argc > 3 ? argv[3] : "";
  std::string asked, why;
  SiteCache::Result r = SiteCache::update(argv[1],
    [&](const std::string& name, size_t limit, std::string& body) {
      asked += " " + name;
      if (name == failOn) return 0;
      std::ifstream in((pub + "/" + name).c_str(), std::ios::binary);
      if (!in) return 404;
      body.assign((std::istreambuf_iterator<char>(in)),
                  std::istreambuf_iterator<char>());
      return body.size() > limit ? 0 : 200;
    }, why);
  static const char* const names[] = {"UNCHANGED", "UPDATED", "NOT_PUBLISHED", "FAILED"};
  printf("%s\n%s\n%s\n", names[r], why.c_str(), asked.c_str());
  return 0;
}
