/*
 * ecce-first-start: where does this user keep their work? (#240, #1155)
 *
 *   ecce-first-start             nothing configured: work on this computer, no question
 *   ecce-first-start --check     print "local" or "skip: <why>"; exit 0 for local, 1 not
 *   ecce-first-start --change    the Edit > Change Server... window
 *   ecce-first-start --test-server https://HOST[:PORT]
 *                                can an ECCE server be reached? (Add Server...)
 *   ecce-first-start --apply local|server:<host[:port]>
 *                                make the choice with no window (tests)
 *
 * Exit status of the plain form: 0 go on, 3 the user chose Quit.  Anything
 * else (no display, an error) goes on with what ECCE would have done.
 *
 * A start with nothing configured works on this computer and asks nothing
 * (#767); a configured installation, a recorded server choice or an
 * existing per-user data server is left as it is (skipReason()).  The
 * window remains for --change.  The choice is kept as the state ECCE
 * already reads:
 *
 *   Store data on this computer  the LocalData preference on, the folder made
 *   Connect to a server          ~/.ECCE/RemoteServer/ (what ecce-remote-setup
 *                                --user --auto writes), the preference off
 *
 * Test hooks: ECCE_NO_FIRST_START=1 never asks; ECCE_FIRST_START_ANSWER=local
 * or server:<host[:port]> answers the window as if its button was pressed,
 * "continue" presses Continue on what is preselected;
 * ECCE_FIRST_START_SHOT=<file.png> saves a picture of the window first.
 *
 * The question-free modes run before wx starts, so a plain start stays quick.
 */
#include <wx/wx.h>
#include <wx/weakref.h>

#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "util/Filesystem.H"
#include <fstream>
#include <functional>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <sys/stat.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <io.h>
#define CLOSESOCK closesocket
typedef SOCKET sock_t;
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#define CLOSESOCK close
typedef int sock_t;
#define INVALID_SOCKET (-1)
#endif

#include "util/LocalData.H"
#include "util/PreferenceLabels.H"
#include "util/Preferences.H"

namespace fs = ecce::fs;
using std::string;

