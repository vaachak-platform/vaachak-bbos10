// HTTPS downloads for the catalogs.
//
// BB10's own TLS stack and certificate store are too old for today's sites
// (no TLS 1.3, expired roots), so the engine speaks HTTP/1.1 itself over POSIX
// sockets with wolfSSL and the CA bundle the app ships. One request at a time
// per call; the caller runs it on a worker thread.
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>
// wolfSSL: options.h first, then ssl.h, then the error codes that need its types.
#include <wolfssl/options.h>
// (separate blocks keep this order)
#include <wolfssl/ssl.h>
// (separate blocks keep this order)
#include <wolfssl/error-ssl.h>
#include <wolfssl/wolfcrypt/error-crypt.h>

#if defined(SP_INT_BITS) && SP_INT_BITS < 4096
// Many root certificates (ISRG Root X1 among them) are RSA-4096.
#error "wolfSSL must be built with SP_INT_BITS >= 4096 to verify catalog sites"
#endif

#include <mutex>
#include <string>

#include "vaachak_engine.h"

namespace {

// Gutendex and WS-Export can take most of a minute to answer.
constexpr int kTimeoutSeconds = 75;
constexpr int kMaxRedirects = 8;
constexpr size_t kMaxHeaderBytes = 64 * 1024;

std::mutex g_tlsMutex;
WOLFSSL_CTX* g_ctx = nullptr;
std::string g_ctxCaFile;

// The last TLS failure, for the app to show: which step failed and wolfSSL's
// reason. Guarded by its own mutex because downloads run on worker threads.
std::mutex g_tlsErrorMutex;
int g_tlsErrorCode = 0;
std::string g_tlsError;

void setTlsError(int code, const std::string& text) {
  fprintf(stderr, "[ERR] [HTTP] %s\n", text.c_str());
  std::lock_guard<std::mutex> lock(g_tlsErrorMutex);
  g_tlsErrorCode = code;
  g_tlsError = text;
}

std::string wolfReason(int code) {
  char text[WOLFSSL_MAX_ERROR_SZ];
  wolfSSL_ERR_error_string_n(code, text, sizeof(text));
  return std::to_string(code) + " " + text;
}

struct Url {
  bool tls = false;
  std::string host;
  int port = 0;
  std::string path;
  std::string userinfo;  // "user:password", percent-decoded
};

std::string percentDecode(const std::string& in) {
  std::string out;
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '%' && i + 2 < in.size() && isxdigit(static_cast<unsigned char>(in[i + 1])) &&
        isxdigit(static_cast<unsigned char>(in[i + 2]))) {
      out += static_cast<char>(strtol(in.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else {
      out += in[i];
    }
  }
  return out;
}

std::string base64(const std::string& in) {
  static const char kTable[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  size_t i = 0;
  for (; i + 2 < in.size(); i += 3) {
    const unsigned v = (static_cast<unsigned char>(in[i]) << 16) | (static_cast<unsigned char>(in[i + 1]) << 8) |
                       static_cast<unsigned char>(in[i + 2]);
    out += kTable[(v >> 18) & 63];
    out += kTable[(v >> 12) & 63];
    out += kTable[(v >> 6) & 63];
    out += kTable[v & 63];
  }
  if (i < in.size()) {
    unsigned v = static_cast<unsigned char>(in[i]) << 16;
    if (i + 1 < in.size()) v |= static_cast<unsigned char>(in[i + 1]) << 8;
    out += kTable[(v >> 18) & 63];
    out += kTable[(v >> 12) & 63];
    out += i + 1 < in.size() ? kTable[(v >> 6) & 63] : '=';
    out += '=';
  }
  return out;
}

bool parseUrl(const std::string& url, Url& out) {
  size_t rest;
  if (url.compare(0, 8, "https://") == 0) {
    out.tls = true;
    out.port = 443;
    rest = 8;
  } else if (url.compare(0, 7, "http://") == 0) {
    out.tls = false;
    out.port = 80;
    rest = 7;
  } else {
    return false;
  }
  const size_t slash = url.find_first_of("/?#", rest);
  std::string authority = url.substr(rest, slash == std::string::npos ? std::string::npos : slash - rest);
  const size_t at = authority.rfind('@');
  if (at != std::string::npos) {
    out.userinfo = percentDecode(authority.substr(0, at));
    authority.erase(0, at + 1);
  }
  const size_t colon = authority.rfind(':');
  if (colon != std::string::npos && authority.find(']') == std::string::npos) {
    out.port = atoi(authority.c_str() + colon + 1);
    authority.erase(colon);
  }
  out.host = authority;
  out.path = slash == std::string::npos ? "/" : url.substr(slash);
  const size_t hash = out.path.find('#');
  if (hash != std::string::npos) out.path.erase(hash);
  if (out.path.empty() || out.path[0] != '/') out.path.insert(0, "/");
  // Spaces are the one character catalogs hand out unescaped.
  for (size_t i = 0; (i = out.path.find(' ', i)) != std::string::npos;) out.path.replace(i, 1, "%20");
  return !out.host.empty() && out.port > 0 && out.port < 65536;
}

std::string resolveLocation(const Url& base, const std::string& location) {
  if (location.find("://") != std::string::npos) return location;
  const std::string origin =
      std::string(base.tls ? "https://" : "http://") + base.host +
      ((base.tls && base.port == 443) || (!base.tls && base.port == 80) ? "" : ":" + std::to_string(base.port));
  if (location.compare(0, 2, "//") == 0) return std::string(base.tls ? "https:" : "http:") + location;
  if (!location.empty() && location[0] == '/') return origin + location;
  std::string dir = base.path.substr(0, base.path.find('?'));
  dir.erase(dir.rfind('/') + 1);
  return origin + dir + location;
}

WOLFSSL_CTX* tlsContext(const char* caFile, int& err) {
  std::lock_guard<std::mutex> lock(g_tlsMutex);
  if (g_ctx && g_ctxCaFile == caFile) return g_ctx;
  if (g_ctx) {
    wolfSSL_CTX_free(g_ctx);
    g_ctx = nullptr;
  }
  wolfSSL_Init();
  WOLFSSL_CTX* ctx = wolfSSL_CTX_new(wolfSSLv23_client_method());
  if (!ctx) {
    setTlsError(-1, "TLS setup failed");
    err = VAACHAK_HTTP_ERR_TLS;
    return nullptr;
  }
  const int loaded = wolfSSL_CTX_load_verify_locations(ctx, caFile, nullptr);
  if (loaded != WOLFSSL_SUCCESS) {
    const bool missing = access(caFile, R_OK) != 0;
    setTlsError(loaded,
                std::string("Could not load the certificate list ") + caFile + ": " +
                    (missing ? std::string("file missing (errno ") + std::to_string(errno) + ")" : wolfReason(loaded)));
    wolfSSL_CTX_free(ctx);
    err = VAACHAK_HTTP_ERR_TLS;
    return nullptr;
  }
  wolfSSL_CTX_set_verify(ctx, WOLFSSL_VERIFY_PEER, nullptr);
  g_ctx = ctx;
  g_ctxCaFile = caFile;
  return g_ctx;
}

// One connection: a socket, optionally wrapped in TLS, with a small read
// buffer so headers and chunk sizes can be read line by line.
class Connection {
 public:
  ~Connection() { close(); }

  int open(const Url& url, const char* caFile, volatile int* cancel) {
    addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    const std::string port = std::to_string(url.port);
    const int gai = getaddrinfo(url.host.c_str(), port.c_str(), &hints, &found);
    if (gai != 0 || !found) {
      fprintf(stderr, "[ERR] [HTTP] Could not resolve %s (%d)\n", url.host.c_str(), gai);
      return VAACHAK_HTTP_ERR_DNS;
    }
    for (addrinfo* ai = found; ai && m_fd < 0; ai = ai->ai_next) {
      if (cancel && *cancel) break;
      const int fd = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
      if (fd < 0) continue;
      timeval tv;
      tv.tv_sec = kTimeoutSeconds;
      tv.tv_usec = 0;
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
      setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
      if (connect(fd, ai->ai_addr, ai->ai_addrlen) == 0) {
        m_fd = fd;
      } else {
        ::close(fd);
      }
    }
    freeaddrinfo(found);
    if (cancel && *cancel) return VAACHAK_HTTP_ERR_CANCELLED;
    if (m_fd < 0) {
      fprintf(stderr, "[ERR] [HTTP] Could not connect to %s:%d (errno %d)\n", url.host.c_str(), url.port, errno);
      return VAACHAK_HTTP_ERR_CONNECT;
    }
    if (!url.tls) return 0;

    int err = 0;
    WOLFSSL_CTX* ctx = tlsContext(caFile, err);
    if (!ctx) return err;
    m_ssl = wolfSSL_new(ctx);
    if (!m_ssl) {
      // wolfSSL_new seeds its random generator here (/dev/urandom).
      setTlsError(-1, "TLS session failed to start (random number source)");
      return VAACHAK_HTTP_ERR_TLS;
    }
    wolfSSL_UseSNI(m_ssl, WOLFSSL_SNI_HOST_NAME, url.host.data(), static_cast<unsigned short>(url.host.size()));
    wolfSSL_check_domain_name(m_ssl, url.host.c_str());
    wolfSSL_set_fd(m_ssl, m_fd);
    if (wolfSSL_connect(m_ssl) != WOLFSSL_SUCCESS) {
      const int code = wolfSSL_get_error(m_ssl, 0);
      setTlsError(code, "TLS handshake with " + url.host + " failed: " + wolfReason(code));
      return VAACHAK_HTTP_ERR_TLS;
    }
    return 0;
  }

  bool writeAll(const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
      const int n = m_ssl ? wolfSSL_write(m_ssl, data.data() + sent, static_cast<int>(data.size() - sent))
                          : static_cast<int>(send(m_fd, data.data() + sent, data.size() - sent, 0));
      if (n <= 0) return false;
      sent += static_cast<size_t>(n);
    }
    return true;
  }

  // Bytes available: from the buffer first, else one read from the wire.
  // Returns 0 at end of stream, negative on error.
  int read(char* out, int max) {
    if (m_pos < m_len) {
      const int n = m_len - m_pos < max ? m_len - m_pos : max;
      memcpy(out, m_buf + m_pos, static_cast<size_t>(n));
      m_pos += n;
      return n;
    }
    return rawRead(out, max);
  }

  // A line without its CRLF. False at end of stream or on error.
  bool readLine(std::string& line, size_t limit) {
    line.clear();
    while (line.size() < limit) {
      if (m_pos >= m_len) {
        m_pos = 0;
        m_len = rawRead(m_buf, sizeof(m_buf));
        if (m_len <= 0) {
          m_len = 0;
          return !line.empty();
        }
      }
      const char c = m_buf[m_pos++];
      if (c == '\n') {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        return true;
      }
      line += c;
    }
    return false;
  }

  void close() {
    if (m_ssl) {
      wolfSSL_free(m_ssl);
      m_ssl = nullptr;
    }
    if (m_fd >= 0) {
      ::close(m_fd);
      m_fd = -1;
    }
  }

 private:
  int rawRead(char* out, int max) {
    if (m_ssl) {
      const int n = wolfSSL_read(m_ssl, out, max);
      if (n > 0) return n;
      const int code = wolfSSL_get_error(m_ssl, n);
      // A peer that closes without close_notify is how many servers end a
      // Connection: close response.
      if (code == WOLFSSL_ERROR_ZERO_RETURN || code == SOCKET_PEER_CLOSED_E || code == SOCKET_ERROR_E) return 0;
      return -1;
    }
    const ssize_t n = recv(m_fd, out, static_cast<size_t>(max), 0);
    return n < 0 ? -1 : static_cast<int>(n);
  }

  int m_fd = -1;
  WOLFSSL* m_ssl = nullptr;
  char m_buf[4096];
  int m_pos = 0;
  int m_len = 0;
};

bool iequalsPrefix(const std::string& line, const char* name, std::string& value) {
  const size_t n = strlen(name);
  if (line.size() <= n || strncasecmp(line.c_str(), name, n) != 0 || line[n] != ':') return false;
  size_t start = n + 1;
  while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
  size_t end = line.size();
  while (end > start && (line[end - 1] == ' ' || line[end - 1] == '\t')) --end;
  value = line.substr(start, end - start);
  return true;
}

struct Progress {
  volatile int* cancel;
  long long* received;
  long long* total;
  long long limit = -1;  // most bytes to accept, -1 for any
  long long seen = 0;
};

int copyBody(Connection& conn, FILE* out, long long length, Progress& p) {
  char buf[8192];
  long long got = 0;
  while (length < 0 || got < length) {
    if (p.cancel && *p.cancel) return VAACHAK_HTTP_ERR_CANCELLED;
    int want = sizeof(buf);
    if (length >= 0 && length - got < want) want = static_cast<int>(length - got);
    const int n = conn.read(buf, want);
    if (n < 0) return VAACHAK_HTTP_ERR_IO;
    if (n == 0) return length < 0 ? 0 : VAACHAK_HTTP_ERR_PROTOCOL;
    p.seen += n;
    if (p.limit >= 0 && p.seen > p.limit) return VAACHAK_HTTP_ERR_WRITE;
    if (fwrite(buf, 1, static_cast<size_t>(n), out) != static_cast<size_t>(n)) return VAACHAK_HTTP_ERR_WRITE;
    got += n;
    if (p.received) *p.received += n;
  }
  return 0;
}

int copyChunked(Connection& conn, FILE* out, Progress& p) {
  std::string line;
  for (;;) {
    if (!conn.readLine(line, 1024)) return VAACHAK_HTTP_ERR_PROTOCOL;
    const long long size = strtoll(line.c_str(), nullptr, 16);
    if (size < 0) return VAACHAK_HTTP_ERR_PROTOCOL;
    if (size == 0) break;
    const int rc = copyBody(conn, out, size, p);
    if (rc != 0) return rc;
    if (!conn.readLine(line, 16)) return VAACHAK_HTTP_ERR_PROTOCOL;
  }
  // Trailers end with an empty line; a missing one is harmless.
  while (conn.readLine(line, kMaxHeaderBytes) && !line.empty()) {
  }
  return 0;
}

struct Response {
  int status = 0;
  std::string location;
  long long length = -1;
  bool chunked = false;
};

// Reads the status line and headers. Returns 0 or a VAACHAK_HTTP_ERR_* code.
int readHead(Connection& conn, const std::string& host, Response& out) {
  std::string line;
  if (!conn.readLine(line, kMaxHeaderBytes) || line.compare(0, 5, "HTTP/") != 0) {
    fprintf(stderr, "[ERR] [HTTP] No response from %s\n", host.c_str());
    return VAACHAK_HTTP_ERR_PROTOCOL;
  }
  const size_t space = line.find(' ');
  out.status = space == std::string::npos ? 0 : atoi(line.c_str() + space + 1);
  std::string value;
  size_t headerBytes = 0;
  while (conn.readLine(line, kMaxHeaderBytes) && !line.empty()) {
    headerBytes += line.size();
    if (headerBytes > kMaxHeaderBytes) return VAACHAK_HTTP_ERR_PROTOCOL;
    if (iequalsPrefix(line, "Location", value)) out.location = value;
    if (iequalsPrefix(line, "Content-Length", value)) out.length = atoll(value.c_str());
    if (iequalsPrefix(line, "Transfer-Encoding", value)) {
      for (size_t i = 0; i < value.size(); ++i) value[i] = static_cast<char>(tolower(value[i]));
      out.chunked = value.find("chunked") != std::string::npos;
    }
  }
  return 0;
}

// Writes the body to dest by way of dest.part, with the given permissions.
int saveBody(Connection& conn, const Response& response, const char* dest, mode_t mode, Progress& progress) {
  const std::string partPath = std::string(dest) + ".part";
  const int fd = open(partPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
  FILE* out = fd < 0 ? nullptr : fdopen(fd, "wb");
  if (fd >= 0 && !out) close(fd);
  if (!out) {
    fprintf(stderr, "[ERR] [HTTP] Could not write %s (errno %d)\n", partPath.c_str(), errno);
    return VAACHAK_HTTP_ERR_WRITE;
  }
  int rc = response.chunked ? copyChunked(conn, out, progress) : copyBody(conn, out, response.length, progress);
  if (fclose(out) != 0 && rc == 0) rc = VAACHAK_HTTP_ERR_WRITE;
  if (rc == 0 && rename(partPath.c_str(), dest) != 0) rc = VAACHAK_HTTP_ERR_WRITE;
  if (rc != 0) remove(partPath.c_str());
  return rc;
}

const char kUserAgent[] =
    "User-Agent: VaachakLeisure/1.0 (BlackBerry 10; https://github.com/vaachak-platform/vaachak-bbos10)\r\n";

std::string hostHeader(const Url& url) {
  const bool defaultPort = (url.tls && url.port == 443) || (!url.tls && url.port == 80);
  return "Host: " + url.host + (defaultPort ? "" : ":" + std::to_string(url.port)) + "\r\n";
}

}  // namespace

extern "C" int vaachak_http_tls_error(char* out, size_t out_size) {
  std::lock_guard<std::mutex> lock(g_tlsErrorMutex);
  if (out && out_size > 0) {
    const size_t n = g_tlsError.size() < out_size - 1 ? g_tlsError.size() : out_size - 1;
    memcpy(out, g_tlsError.data(), n);
    out[n] = '\0';
  }
  return g_tlsErrorCode;
}

extern "C" int vaachak_http_get(const char* url, const char* dest_path, const char* ca_file, volatile int* cancel,
                                long long* received, long long* total) {
  if (!url || !dest_path || !ca_file) return VAACHAK_HTTP_ERR_URL;
  if (received) *received = 0;
  if (total) *total = -1;
  Progress progress = {};
  progress.cancel = cancel;
  progress.received = received;
  progress.total = total;
  std::string current = url;
  // Credentials in the first URL (a personal OPDS catalog) go only to that
  // host, never to wherever it redirects.
  // The sign-in goes only to the same scheme, host and port it was given for.
  bool authTls = false;
  int authPort = 0;
  std::string authHost;
  std::string authHeader;

  for (int hop = 0; hop <= kMaxRedirects; ++hop) {
    Url parsed;
    if (!parseUrl(current, parsed)) {
      fprintf(stderr, "[ERR] [HTTP] Unsupported URL %s\n", current.c_str());
      return VAACHAK_HTTP_ERR_URL;
    }
    if (hop == 0 && !parsed.userinfo.empty()) {
      authHost = parsed.host;
      authTls = parsed.tls;
      authPort = parsed.port;
      authHeader = "Authorization: Basic " + base64(parsed.userinfo) + "\r\n";
    }
    Connection conn;
    int rc = conn.open(parsed, ca_file, cancel);
    if (rc != 0) return rc;
    const std::string request =
        "GET " + parsed.path + " HTTP/1.1\r\n" + hostHeader(parsed) + kUserAgent +
        (parsed.host == authHost && parsed.tls == authTls && parsed.port == authPort ? authHeader : std::string()) +
        "Accept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n";
    if (!conn.writeAll(request)) return VAACHAK_HTTP_ERR_IO;

    Response response;
    rc = readHead(conn, parsed.host, response);
    if (rc != 0) return rc;
    const int status = response.status;
    if (status >= 300 && status < 400 && status != 304 && !response.location.empty()) {
      current = resolveLocation(parsed, response.location);
      // Never follow a secure page to a plain-text one.
      if (parsed.tls && current.compare(0, 8, "https://") != 0) {
        fprintf(stderr, "[ERR] [HTTP] Refused a redirect from https to %s\n", current.c_str());
        return VAACHAK_HTTP_ERR_REDIRECTS;
      }
      continue;
    }
    if (status < 200) return VAACHAK_HTTP_ERR_PROTOCOL;
    if (total) *total = response.chunked ? -1 : response.length;

    // Owner read/write, others read: books land in the shared folder.
    rc = saveBody(conn, response, dest_path, 0644, progress);
    if (rc != 0) {
      if (rc != VAACHAK_HTTP_ERR_CANCELLED) fprintf(stderr, "[ERR] [HTTP] Download of %s failed (%d)\n", url, rc);
      return rc;
    }
    if (status != 200) fprintf(stderr, "[INF] [HTTP] %s answered %d\n", parsed.host.c_str(), status);
    return status;
  }
  fprintf(stderr, "[ERR] [HTTP] Too many redirects for %s\n", url);
  return VAACHAK_HTTP_ERR_REDIRECTS;
}

extern "C" int vaachak_http_request(const char* method, const char* url, const char* headers, const char* body,
                                    size_t body_size, const char* dest_path, const char* ca_file, long long max_bytes,
                                    volatile int* cancel) {
  if (!method || !url || !dest_path || !ca_file || (body_size > 0 && !body)) return VAACHAK_HTTP_ERR_URL;
  const std::string verb = method;
  Url parsed;
  if ((verb != "GET" && verb != "POST") || !parseUrl(url, parsed) || !parsed.tls || !parsed.userinfo.empty()) {
    fprintf(stderr, "[ERR] [HTTP] Refused a request that is not plain https\n");
    return VAACHAK_HTTP_ERR_URL;
  }
  Connection conn;
  int rc = conn.open(parsed, ca_file, cancel);
  if (rc != 0) return rc;
  std::string request = verb + " " + parsed.path + " HTTP/1.1\r\n" + hostHeader(parsed) + kUserAgent +
                        "Accept: */*\r\nAccept-Encoding: identity\r\nConnection: close\r\n";
  if (headers) request += headers;
  if (verb == "POST") request += "Content-Length: " + std::to_string(body_size) + "\r\n";
  request += "\r\n";
  if (body_size > 0) request.append(body, body_size);
  if (!conn.writeAll(request)) return VAACHAK_HTTP_ERR_IO;
  Response response;
  rc = readHead(conn, parsed.host, response);
  if (rc != 0) return rc;
  if (response.status < 200) return VAACHAK_HTTP_ERR_PROTOCOL;
  Progress progress = {};
  progress.cancel = cancel;
  progress.limit = max_bytes;
  // Private to the app: answers quote the book.
  rc = saveBody(conn, response, dest_path, 0600, progress);
  if (rc != 0) return rc;
  if (response.status != 200) {
    fprintf(stderr, "[INF] [HTTP] %s answered %d\n", parsed.host.c_str(), response.status);
  }
  return response.status;
}
