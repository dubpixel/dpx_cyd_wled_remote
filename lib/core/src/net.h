// ================================================================================
// CORE - Networking
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         net.h
// Purpose:      Non-blocking HTTP client, WebSocket client and WLED beacon listener
//               on plain BSD sockets. lwIP and Linux both speak those, so the exact
//               code that runs on the CYD is what the simulator tests.
// Dependencies: platform.h (clock + log)
//
// Nothing here ever blocks: a light that vanished mid-request costs a timeout in
// the background, not a frozen touchscreen.
// ================================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>
#include <deque>

class Tcp {
 public:
  enum State { IDLE, CONNECTING, OPEN, FAILED };
  Tcp() : fd_(-1), st_(IDLE), t0_(0) {}
  ~Tcp() { close(); }
  bool open(const std::string &hostPort);          // "192.168.1.40" or "ip:port"
  State poll();                                    // advances connecting, flushes output
  void send(const void *p, size_t n) { out_.append((const char *)p, n); }
  int  recv(uint8_t *p, size_t cap);               // >0 bytes, 0 nothing yet, -1 closed
  void close();
  size_t queued() const { return out_.size(); }
 private:
  int fd_; State st_; uint32_t t0_; std::string out_;
};

// Receives a response body in arrival order.
class HttpSink {
 public:
  virtual ~HttpSink() {}
  virtual void data(const char *p, size_t n) = 0;
  virtual void done(bool ok) = 0;                  // exactly once per request
};

// One request at a time, FIFO. Handles Content-Length, chunked and close-delimited.
class Http {
 public:
  Http() : active_(false), t0_(0) {}
  ~Http() { cancelAll(); }
  // Empty body = GET, otherwise POST as JSON. Takes ownership of sink.
  void request(const std::string &host, const std::string &path, const std::string &body, HttpSink *sink, int retries = 2);
  void poll();
  void cancelAll();
  bool busy() const { return active_ || !q_.empty(); }
  size_t pending() const { return q_.size() + (active_ ? 1 : 0); }
 private:
  struct Job { std::string host, path, body; HttpSink *sink; int retries; uint32_t notBefore; };
  std::deque<Job> q_; Job job_; bool active_; Tcp tcp_; uint32_t t0_;
  std::string head_; bool inBody_, chunked_, sent_; long left_; int status_; std::string line_; int chunkSt_;
  void start(); void finish(bool ok); bool parseHead(); bool body(const char *p, size_t n);
};

class WsClient {
 public:
  class Listener { public: virtual ~Listener() {}
    virtual void wsOpen() = 0; virtual void wsText(const char *p, size_t n) = 0;
    virtual void wsBinary(const uint8_t *p, size_t n) = 0; virtual void wsClosed() = 0; };
  enum State { DOWN, HANDSHAKE, UP };
  static const size_t MAX_MSG = 24 * 1024;         // a 32-segment state is ~12 KB
  explicit WsClient(Listener *l) : l_(l), st_(DOWN), lastRx_(0), lastPing_(0) {}
  void connect(const std::string &hostPort);
  void disconnect();                               // silent, no wsClosed()
  void poll();
  bool sendText(const std::string &s);
  State state() const { return st_; }
  uint32_t lastRx() const { return lastRx_; }
 private:
  Listener *l_; Tcp tcp_; State st_; uint32_t lastRx_, lastPing_, t0_; std::string host_;
  std::string rx_, msg_; int msgOp_;
  void fail(const char *why); bool frames(); void frame(int op, const char *p, size_t n);
};

// WLED instances announce themselves every 30 s with a 44-byte UDP broadcast on
// port 65506. Listening costs nothing and works on networks that eat multicast.
class BeaconListener {
 public:
  struct Beacon { std::string ip, name; bool on; };
  BeaconListener() : fd_(-1) {}
  bool begin(); void end();
  bool poll(Beacon &b);
 private: int fd_;
};