namespace {

#ifdef _WIN32
const bool WINDOWS = true;
#else
const bool WINDOWS = false;
#endif
#ifdef __APPLE__
const bool DARWIN = true;
#else
const bool DARWIN = false;
#endif

string env(const char *n) { const char *v = getenv(n); return v ? v : ""; }
bool envSet(const char *n) { return getenv(n) != nullptr; }

string HOME, ECCE_HOME, STATE, MINE, ANSWER, LOCAL_DEFAULT;

string join(const string &a, const string &b) { return a + "/" + b; }
bool exists(const string &p) { std::error_code ec; return fs::exists(p, ec); }
bool isDir(const string &p) { std::error_code ec; return fs::is_directory(p, ec); }

string readFile(const string &p, bool *ok = nullptr)
{
  std::ifstream f(p, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (ok) *ok = bool(f);
  return ss.str();
}

bool writeFile(const string &p, const string &data)
{
  std::ofstream f(p, std::ios::binary | std::ios::trunc);
  f << data;
  f.close();
  return bool(f);
}

string trim(const string &s)
{
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == string::npos ? "" : s.substr(a, b - a + 1);
}

void mkdirs(const string &p, bool priv)
{
  std::error_code ec;
  fs::create_directories(p, ec);
#ifndef _WIN32
  if (priv) chmod(p.c_str(), 0700);
#else
  (void)priv;
#endif
}

void init()
{
  // Run outside a session ECCE_REALUSERHOME is unset; the home is what it would be.
  if (env("ECCE_REALUSERHOME").empty()) {
#ifdef _WIN32
    string h = env("USERPROFILE");
    if (!h.empty()) _putenv_s("ECCE_REALUSERHOME", h.c_str());
#else
    string h = env("HOME");
    if (!h.empty()) setenv("ECCE_REALUSERHOME", h.c_str(), 0);
#endif
  }
  HOME = env("ECCE_REALUSERHOME");
  ECCE_HOME = env("ECCE_HOME").empty() ? "/opt/ecce" : env("ECCE_HOME");
  STATE = join(HOME, ".ECCE");
  MINE = join(STATE, "RemoteServer");
  ANSWER = join(STATE, "first-start-answer");
  LOCAL_DEFAULT = LocalData::defaultDir();
}

// ---- the state ECCE already reads -----------------------------------

string prefState()
{
  Preferences pref(PrefLabels::GLOBALPREFFILE);
  bool on = false;
  if (!pref.getBool(PrefLabels::LOCALDATA, on)) return "unset";
  return on ? "on" : "off";
}

string expandHome(const string &p0)
{
  string p = trim(p0);
  return (p == "~" || p.compare(0, 2, "~/") == 0) ? HOME + p.substr(1) : p;
}

// What `ecce-localdata` prints: the session's local data folder or "".
string localDataDir()
{
  if (envSet("ECCE_LOCAL_DATA")) return expandHome(env("ECCE_LOCAL_DATA"));
  if (!env("ECCE_LOCAL").empty()) return LocalData::prefFolder();
  if (!env("ECCE_REMOTE_SERVER").empty()) return "";
  string s = prefState();
  bool on = s == "on" || (s == "unset" && DARWIN);
  return on ? LocalData::prefFolder() : "";
}

string recordedAnswer() { return trim(readFile(ANSWER)); }

void record(const string &answer)
{
  mkdirs(STATE, false);
  writeFile(ANSWER, answer + "\n");
}

bool hasDisplay()
{
  return WINDOWS || DARWIN || !env("DISPLAY").empty() || !env("WAYLAND_DISPLAY").empty();
}

// Why the question is not asked, or "" to ask.
string skipReason()
{
  if (!env("ECCE_NO_FIRST_START").empty()) return "ECCE_NO_FIRST_START is set";
  if (!env("ECCE_REMOTE_SERVER").empty()) return "a -remote session (ECCE_REMOTE_SERVER)";
  if (envSet("ECCE_LOCAL_DATA") || !env("ECCE_LOCAL").empty())
    return "the data folder is given (ECCE_LOCAL_DATA or --local)";
  if (!hasDisplay()) return "no display";
  if (exists(ECCE_HOME + "/siteconfig/RemoteServer/DataServers"))
    return "the installation has a server configured (siteconfig/RemoteServer)";
  if (exists(ECCE_HOME + "/siteconfig/SharedBroker"))
    return "a shared broker is declared (siteconfig/SharedBroker)";
  if (exists(STATE + "/mosquitto.server")) return "this account runs a central server";
  // A server the user chose earlier keeps working; so does a per-user data
  // server that already holds their calculations.
  if (exists(MINE + "/DataServers")) return "a server was chosen (~/.ECCE/RemoteServer)";
  if (recordedAnswer().compare(0, 6, "server") == 0)
    return "a server was chosen (first-start-answer)";
  if (isDir(STATE + "/dataserver")) return "this account has a per-user data server";
  if (prefState() == "off") return "the data folder preference is off (a data server)";
  return "";
}

struct State { string mode, text, host; };

// The Change Server window's description of what is set up now.
State currentState()
{
  if (exists(MINE + "/DataServers")) {
    string host, t = readFile(MINE + "/DataServers");
    size_t a = t.find("<Url>"), b = t.find("</Url>");
    if (a != string::npos && b != string::npos && b > a) {
      string u = t.substr(a + 5, b - a - 5);
      size_t s = u.find("://");
      if (s != string::npos) host = u.substr(s + 3, u.find('/', s + 3) - (s + 3));
    }
    return {"server", "Your calculations are kept on the server " + host + ".", host};
  }
  string folder = localDataDir();
  string ps = prefState();
  // Nothing recorded is local too: that is the default now.
  if ((ps != "off" && !isDir(STATE + "/dataserver")) || ps == "on" ||
      envSet("ECCE_LOCAL_DATA") || !folder.empty()) {
    if (folder.empty()) folder = LOCAL_DEFAULT;
    return {"local", "Your calculations are kept on this computer,\nin the folder " + folder, ""};
  }
  return {"here", "Your calculations are kept by the data server on this computer,\n"
          "in the folder " + STATE + "/dataserver", ""};
}

void setLocalPref(bool on)
{
  LocalData::setPref(on, LocalData::prefFolder(), LocalData::prefMoveTo());
}

// Put the server choice aside (not deleted) so it can be found again.
void setServerAside()
{
  if (!exists(MINE)) return;
  std::error_code ec;
  string old = MINE + ".off";
  fs::remove_all(old, ec);
  fs::rename(MINE, old, ec);
}

bool chooseLocal()
{
  mkdirs(LOCAL_DEFAULT, true);
  setServerAside();
  setLocalPref(true);
  if (prefState() != "on") return false;
  record("local");
  return true;
}

void choosePeruser()
{
  setServerAside();
  setLocalPref(false);
  record("server this computer");
}

// ---- reaching a server ------------------------------------------------

sock_t tcpConnect(const string &host, int port, int secs)
{
  struct addrinfo hints, *res = nullptr;
  memset(&hints, 0, sizeof hints);
  hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0) return INVALID_SOCKET;
  sock_t got = INVALID_SOCKET;
  for (struct addrinfo *a = res; a && got == INVALID_SOCKET; a = a->ai_next) {
    sock_t s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (s == INVALID_SOCKET) continue;
#ifdef _WIN32
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    int r = connect(s, a->ai_addr, (int)a->ai_addrlen);
    bool ok = r == 0;
    if (!ok) {
      fd_set w; FD_ZERO(&w); FD_SET(s, &w);
      struct timeval tv = {secs, 0};
      if (select((int)s + 1, nullptr, &w, nullptr, &tv) > 0) {
        int err = 0; socklen_t l = sizeof err;
        getsockopt(s, SOL_SOCKET, SO_ERROR, (char *)&err, &l);
        ok = err == 0;
      }
    }
    if (ok) {
#ifdef _WIN32
      u_long blk = 0; ioctlsocket(s, FIONBIO, &blk);
      DWORD ms = secs * 1000;
      setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof ms);
      setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&ms, sizeof ms);
#else
      fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) & ~O_NONBLOCK);
      struct timeval tv = {secs, 0};
      setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
      setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
