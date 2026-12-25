// CTLSSocket.C -- TLS client socket (OpenSSL); see CTLSSocket.H.

#include "dsm/CTLSSocket.H"
#include "util/Ecce.H"
#include "util/RemoteServerDir.H"
#include "util/SDirectory.H"

#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>
#include <openssl/err.h>
#include <openssl/pem.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <signal.h>
#include <pthread.h>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <fstream>
#include <sstream>
#include <string>
#include <cctype>
#include <errno.h>
#include <sys/stat.h>

namespace ipc {

static std::string sslErrors(void)
{
  std::string s;
  unsigned long e;
  while ((e = ERR_get_error()) != 0) {
    char buf[256];
    ERR_error_string_n(e, buf, sizeof(buf));
    if (!s.empty()) s += "; ";
    s += buf;
  }
  return s;
}

// OpenSSL writes with write(2), so a server that closed would raise SIGPIPE
// and kill the GUI; block it for the call and discard one raised by it.
// macOS has no sigtimedwait; there the socket carries SO_NOSIGPIPE instead
// (csocket_open), so the guard has nothing to do. Windows has no SIGPIPE.
#if defined(__APPLE__) || defined(_WIN32)
class SigpipeGuard {};
#else
class SigpipeGuard {
public:
  SigpipeGuard(void)
  {
    sigemptyset(&set_);
    sigaddset(&set_, SIGPIPE);
    sigset_t pend;
    sigpending(&pend);
    pendedBefore_ = sigismember(&pend, SIGPIPE) == 1;
    pthread_sigmask(SIG_BLOCK, &set_, &old_);
  }
  ~SigpipeGuard(void)
  {
    sigset_t pend;
    sigpending(&pend);
    if (!pendedBefore_ && sigismember(&pend, SIGPIPE) == 1) {
      struct timespec zero = {0, 0};
      sigtimedwait(&set_, 0, &zero);
    }
    pthread_sigmask(SIG_SETMASK, &old_, 0);
  }
private:
  sigset_t set_, old_;
  bool     pendedBefore_;
};
#endif

static std::string normalizedOrigin(const std::string& host,
                                    CTLSClientSocket::port_type port)
{
  std::string normalized = host;
  if (normalized.size() > 1 && normalized[0] == '[' &&
      normalized[normalized.size() - 1] == ']')
    normalized = normalized.substr(1, normalized.size() - 2);
  for (size_t i = 0; i < normalized.size(); ++i)
    normalized[i] = static_cast<char>(std::tolower(
        static_cast<unsigned char>(normalized[i])));
  const unsigned int effectivePort = port > 0 ? (unsigned int)port : 443;
  return "https://" + normalized + ":" + std::to_string(effectivePort);
}

static std::string originPinPath(const std::string& host,
                                 CTLSClientSocket::port_type port,
                                 bool createDirectory)
{
  const std::string pref = Ecce::realUserPrefPath();
  if (pref.empty() || host.empty()) return "";
  const std::string dir = pref + "TlsCertificates";
  struct stat st;
  if (stat(dir.c_str(), &st) != 0) {
    if (!createDirectory || !SDirectory::create(dir, 0700)) {
      if (stat(dir.c_str(), &st) != 0) return "";
    }
    if (stat(dir.c_str(), &st) != 0) return "";
  }
  if (!S_ISDIR(st.st_mode)) return "";

  const std::string origin = normalizedOrigin(host, port);
  static const char hex[] = "0123456789abcdef";
  std::string key;
  key.reserve(origin.size() * 2);
  for (size_t i = 0; i < origin.size(); ++i) {
    const unsigned char c = static_cast<unsigned char>(origin[i]);
    key += hex[c >> 4];
    key += hex[c & 15];
  }
  return dir + "/" + key + ".pem";
}

CTLSClientSocket::string_type CTLSClientSocket::pinnedCertPath(void)
{
  const char * home = getenv("ECCE_HOME");
  const char * rdir = getenv("ECCE_REMOTE_DIR");
  if ((!home || !*home) && (!rdir || !*rdir)) return "";
  std::string p = remoteServerDir() + "/server.pem";
  return access(p.c_str(), F_OK) == 0 ? p : std::string();
}

CTLSClientSocket::string_type CTLSClientSocket::pinnedCertPath(
    const string_type& host, port_type port)
{
  const std::string specific = originPinPath(host, port, false);
  if (!specific.empty() && access(specific.c_str(), F_OK) == 0)
    return specific;
  return pinnedCertPath();
}

bool CTLSClientSocket::validCertificate(const string_type& pem)
{
  BIO* bio = BIO_new_mem_buf(pem.data(), (int)pem.size());
  X509* certificate = bio ? PEM_read_bio_X509(bio, 0, 0, 0) : 0;
  if (bio) BIO_free(bio);
  if (!certificate) {
    ERR_clear_error();
    return false;
  }
  X509_free(certificate);
  return true;
}

bool CTLSClientSocket::storePinnedCertificate(const string_type& host,
    port_type port, const string_type& pem, string_type& error)
{
  if (host.empty()) { error = "A server host is required for a certificate pin."; return false; }
  if (pem.empty()) {
    const std::string path = originPinPath(host, port, false);
    if (path.empty()) return true;
    if (std::remove(path.c_str()) == 0 || errno == ENOENT) return true;
    error = "Could not remove the origin-specific TLS certificate.";
    return false;
  }
  const std::string path = originPinPath(host, port, true);
  if (path.empty()) { error = "Could not access the per-user TLS certificate directory."; return false; }

  if (!validCertificate(pem)) {
    error = "The TLS certificate is not valid PEM.";
    return false;
  }

  const std::string temporary = path + ".tmp";
  {
    std::ofstream file(temporary.c_str(), std::ios::binary | std::ios::trunc);
    if (!file) { error = "Could not create the TLS certificate file."; return false; }
    file.write(pem.data(), pem.size());
    file.close();
    if (!file) {
      std::remove(temporary.c_str());
      error = "Could not write the TLS certificate file.";
      return false;
    }
  }
#ifndef _WIN32
  chmod(temporary.c_str(), 0600);
#endif
#ifdef _WIN32
  const bool replaced = MoveFileExA(temporary.c_str(), path.c_str(),
      MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH) != 0;
#else
  const bool replaced = std::rename(temporary.c_str(), path.c_str()) == 0;
#endif
  if (!replaced) {
    std::remove(temporary.c_str());
    error = "Could not replace the TLS certificate file.";
    return false;
  }
  return true;
}

CTLSClientSocket::CTLSClientSocket(const string_type& host, port_type port)
  : CClientSocket(host, port), ctx_(0), ssl_(0)
{
  X509 * pinned = 0;
  try {
    ctx_ = SSL_CTX_new(TLS_client_method());
    if (!ctx_)
      throw CTLSError("TLS: cannot create context", false);
    SSL_CTX_set_min_proto_version(ctx_, TLS1_2_VERSION);
    SSL_CTX_set_verify(ctx_, SSL_VERIFY_PEER, 0);
    // Servers close without close_notify; HTTP framing detects truncation.
    SSL_CTX_set_options(ctx_, SSL_OP_IGNORE_UNEXPECTED_EOF);

    // A pin file that exists but cannot be used is an error, never a reason
    // to fall back to the system store.
    const std::string pinPath = pinnedCertPath(host, port);
    const bool        pin     = !pinPath.empty();
    if (pin) {
      FILE * f = fopen(pinPath.c_str(), "r");
      if (f) {
        pinned = PEM_read_X509(f, 0, 0, 0);
        fclose(f);
      }
      X509_STORE * store = SSL_CTX_get_cert_store(ctx_);
      if (!pinned || !store || !X509_STORE_add_cert(store, pinned))
        throw CTLSError("TLS: cannot use pinned certificate " + pinPath, true);
      // Lets a non-self-signed leaf be the anchor; the exact-match check
      // after the handshake keeps it to that one certificate.
      X509_STORE_set_flags(store, X509_V_FLAG_PARTIAL_CHAIN);
    } else {
      if (SSL_CTX_set_default_verify_paths(ctx_) != 1)
        throw CTLSError("TLS: cannot load system certificate store", false);
#ifdef __APPLE__
      // The bundled OpenSSL's default CA path is the build machine's; macOS
      // keeps its CA list in /etc/ssl/cert.pem (#1385).
      if (!getenv("SSL_CERT_FILE"))
        SSL_CTX_load_verify_locations(ctx_, "/etc/ssl/cert.pem", 0);
#endif
    }

    ssl_ = SSL_new(ctx_);
    if (!ssl_ || !SSL_set_fd(ssl_, fd()))
      throw CTLSError("TLS: cannot create session", false);

    unsigned char addr[sizeof(struct in6_addr)];
    const bool isIP = inet_pton(AF_INET, host.c_str(), addr) == 1 ||
                      inet_pton(AF_INET6, host.c_str(), addr) == 1;
    if (!isIP)
      SSL_set_tlsext_host_name(ssl_, host.c_str());
    if (!pin) {
      int ok = isIP ? X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl_),
                                                    host.c_str())
                    : SSL_set1_host(ssl_, host.c_str());
      if (ok != 1)
        throw CTLSError("TLS: cannot set host name to verify", false);
    }

