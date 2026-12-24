// File: net.cpp -- see net.h. PROJECT: dpx_cyd_wled_remote
#include "net.h"
#include "platform.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef ESP_PLATFORM
#include <lwip/sockets.h>
#define sock_close ::lwip_close
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#define sock_close ::close
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

static const uint32_t CONNECT_MS = 4000, REPLY_MS = 6000, WS_PING_MS = 8000, WS_DEAD_MS = 20000;

// ─── Tcp ────────────────────────────────────────────────────────────────────────
bool Tcp::open(const std::string &hp) {
  close();
  size_t c = hp.find(':');
  sockaddr_in a; memset(&a, 0, sizeof a);
  a.sin_family = AF_INET;
  a.sin_port = htons(c == std::string::npos ? 80 : atoi(hp.c_str() + c + 1));
  a.sin_addr.s_addr = inet_addr(hp.substr(0, c).c_str());
  st_ = FAILED;
  if (a.sin_addr.s_addr == INADDR_NONE) return false;
  fd_ = socket(AF_INET, SOCK_STREAM, 0);
  if (fd_ < 0) return false;
  fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL, 0) | O_NONBLOCK);
  int one = 1; setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);   // sliders want latency
  if (::connect(fd_, (sockaddr *)&a, sizeof a) && errno != EINPROGRESS) { close(); st_ = FAILED; return false; }
  st_ = CONNECTING; t0_ = plat::ms();
  return true;
}
Tcp::State Tcp::poll() {
  if (st_ == CONNECTING) {
    fd_set w; FD_ZERO(&w); FD_SET(fd_, &w); timeval tv = {0, 0};
    if (select(fd_ + 1, 0, &w, 0, &tv) > 0) {
      int e = 0; socklen_t l = sizeof e; getsockopt(fd_, SOL_SOCKET, SO_ERROR, &e, &l);
      if (e) { close(); st_ = FAILED; } else st_ = OPEN;
    } else if (plat::ms() - t0_ > CONNECT_MS) { close(); st_ = FAILED; }
  }
  if (st_ == OPEN && !out_.empty()) {
    int n = ::send(fd_, out_.data(), out_.size(), MSG_NOSIGNAL);
    if (n > 0) out_.erase(0, n);
    else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) { close(); st_ = FAILED; }
  }
  return st_;
}
int Tcp::recv(uint8_t *p, size_t cap) {
  if (st_ != OPEN) return st_ == FAILED ? -1 : 0;
  int n = ::recv(fd_, p, cap, 0);
  if (n > 0) return n;
  if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) return 0;
  return -1;
}
void Tcp::close() { if (fd_ >= 0) sock_close(fd_); fd_ = -1; st_ = IDLE; out_.clear(); }