#endif
      got = s;
    } else {
      CLOSESOCK(s);
    }
  }
  freeaddrinfo(res);
  return got;
}

bool isIp(const string &h)
{
  unsigned char b[sizeof(struct in6_addr)];
  return inet_pton(AF_INET, h.c_str(), b) == 1 || inet_pton(AF_INET6, h.c_str(), b) == 1;
}

enum Trust { SYSTEM, ANY };

struct Probe {
  bool answered = false;   // an HTTP(S) answer came back
  bool handshake = false;  // the TLS handshake finished
  string der, pem;         // the certificate the server presented
};

// One GET /: the first HTTP answer's peer certificate when tls.
// SYSTEM checks the chain and the host name, ANY takes what is presented.
Probe probe(const string &host, int port, bool tls, Trust trust)
{
  Probe p;
  sock_t s = tcpConnect(host, port, 5);
  if (s == INVALID_SOCKET) return p;
  SSL_CTX *ctx = nullptr;
  SSL *ssl = nullptr;
  string req = "GET / HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) +
               "\r\nConnection: close\r\n\r\n";
  char buf[16];
  int n = 0;
  if (tls) {
    ctx = SSL_CTX_new(TLS_client_method());
    if (ctx) {
      SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
      SSL_CTX_set_options(ctx, SSL_OP_IGNORE_UNEXPECTED_EOF);
      if (trust == SYSTEM) {
        SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, nullptr);
        SSL_CTX_set_default_verify_paths(ctx);
#ifdef __APPLE__
        if (!getenv("SSL_CERT_FILE")) SSL_CTX_load_verify_locations(ctx, "/etc/ssl/cert.pem", nullptr);
#endif
      } else {
        SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, nullptr);
      }
      ssl = SSL_new(ctx);
    }
    if (ssl && SSL_set_fd(ssl, (int)s) == 1) {
      if (isIp(host)) {
        if (trust == SYSTEM) X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl), host.c_str());
      } else {
        SSL_set_tlsext_host_name(ssl, host.c_str());
        if (trust == SYSTEM) SSL_set1_host(ssl, host.c_str());
      }
      if (SSL_connect(ssl) == 1) {
        p.handshake = true;
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
        X509 *c = SSL_get1_peer_certificate(ssl);
#else
        X509 *c = SSL_get_peer_certificate(ssl);
#endif
        if (c) {
          unsigned char *d = nullptr;
          int len = i2d_X509(c, &d);
          if (len > 0) p.der.assign((char *)d, len);
          OPENSSL_free(d);
          BIO *bio = BIO_new(BIO_s_mem());
          if (bio && PEM_write_bio_X509(bio, c) == 1) {
            char *data = nullptr;
            long dl = BIO_get_mem_data(bio, &data);
            p.pem.assign(data, dl);
          }
          if (bio) BIO_free(bio);
          X509_free(c);
        }
        if (SSL_write(ssl, req.data(), (int)req.size()) > 0) n = SSL_read(ssl, buf, 5);
      }
    }
  } else {
    if (send(s, req.data(), (int)req.size(), 0) > 0) n = (int)recv(s, buf, 5, 0);
  }
  p.answered = n >= 5 && memcmp(buf, "HTTP/", 5) == 0;
  if (ssl) SSL_free(ssl);
  if (ctx) SSL_CTX_free(ctx);
  CLOSESOCK(s);
  ERR_clear_error();
  return p;
}