    int connected;
    {
      SigpipeGuard guard;
      connected = SSL_connect(ssl_);
    }
    if (connected != 1) {
      long vr = SSL_get_verify_result(ssl_);
      if (vr != X509_V_OK)
        throw CTLSError(std::string("Server certificate rejected: ") +
                        X509_verify_cert_error_string(vr), true);
      throw CTLSError("TLS handshake failed: " + sslErrors(), false);
    }

    if (pin) {
      X509 * peer = SSL_get1_peer_certificate(ssl_);
      bool same = peer && X509_cmp(peer, pinned) == 0;
      if (peer) X509_free(peer);
      if (!same)
        throw CTLSError("Server certificate rejected: it is not the "
                        "certificate pinned in " + pinPath, true);
    }
    X509_free(pinned);
  }
  catch (...) {
    if (pinned) X509_free(pinned);
    if (ssl_) SSL_free(ssl_);
    if (ctx_) SSL_CTX_free(ctx_);
    ssl_ = 0; ctx_ = 0;
    throw;
  }
}

CTLSClientSocket::~CTLSClientSocket(void)
{
  if (ssl_) {
    SigpipeGuard guard;
    SSL_shutdown(ssl_);
    SSL_free(ssl_);
  }
  if (ctx_) SSL_CTX_free(ctx_);
}