// ─── Http ───────────────────────────────────────────────────────────────────────
void Http::request(const std::string &h, const std::string &p, const std::string &b, HttpSink *s, int r) {
  Job j = {h, p, b, s, r, 0}; q_.push_back(j);
}
void Http::cancelAll() {
  tcp_.close();
  if (active_) { active_ = false; delete job_.sink; }
  while (!q_.empty()) { delete q_.front().sink; q_.pop_front(); }
}
void Http::start() {
  job_ = q_.front(); q_.pop_front(); active_ = true;
  head_.clear(); line_.clear(); inBody_ = chunked_ = sent_ = false; left_ = -1; status_ = 0; chunkSt_ = 0; t0_ = plat::ms();
  if (!tcp_.open(job_.host)) finish(false);
}
void Http::finish(bool ok) {
  tcp_.close(); active_ = false;
  // Retry only if the sink saw nothing: WLED answers 503 while its JSON buffer is
  // busy, which happens routinely when several clients ask at once.
  if (!ok && !inBody_ && job_.retries > 0) {
    job_.retries--; job_.notBefore = plat::ms() + 350; q_.push_front(job_); return;
  }
  HttpSink *s = job_.sink; job_.sink = 0;
  s->done(ok); delete s;
}
bool Http::parseHead() {
  size_t e = head_.find("\r\n\r\n");
  if (e == std::string::npos) return head_.size() < 4096;
  status_ = head_.size() > 12 ? atoi(head_.c_str() + 9) : 0;
  if (status_ != 200) return false;
  for (size_t i = head_.find("\r\n"); i < e; i = head_.find("\r\n", i + 2)) {
    const char *l = head_.c_str() + i + 2;
    if (!strncasecmp(l, "Content-Length:", 15)) left_ = atol(l + 15);
    if (!strncasecmp(l, "Transfer-Encoding: chunked", 26)) chunked_ = true;
  }
  inBody_ = true;
  std::string rest = head_.substr(e + 4); head_.clear();
  if (!chunked_ && left_ == 0) { finish(true); return true; }
  return rest.empty() || body(rest.data(), rest.size());
}
// Returns false on a protocol error. May call finish().
bool Http::body(const char *p, size_t n) {
  if (!chunked_) {
    if (left_ >= 0 && (long)n > left_) n = left_;
    job_.sink->data(p, n);
    if (left_ >= 0 && !(left_ -= n)) finish(true);
    return true;
  }
  while (n && active_) {
    if (chunkSt_ == 1) {                            // chunk payload
      size_t k = (long)n < left_ ? n : left_;
      job_.sink->data(p, k); p += k; n -= k; left_ -= k;
      if (!left_) chunkSt_ = 2;
    } else {                                        // 0: size line, 2: CRLF after payload
      char c = *p++; n--;
      if (c != '\n') { if (c != '\r') line_ += c; if (line_.size() > 32) return false; continue; }
      if (chunkSt_ == 2) { chunkSt_ = 0; line_.clear(); continue; }
      left_ = strtol(line_.c_str(), 0, 16); line_.clear();
      if (left_ <= 0) { finish(true); return true; }
      chunkSt_ = 1;
    }
  }
  return true;
}
void Http::poll() {
  if (!active_) {
    if (q_.empty() || (int32_t)(plat::ms() - q_.front().notBefore) < 0) return;
    start(); if (!active_) return;
  }
  Tcp::State s = tcp_.poll();
  if (s == Tcp::FAILED) { finish(false); return; }
  if (s != Tcp::OPEN) return;
  if (!sent_) {
    char cl[96] = "";
    if (!job_.body.empty()) snprintf(cl, sizeof cl, "Content-Type: application/json\r\nContent-Length: %u\r\n", (unsigned)job_.body.size());
    std::string r = (job_.body.empty() ? "GET " : "POST ") + job_.path + " HTTP/1.1\r\nHost: " + job_.host +
                    "\r\nConnection: close\r\n" + cl + "\r\n" + job_.body;
    tcp_.send(r.data(), r.size()); sent_ = true; t0_ = plat::ms(); tcp_.poll();
  }
  // Bounded work per poll keeps the UI at frame rate during a big download.
  static uint8_t buf[1460];
  for (int i = 0; i < 3 && active_; i++) {
    int n = tcp_.recv(buf, sizeof buf);
    if (n == 0) break;
    if (n < 0) { finish(inBody_ && !chunked_ && left_ < 0); return; }
    t0_ = plat::ms();
    bool ok;
    if (inBody_) ok = body((char *)buf, n); else { head_.append((char *)buf, n); ok = parseHead(); }
    if (!ok && active_) { finish(false); return; }
  }
  if (active_ && plat::ms() - t0_ > REPLY_MS) finish(false);
}