// Whether the server answers over TLS with a certificate of its own, the
// same one twice (what is then pinned); PEM is that certificate.
bool pinnable(const string &host, int port, string &pem)
{
  Probe a = probe(host, port, true, ANY);
  if (!a.handshake || a.der.empty()) return false;
  Probe b = probe(host, port, true, ANY);
  if (!b.answered || b.der != a.der) return false;
  pem = a.pem;
  return true;
}

int brokerPort(bool tls)
{
  const string v = env(tls ? "ECCE_BROKER_TLS_PORT" : "ECCE_BROKER_PORT");
  return v.empty() ? (tls ? 8883 : 8088) : atoi(v.c_str());
}

bool brokerAnswers(const string &host, bool tls)
{
  sock_t s = tcpConnect(host, brokerPort(tls), 5);
  if (s == INVALID_SOCKET) return false;
  CLOSESOCK(s);
  return true;
}

string dollarsOff(const string &s)
{
  string o;
  for (char c : s) { if (c == '$') o += '$'; o += c; }
  return o;
}

// ~/.ECCE/RemoteServer for HOST, as `ecce-remote-setup HOST --user --auto`
// writes it: TLS with a certificate the system trusts, else TLS pinned to
// the certificate the server presents now, else plain http; the first that
// answers.  Returns which one ("trusted", "pinned", "plain"), "nobroker",
// "nobroker-tls", or "" with nothing written.
string remoteSetup(const string &host, int port)
{
  string pem, way, scheme = "http";
  int dport = port ? port : 8096, tport = port ? port : 8443;
  if (probe(host, tport, true, SYSTEM).answered) {
    way = "trusted"; scheme = "https"; dport = tport;
  } else if (pinnable(host, tport, pem)) {
    way = "pinned"; scheme = "https"; dport = tport;
  }
  if (way.empty()) {
    pem.clear();
    if (!probe(host, dport, false, ANY).answered) return "";
    way = "plain";
  }
  if (!brokerAnswers(host, way != "plain")) return way != "plain" ? "nobroker-tls" : "nobroker";

  string site = ECCE_HOME + "/siteconfig";
  bool ok = false;
  string base = readFile(site + "/DataServers", &ok);
  if (!ok) return "";
  string hp = scheme + "://" + host + ":" + std::to_string(dport);
  string url = dollarsOff(hp + "/Ecce"), desc = dollarsOff("<Desc>ECCE Data Server on " + host + "</Desc>");
  std::regex reUrl("https?://[^:/]*:[0-9]*/Ecce"), reDesc("<Desc>[^<]*</Desc>");
  string out, line;
  std::istringstream in(base);
  while (std::getline(in, line)) {
    bool nl = !in.eof();
    line = std::regex_replace(line, reUrl, url);
    line = std::regex_replace(line, reDesc, desc, std::regex_constants::format_first_only);
    out += line;
    if (nl) out += "\n";
  }
  mkdirs(MINE, true);
  string pin = MINE + "/server.pem";
  if (!pem.empty()) writeFile(pin, pem);
  else { std::error_code ec; fs::remove(pin, ec); }
  bool rok = false;
  string rt = readFile(site + "/site_runtime", &rok);
  if (rok) writeFile(MINE + "/site_runtime",
                     std::regex_replace(rt, std::regex("https?://[^:/]*:[0-9]*"), dollarsOff(hp)));
  if (!writeFile(MINE + "/DataServers", out)) return "";
  return way;
}

