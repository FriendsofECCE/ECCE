// CTLSSocket.H -- TLS client socket (OpenSSL) for the https data server.
//
// Trust: a per-user certificate pin for this server origin takes precedence.
// The legacy $ECCE_HOME/siteconfig/RemoteServer/server.pem pin is the fallback.
// A pin requires an exact certificate match; without a pin, the system store
// and host name are verified. There is no mode in which verification is
// skipped.

#if !defined( __CTLSSOCKET_H )
#define __CTLSSOCKET_H

#include <string>
#include "dsm/CSocket.H"

typedef struct ssl_ctx_st SSL_CTX;
typedef struct ssl_st     SSL;

namespace ipc {

class CTLSError : public CSocketError
{
public :
  // certificate = true when the server's certificate was rejected
  CTLSError(const std::string& msg, bool certificate)
    : CSocketError(CreateError), msg_(msg), cert_(certificate) {}
  virtual ~CTLSError(void) {}

  bool certificateRejected(void) const { return cert_; }
  virtual string_type message(void) const { return msg_; }

private :
  std::string msg_;
  bool        cert_;
};

class CTLSClientSocket : public CClientSocket
{
public :

  // Connect, handshake and verify.  Throws CSocketError (TCP) or CTLSError.
  CTLSClientSocket(const string_type& host, port_type port);

  // The SSL session belongs to exactly one socket.
  CTLSClientSocket(const CTLSClientSocket&)              = delete;
  CTLSClientSocket& operator = (const CTLSClientSocket&) = delete;

  virtual ~CTLSClientSocket(void);

  virtual bool poll(size_type seconds = 0, size_type microseconds = 0);
  virtual size_type receive(void * buff, size_type nbytes, int flags = 0);
  virtual size_type send(const string_type&);
  virtual size_type send(const void * buff, size_type nbytes);

  // Path of the pinned certificate, or "" when the system store applies.
  static string_type pinnedCertPath(void);
  // Origin-specific pin, falling back to the legacy shared pin.
  static string_type pinnedCertPath(const string_type& host, port_type port);
  // Whether storePinnedCertificate() would take this text.
  static bool validCertificate(const string_type& pem);
  // Save a PEM certificate pin for one TLS origin. An empty PEM removes it.
  static bool storePinnedCertificate(const string_type& host, port_type port,
                                     const string_type& pem,
                                     string_type& error);

private :
  SSL_CTX * ctx_;
  SSL     * ssl_;
};

} // namespace ipc

#endif