// ─── WebSocket ──────────────────────────────────────────────────────────────────
void WsClient::connect(const std::string &h) {
  disconnect(); host_ = h; t0_ = plat::ms(); st_ = HANDSHAKE;
  if (!tcp_.open(h)) { fail("bad address"); return; }
  // Fixed key: it only defends against confused HTTP caches, and there are none here.
  std::string r = "GET /ws HTTP/1.1\r\nHost: " + h + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                  "Sec-WebSocket-Key: ZHB4X2N5ZF93bGVkX3JtdA==\r\nSec-WebSocket-Version: 13\r\n\r\n";
  tcp_.send(r.data(), r.size());
}
void WsClient::disconnect() { tcp_.close(); st_ = DOWN; std::string().swap(rx_); std::string().swap(msg_); msgOp_ = 0; }
void WsClient::fail(const char *why) {
  if (st_ == UP) plat::log("[WS] lost %s: %s", host_.c_str(), why);
  disconnect(); l_->wsClosed();
}
static void sendFrame(Tcp &t, int op, const char *p, size_t n) {
  uint8_t h[8]; int k = 2;
  h[0] = 0x80 | op;
  if (n < 126) h[1] = 0x80 | n; else { h[1] = 0x80 | 126; h[2] = n >> 8; h[3] = n & 255; k = 4; }
  uint32_t m = plat::ms() * 2654435761u ^ 0x5bd1e995; uint8_t mask[4]; memcpy(mask, &m, 4);
  memcpy(h + k, mask, 4); t.send(h, k + 4);
  std::string b(p, n); for (size_t i = 0; i < n; i++) b[i] ^= mask[i & 3];
  t.send(b.data(), n);
}
bool WsClient::sendText(const std::string &s) {
  // Over one TCP segment WLED sees a split frame and answers error 9; nothing we
  // build gets near that, and a stuffed queue means the light has gone away.
  if (st_ != UP || s.size() > 1400 || tcp_.queued() > 4096) return false;
  sendFrame(tcp_, 1, s.data(), s.size()); tcp_.poll();
  return true;
}
void WsClient::frame(int op, const char *p, size_t n) {
  if (op == 1) l_->wsText(p, n); else if (op == 2) l_->wsBinary((const uint8_t *)p, n);
}
// Consume every complete frame in rx_. False = connection was torn down.
bool WsClient::frames() {
  size_t pos = 0;
  while (rx_.size() - pos >= 2) {
    const uint8_t *b = (const uint8_t *)rx_.data() + pos; size_t avail = rx_.size() - pos, h = 2;
    uint32_t len = b[1] & 127; bool masked = b[1] & 128, fin = b[0] & 128; int op = b[0] & 15;
    if (len == 126) { if (avail < 4) break; len = b[2] << 8 | b[3]; h = 4; }
    else if (len == 127) { if (avail < 10) break; if (b[2] | b[3] | b[4] | b[5]) { fail("frame too big"); return false; }
                           len = (uint32_t)b[6] << 24 | b[7] << 16 | b[8] << 8 | b[9]; h = 10; }
    if (masked || len > MAX_MSG) { fail(masked ? "masked frame" : "frame too big"); return false; }
    if (avail < h + len) break;
    const char *p = (const char *)b + h; pos += h + len;
    if (op == 8) { fail("closed by light"); return false; }
    if (op == 9) { sendFrame(tcp_, 10, p, len < 125 ? len : 125); continue; }
    if (op == 10) continue;
    if (fin && op) { frame(op, p, len); if (st_ != UP) return false; continue; }
    if (op) { msg_.clear(); msgOp_ = op; }
    if (msg_.size() + len > MAX_MSG) { fail("message too big"); return false; }
    msg_.append(p, len);
    if (fin) { std::string m; m.swap(msg_); frame(msgOp_, m.data(), m.size()); if (st_ != UP) return false; }
  }
  rx_.erase(0, pos);
  return true;
}
void WsClient::poll() {
  if (st_ == DOWN) return;
  Tcp::State s = tcp_.poll();
  if (s == Tcp::FAILED) { fail("connect failed"); return; }
  const uint32_t now = plat::ms();
  if (s == Tcp::OPEN) {
    static uint8_t buf[1460];
    for (int i = 0; i < 4; i++) {
      int n = tcp_.recv(buf, sizeof buf);
      if (n == 0) break;
      if (n < 0) { fail("connection dropped"); return; }
      rx_.append((char *)buf, n); lastRx_ = now;
      if (st_ == HANDSHAKE) {
        size_t e = rx_.find("\r\n\r\n");
        if (e == std::string::npos) { if (rx_.size() > 2048) { fail("bad handshake"); return; } continue; }
        if (rx_.compare(0, 12, "HTTP/1.1 101")) { fail("not a WLED websocket"); return; }
        rx_.erase(0, e + 4); st_ = UP; lastPing_ = now; l_->wsOpen();
        if (st_ != UP) return;
      }
      if (!frames()) return;
    }
  }
  if (st_ == HANDSHAKE) { if (now - t0_ > CONNECT_MS + 1000) fail("handshake timeout"); return; }
  if (now - lastRx_ > WS_DEAD_MS) { fail("silent"); return; }
  // WLED's own app-level heartbeat: "p" -> "pong". Protocol pings go unanswered there.
  if (now - lastRx_ > WS_PING_MS && now - lastPing_ > WS_PING_MS) { lastPing_ = now; sendText("ping"); }
}

// ─── Beacons ────────────────────────────────────────────────────────────────────
bool BeaconListener::begin() {
  end();
  fd_ = socket(AF_INET, SOCK_DGRAM, 0);
  if (fd_ < 0) return false;
  int one = 1; setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(65506); a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(fd_, (sockaddr *)&a, sizeof a)) { end(); return false; }
  fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL, 0) | O_NONBLOCK);
  return true;
}
void BeaconListener::end() { if (fd_ >= 0) sock_close(fd_); fd_ = -1; }
bool BeaconListener::poll(Beacon &b) {
  if (fd_ < 0) return false;
  uint8_t d[64]; int n = ::recv(fd_, d, sizeof d, 0);
  if (n < 40 || d[0] != 255 || d[1] != 1) return false;
  char ip[16]; snprintf(ip, sizeof ip, "%d.%d.%d.%d", d[2], d[3], d[4], d[5]);
  char nm[33]; memcpy(nm, d + 6, 32); nm[32] = 0;
  b.ip = ip; b.name = nm; b.on = d[38] & 0x80;
  return true;
}