// (ok, sentence) for the Add Server... dialog's Test connection.
bool testServer(const string &address, string &text)
{
  string a = trim(address);
  auto splitHostPort = [](string x, string &h, string &p) {
    x = x.substr(0, x.find('/'));
    size_t c = x.find(':');
    h = x.substr(0, c); p = c == string::npos ? "" : x.substr(c + 1);
  };
  auto digits = [](const string &s) {
    return std::all_of(s.begin(), s.end(), [](unsigned char c) { return isdigit(c); });
  };
  string host, port;
  // Plain http only to this computer: the per-user data server (#1455).
  if (a.compare(0, 7, "http://") == 0) {
    splitHostPort(a.substr(7), host, port);
    string hp = a.substr(7).substr(0, a.substr(7).find('/'));
    if ((host != "localhost" && host != "127.0.0.1") || !digits(port)) {
      text = "Plain http:// is only for this computer (http://localhost:port)";
      return false;
    }
    if (probe(host, port.empty() ? 80 : atoi(port.c_str()), false, ANY).answered) {
      text = "The server on this computer answers.";
      return true;
    }
    text = "Nothing answers at " + hp + ". Start it with ecce-dataserver-start.";
    return false;
  }
  if (a.compare(0, 8, "https://") == 0) a = a.substr(8);
  a = a.substr(0, a.find('/'));
  splitHostPort(a, host, port);
  if (host.empty() || !digits(port)) {
    text = "Type the address as https://host or https://host:port";
    return false;
  }
  int tport = port.empty() ? 8443 : atoi(port.c_str());
  if (probe(host, tport, true, SYSTEM).answered) {
    text = "The server answers and its certificate is trusted.";
    return true;
  }
  string pem;
  if (pinnable(host, tport, pem)) {
    text = "The server answers. Its certificate is not from a trusted authority; "
           "ECCE pins it when you connect.";
    return true;
  }
  text = "ECCE could not reach " + a + ". Check the address and your network.";
  return false;
}

bool serverInstalled()
{
  return exists(ECCE_HOME + "/bin/ecce-dataserver-start") ||
         exists(ECCE_HOME + "/bin/ecce-dataserver-start.exe");
}

string lower(string s)
{
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return tolower(c); });
  return s;
}

bool isThisComputer(const string &host)
{
  string h = host;
  if (h.size() > 1 && h.front() == '[') h = h.substr(1, h.size() - 2);
  h = lower(h);
  if (h == "localhost" || h == "127.0.0.1" || h == "::1") return true;
  char nm[256] = "";
  gethostname(nm, sizeof nm - 1);
  string name = lower(nm);
  return h == name || h == name.substr(0, name.find('.'));
}

// Host of the server used before, also when it is switched off.
string lastServer()
{
  for (const string &d : {MINE, MINE + ".off"}) {
    bool ok = false;
    string t = readFile(d + "/DataServers", &ok);
    size_t a = t.find("<Url>"), b = t.find("</Url>");
    if (!ok || a == string::npos || b == string::npos || b < a) continue;
    string u = t.substr(a + 5, b - a - 5);
    size_t s = u.find("://");
    if (s == string::npos) continue;
    u = u.substr(s + 3);
    u = u.substr(0, u.find('/'));
    size_t c = u.rfind(':');
    return c == string::npos ? u : u.substr(0, c);
  }
  return "";
}