// Readable on the wire is not readable application data (TLS 1.3 session
// tickets), so confirm with a non-blocking peek before reporting true.
bool CTLSClientSocket::poll(size_type seconds, size_type microseconds)
{
  if (SSL_pending(ssl_) > 0)
    return true;

  struct timeval start, now;
  gettimeofday(&start, 0);
  const long total = (long) seconds * 1000000L + (long) microseconds;

  for (;;) {
    gettimeofday(&now, 0);
    long used = (now.tv_sec - start.tv_sec) * 1000000L +
                (now.tv_usec - start.tv_usec);
    long left = total - used;
    if (left < 0) left = 0;

    if (!CSocket::poll(left / 1000000L, left % 1000000L))
      return false;

#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket((SOCKET) fd(), FIONBIO, &nb);
#else
    const int fl = fcntl(fd(), F_GETFL, 0);
    fcntl(fd(), F_SETFL, fl | O_NONBLOCK);
#endif
    char c;
    int n = SSL_peek(ssl_, &c, 1);
    int e = n > 0 ? SSL_ERROR_NONE : SSL_get_error(ssl_, n);
    ERR_clear_error();
#ifdef _WIN32
    nb = 0;
    ioctlsocket((SOCKET) fd(), FIONBIO, &nb);
#else
    fcntl(fd(), F_SETFL, fl);
#endif

    if (n > 0 || (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE))
      return true;       // data, or EOF/error that receive() will report
    if (left == 0)
      return false;
  }
}

CTLSClientSocket::size_type CTLSClientSocket::receive(
  void * buff, size_type nbytes, int flags)
{
  int n = (flags & MSG_PEEK) ? SSL_peek(ssl_, buff, (int) nbytes)
                             : SSL_read(ssl_, buff, (int) nbytes);
  if (n > 0)
    return (size_type) n;
  int e = SSL_get_error(ssl_, n);
  ERR_clear_error();
  if (e == SSL_ERROR_ZERO_RETURN)
    return 0;
  throw CSocketError(CSocketError::ReceiveError);
}

CTLSClientSocket::size_type CTLSClientSocket::send(const string_type& s)
{
  return send(s.c_str(), s.length());
}

CTLSClientSocket::size_type CTLSClientSocket::send(
  const void * buff, size_type nbytes)
{
  SigpipeGuard guard;
  size_type offset = 0;
  while (offset < nbytes) {
    int n = SSL_write(ssl_, (const char *) buff + offset,
                      (int) (nbytes - offset));
    if (n <= 0) {
      ERR_clear_error();
      throw CSocketError(CSocketError::SendError);
    }
    offset += n;
  }
  return offset;
}

} // namespace ipc
