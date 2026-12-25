#include "dsm/SiteCache.H"

#include <sys/stat.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <ostream>
#include <streambuf>

#include "util/AuthEvent.H"
#include "util/Ecce.H"
#include "util/EcceURL.H"
#include "util/ProgressEvent.H"
#include "tdat/AuthCache.H"
#include "dsm/CIPCcsock.H"
#include "dsm/EDSIServerCentral.H"
#include "dsm/EcceDAVClient.H"

using std::string;

namespace {

typedef std::chrono::steady_clock Clock;

// A start waits this long for the settings, and this long for one answer.
const int TOTAL_SECONDS = 4;
const int SOCKET_MS = 2000;

struct SocketLimit {
  SocketLimit()  { csocket_ioTimeoutMs = SOCKET_MS; }
  ~SocketLimit() { csocket_ioTimeoutMs = 0; }
};

// Takes LIMIT bytes, until the time is up; then the stream goes bad and the
// transfer stops.
class LimitedBuf : public std::streambuf
{
  public:
    LimitedBuf(string& to, size_t limit, Clock::time_point end)
      : p_to(to), p_limit(limit), p_end(end) {}
  protected:
    std::streamsize xsputn(const char* s, std::streamsize n) override {
      if (p_to.size() + (size_t)n > p_limit || Clock::now() > p_end) return 0;
      p_to.append(s, (size_t)n);
      return n;
    }
    int_type overflow(int_type c) override {
      const char ch = traits_type::to_char_type(c);
      return xsputn(&ch, 1) == 1 ? traits_type::not_eof(c) : traits_type::eof();
    }
  private:
    string& p_to;
    size_t p_limit;
    Clock::time_point p_end;
};

class StopAt : public ProgressEventListener
{
  public:
    explicit StopAt(Clock::time_point end) : p_end(end) {}
    void progressNotice(ProgressEvent& event) override {
      if (Clock::now() > p_end) event.m_stop = true;
    }
  private:
    Clock::time_point p_end;
};

// Answers with the login this session has, once; it never asks the user.
class SessionLogin : public AuthEventListener
{
  public:
    bool getAuthorization(AuthEvent& event) override {
      return event.m_retryCount == 1 &&
             AuthCache::brokerCredential(Ecce::sessionKey(), event.m_user,
                                         event.m_password);
    }
    void authorizationAccepted(const AuthEvent&) override {}
};

}  // namespace

void SiteCache::refresh(bool onlyExisting)
{
  const string key = Ecce::siteCacheKey();
  if (key.empty()) return;
  const string dir = string(Ecce::realUserPrefPath()) + "server/" + key + "/site";
  struct stat st;
  if (onlyExisting && stat(dir.c_str(), &st) != 0) return;

  string why;
  Result result = FAILED;
  try {
    // The server the session's own data is on, and no other.
    EDSIServerCentral servers;
    const EcceURL home = servers.getDefaultUserHome();
    const string text = home.toString();
    const string::size_type scheme = text.find("://");
    const string::size_type slash =
        scheme == string::npos ? scheme : text.find('/', scheme + 3);
    if (slash == string::npos || text.compare(0, 4, "http") != 0) return;
    string host = text.substr(scheme + 3, slash - scheme - 3);
    for (char& c : host) if (c == ':') c = '_';
    if (host != key) return;
    const string base = text.substr(0, slash) + "/Ecce/system/siteconfig/";

    const Clock::time_point end = Clock::now() + std::chrono::seconds(TOTAL_SECONDS);
    SocketLimit socketLimit;
    result = update(dir, [&](const string& name, size_t limit, string& body) {
      if (Clock::now() > end) return 0;
      EcceDAVClient client;
      StopAt stop(end);
      SessionLogin login;
      client.addProgressEventListener(&stop);
      client.addListener(&login);
      client.url(base + name);
      LimitedBuf buf(body, limit, end);
      std::ostream out(&buf);
      const int status = client.get_document(out);
      client.removeListener(&login);
      client.removeProgressEventListener(&stop);
      return out.bad() ? 0 : status;
    }, why);
  } catch (const std::exception& e) {
    why = e.what();
  } catch (...) {
    why = "unexpected error";
  }
  if (result == FAILED)
    fprintf(stderr, "ecce: the server's machine list was not refreshed (%s); "
            "%s\n", why.c_str(), stat(dir.c_str(), &st) == 0
            ? "the one fetched before is used"
            : "the machines of this installation are used");
}