// "" when connected, else a sentence for the user.
string chooseServer(const string &address0)
{
  string address = trim(address0);
  bool space = std::any_of(address.begin(), address.end(), [](unsigned char c) { return isspace(c); });
  const string eg = "Type the address of the server, for example ecce.example.edu";
  if (address.empty() || space || address.find('/') != string::npos) return eg;
  if (address.compare(0, 5, "http:") == 0 || address.compare(0, 6, "https:") == 0)
    return "Type only the name of the server, without http://";
  size_t c = address.find(':');
  string host = address.substr(0, c), port = c == string::npos ? "" : address.substr(c + 1);
  if (host.empty() || !std::all_of(port.begin(), port.end(), [](unsigned char x) { return isdigit(x); }))
    return eg;
  if (isThisComputer(host) && serverInstalled() && !brokerAnswers(host, false)) {
    choosePeruser();
    return "";
  }
  string way = remoteSetup(host, port.empty() ? 0 : atoi(port.c_str()));
  if (way.compare(0, 8, "nobroker") == 0)
    return "ECCE could not reach the message broker of " + host + " (port " +
           std::to_string(brokerPort(way == "nobroker-tls")) + ").\n"
           "Ask the administrator whether the server is set up for other "
           "computers (ecce-remote-setup --server).";
  if (way.empty())
    return "ECCE could not connect to \"" + address + "\".\n"
           "Check the address and your network connection, then try again.";
  std::cout << way << std::endl;
  setLocalPref(false);
  record("server " + address);
  return "";
}

// ---- the window ---------------------------------------------------------

class Later : public wxTimer {
public:
  Later(std::function<void()> f) : f_(f) {}
  void Notify() override { auto f = f_; wxTheApp->CallAfter([this] { delete this; }); f(); }
private:
  std::function<void()> f_;
};

void later(int ms, std::function<void()> f) { (new Later(f))->Start(ms, true); }

struct Result { bool changed = false; string refused; bool hasRefused = false; };

class FirstDialog : public wxDialog {
public:
  FirstDialog(Result &r);
private:
  void sync();
  void finish();
  void hooks();
  void picture(const wxString &path);
  Result &res_;
  State st_;
  wxPanel *panel_;
  wxRadioButton *local_, *server_;
  wxTextCtrl *addr_;
  wxStaticText *status_;
  wxButton *go_, *cancel_;
};

FirstDialog::FirstDialog(Result &r)
  : wxDialog(nullptr, wxID_ANY, "Change server"), res_(r)
{
  // What is set up already is preselected.
  st_ = currentState();
  string suggested = !st_.host.empty() ? st_.host : "";
  if (suggested.empty() && st_.mode == "here") suggested = "localhost";
  if (suggested.empty()) suggested = lastServer();
  if (suggested.empty() && serverInstalled()) suggested = "localhost";

  panel_ = new wxPanel(this);
  wxBoxSizer *top = new wxBoxSizer(wxVERTICAL), *box = new wxBoxSizer(wxVERTICAL);
  panel_->SetSizer(box);

  auto label = [&](const wxString &s, bool bold = false, int size = 0) {
    wxStaticText *t = new wxStaticText(panel_, wxID_ANY, s);
    wxFont f = t->GetFont();
    if (bold) f.SetWeight(wxFONTWEIGHT_BOLD);
    if (size) f.SetPointSize(f.GetPointSize() + size);
    t->SetFont(f);
    return t;
  };

  if (!st_.text.empty()) box->Add(label(wxString::FromUTF8(st_.text)), 0, wxBOTTOM, 16);
  box->Add(label("Where do you want to work?", true, 3), 0, wxBOTTOM, 12);

  local_ = new wxRadioButton(panel_, wxID_ANY, "Store data on this computer",
                             wxDefaultPosition, wxDefaultSize, wxRB_GROUP);
  server_ = new wxRadioButton(panel_, wxID_ANY, "Connect to a server");
  for (wxRadioButton *b : {local_, server_}) {
    wxFont f = b->GetFont();
    f.SetWeight(wxFONTWEIGHT_BOLD);
    b->SetFont(f);
  }
  box->Add(local_, 0);
  box->Add(label("Your calculations are saved in a folder on this computer."),
           0, wxLEFT | wxBOTTOM, 24);
  box->Add(server_, 0, wxTOP, 8);
  box->Add(label("Your calculations are kept on an ECCE server. Enter its address;\n"
                 "this computer's own server is filled in if it has one."), 0, wxLEFT, 24);
  wxBoxSizer *row = new wxBoxSizer(wxHORIZONTAL);
  row->Add(new wxStaticText(panel_, wxID_ANY, "Server address:"), 0,
           wxALIGN_CENTER_VERTICAL | wxRIGHT, 8);
  addr_ = new wxTextCtrl(panel_, wxID_ANY, wxString::FromUTF8(suggested),
                         wxDefaultPosition, wxSize(280, -1));
  row->Add(addr_, 1);
  box->Add(row, 0, wxEXPAND | wxLEFT | wxTOP, 24);
  box->Add(label("for example  ecce.example.edu"), 0, wxLEFT | wxTOP, 4);

  status_ = new wxStaticText(panel_, wxID_ANY, "");
  status_->SetForegroundColour(wxColour(168, 32, 32));
  box->Add(status_, 0, wxTOP, 12);

  bool srv = st_.mode == "server" || st_.mode == "here";
  server_->SetValue(srv);
  local_->SetValue(!srv);
  local_->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent &) { sync(); });
  server_->Bind(wxEVT_RADIOBUTTON, [this](wxCommandEvent &) { sync(); });
  sync();

  wxBoxSizer *btns = new wxBoxSizer(wxHORIZONTAL);
  btns->AddStretchSpacer();
  cancel_ = new wxButton(this, wxID_CANCEL, "Cancel");
  go_ = new wxButton(this, wxID_OK, "Continue");
  go_->SetDefault();
  btns->Add(cancel_, 0, wxRIGHT, 8);
  btns->Add(go_, 0);

  top->Add(panel_, 1, wxEXPAND | wxALL, 20);
  top->Add(btns, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 20);
  SetSizerAndFit(top);
  CentreOnScreen();
  go_->Bind(wxEVT_BUTTON, [this](wxCommandEvent &) { finish(); });
  later(700, [this] { hooks(); });
}

