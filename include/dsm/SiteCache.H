#ifndef _SITECACHE_H
#define _SITECACHE_H

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

/**
 * The central server's published site settings (machines, queues, CONFIG
 * files, messages) kept in ~/.ECCE/server/<host>_<port>/site/, where
 * Ecce::siteConfigLayers() looks between the user's own registrations and
 * the installation's files (#192).
 */
class SiteCache
{
  public:
    enum Result {
      UNCHANGED,       // the cache is what the server publishes
      UPDATED,
      NOT_PUBLISHED,   // no INDEX: a server older than 9.0
      FAILED           // the cache is as it was; see why
    };

    struct Entry { std::string name, sha256; };

    /** Gets one published file; returns the HTTP status, 0 if there is none.
        More than LIMIT bytes is a failure. */
    typedef std::function<int(const std::string& name, size_t limit,
                              std::string& body)> Fetch;

    /** Whether NAME is one of the site settings a client takes.  UNSAFE is
        set for a name that is no plain file name at all. */
    static bool accepts(const std::string& name, bool& unsafe);

    /** The accepted entries of an INDEX; false when it must not be used. */
    static bool parseIndex(const std::string& text, std::vector<Entry>& entries,
                           std::string& why);

    /** Bring DIR up to date with what FETCH delivers.  DIR is not touched
        before every changed file is there and has the hash INDEX gives. */
    static Result update(const std::string& dir, const Fetch& fetch,
                         std::string& why);

    /** The above for the server this -remote session is logged in to, within
        a few seconds and without ever asking for a password.  Does nothing
        in other sessions, nor with ONLYEXISTING when there is no cache. */
    static void refresh(bool onlyExisting = false);
};

#endif
