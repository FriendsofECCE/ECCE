//  SiteCache::refresh() against a server, as the gateway calls it after the
//  login; see site_cache_http_test.py.   site_cache_refresh [USER PASSWORD URL]
#include "dsm/SiteCache.H"
#include "tdat/AuthCache.H"

int main(int argc, char** argv)
{
  if (argc == 4)
    AuthCache::getCache().addAuthentication(argv[3], argv[1], argv[2], "", false);
  SiteCache::refresh();
  return 0;
}