void FirstDialog::sync()
{
  addr_->Enable(server_->GetValue());
  status_->SetLabel("");
  panel_->Layout();
}

void FirstDialog::finish()
{
  status_->SetLabel("");
  string typed = trim(string(addr_->GetValue().utf8_str()));
  if (local_->GetValue()) {
    if (st_.mode == "local" && prefState() == "on") {
      res_.changed = false;
    } else if (!chooseLocal()) {
      status_->SetLabel("ECCE could not save this choice.");
      panel_->Layout();
      return;
    } else {
      res_.changed = true;
    }
  } else if (st_.mode == "here" && isThisComputer(typed.substr(0, typed.find(':')))) {
    record("server this computer");   // the own data server, kept
    res_.changed = false;
  } else if (st_.mode == "server" && typed == st_.host) {
    res_.changed = false;   // the server already set up
  } else {
    go_->Disable();
    cancel_->Disable();
    status_->SetLabel(wxString::FromUTF8("Connecting to " + typed + " ..."));
    panel_->Layout();
    wxYield();
    string err = chooseServer(typed);
    go_->Enable();
    cancel_->Enable();
    if (!err.empty()) {
      status_->SetLabel(wxString::FromUTF8(err));
      panel_->Layout();
      Fit();
      return;
    }
    res_.changed = true;
  }
  EndModal(wxID_OK);
}

void FirstDialog::picture(const wxString &path)
{
  wxSize sz = GetSize();
  wxBitmap bmp(sz.x, sz.y);
  wxMemoryDC mem(bmp);
  wxScreenDC scr;
  wxPoint pos = GetPosition();
  mem.Blit(0, 0, sz.x, sz.y, &scr, pos.x, pos.y);
  mem.SelectObject(wxNullBitmap);
  bmp.SaveFile(path, wxBITMAP_TYPE_PNG);
}

void FirstDialog::hooks()
{
  string shot = env("ECCE_FIRST_START_SHOT"), ans = env("ECCE_FIRST_START_ANSWER");
  if (!shot.empty()) picture(wxString::FromUTF8(shot));
  if (!ans.empty()) {
    fprintf(stderr, "ecce-first-start: preselected %s\n", server_->GetValue() ? "server" : "local");
    fprintf(stderr, "ecce-first-start: address %s\n", addr_->GetValue().utf8_str().data());
    fflush(stderr);
  }
  if (ans == "continue") {
    finish();
  } else if (ans == "local") {
    local_->SetValue(true);
    sync();
    finish();
  } else if (ans.compare(0, 7, "server:") == 0) {
    server_->SetValue(true);
    sync();
    addr_->SetValue(wxString::FromUTF8(ans.substr(7)));
    finish();
  }
  if (!ans.empty() && IsShown()) {
    // An answered window still open was refused: leave, so a test never
    // waits for a click. The window may be gone when the timer fires.
    wxWeakRef<wxDialog> alive(this);
    later(1500, [this, alive] {
      if (!alive || !IsShown()) return;
      later(800, [this, alive] {
        if (!alive) return;
        res_.refused = string(status_->GetLabel().utf8_str());
        res_.hasRefused = true;
        EndModal(wxID_CANCEL);
      });
    });
  }
}

class FirstApp : public wxApp {
public:
  bool OnInit() override
  {
    // Only GTK saves a PNG without them; the error window that follows
    // outlives the dialog.
    wxInitAllImageHandlers();
    return true;
  }
};
wxIMPLEMENT_APP_NO_MAIN(FirstApp);

int runWindow(int argc, char **argv)
{
  if (!wxEntryStart(argc, argv)) return 0;   // no display: go on without asking
  wxTheApp->CallOnInit();
  int rc = 0;
  if (wxGetDisplaySize().x) {
    Result res;
    FirstDialog *dlg = new FirstDialog(res);
    int answer = dlg->ShowModal();
    dlg->Destroy();
    if (res.hasRefused) {
      fprintf(stderr, "ecce-first-start: refused: %s\n", res.refused.c_str());
      rc = 4;
    } else if (answer == wxID_OK && res.changed) {
      wxMessageDialog m(nullptr,
                        "The change takes effect the next time you start ECCE.\n"
                        "Close all ECCE windows, then start ECCE again.",
                        "Change server", wxOK | wxICON_INFORMATION);
      if (env("ECCE_FIRST_START_ANSWER").empty()) m.ShowModal();
    }
  }
  wxTheApp->OnExit();
  wxEntryCleanup();
  return rc;
}

}  // namespace

int main(int argc, char **argv)
{
  try {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
    // A program without a console has no stderr: what went wrong is then in the log.
    if (_fileno(stderr) < 0) {
      string d = env("USERPROFILE") + "/.ECCE";
      mkdirs(d, false);
      freopen((d + "/first-start.log").c_str(), "a", stderr);
    }
#endif
    init();
    std::vector<string> args(argv + 1, argv + argc);
    auto has = [&](const char *a) { return std::find(args.begin(), args.end(), a) != args.end(); };
    auto after = [&](const char *a) {
      auto i = std::find(args.begin(), args.end(), a);
      return (i != args.end() && i + 1 != args.end()) ? *(i + 1) : string();
    };
    bool change = has("--change");
    if (has("--test-server")) {
      string text;
      bool ok = testServer(after("--test-server"), text);
      std::cout << text << std::endl;
      return ok ? 0 : 1;
    }
    if (has("--apply")) {
      string ans = after("--apply");
      if (ans == "local") return chooseLocal() ? 0 : 1;
      if (ans.compare(0, 7, "server:") == 0) {
        string err = chooseServer(ans.substr(7));
        if (!err.empty()) std::cerr << "ecce-first-start: " << err << std::endl;
        return err.empty() ? 0 : 1;
      }
      return 2;
    }
    string why = change ? "" : skipReason();
    if (has("--check")) {
      std::cout << (why.empty() ? "local" : "skip: " + why) << std::endl;
      return why.empty() ? 0 : 1;
    }
    if (!env("ECCE_FIRST_START_ANSWER").empty() && !change)
      std::cerr << "ecce-first-start: " << (why.empty() ? "local by default" : "not asking: " + why) << std::endl;
    if (!change) {
      if (why.empty() && !(prefState() == "on" && isDir(LOCAL_DEFAULT))) chooseLocal();
      return 0;
    }
    return runWindow(argc, argv);
  } catch (const std::exception &e) {
    // Never keep ECCE from starting over this window.
    std::cerr << "ecce-first-start: " << e.what() << "; going on without asking." << std::endl;
    return 0;
  }
}
