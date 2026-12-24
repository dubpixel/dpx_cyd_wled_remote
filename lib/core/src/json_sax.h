// ================================================================================
// CORE - Streaming JSON reader
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         json_sax.h
// Purpose:      Parse JSON of ANY size in constant memory, fed in whatever chunks
//               the socket hands us. WLED's presets.json can pass 100 KB; a DOM
//               parser would need several times that and we have ~200 KB total.
// Dependencies: none
//
// Subclass, override value()/begin()/end(). Inside a callback, depth() is the number
// of open containers and key(i)/index(i) give the path: for {"seg":[{"fx":9}]} the
// value 9 arrives with depth()==3, key(0)=="seg", index(1)==0, key(2)=="fx".
// ================================================================================
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

class JsonSax {
 public:
  enum Type { STR, NUM, BOOL, NUL };
  static const int MAX_DEPTH = 12, MAX_KEY = 24, MAX_STR = 256;
  JsonSax() { reset(); }
  virtual ~JsonSax() {}
  void reset();
  bool feed(const char *p, size_t n);              // false once the input is broken
  bool ok() const { return !bad_; }
  bool done() const { return !bad_ && complete_; } // one whole top-level value seen

  int  depth() const { return depth_; }
  const char *key(int i) const { return i >= 0 && i < depth_ && i < MAX_DEPTH ? lv_[i].key : ""; }
  int  index(int i) const { return i >= 0 && i < depth_ && i < MAX_DEPTH ? lv_[i].idx : -1; }
  bool is(int i, const char *k) const { return !strcmp(key(i), k); }

 protected:
  // s is the string / raw token; n its number (BOOL: 0 or 1, NUL and STR: 0).
  virtual void value(Type t, const char *s, long n) = 0;
  virtual void begin(bool array) { (void)array; }  // called before depth() grows
  virtual void end(bool array) { (void)array; }    // called after depth() shrinks

 private:
  struct Level { char key[MAX_KEY]; int16_t idx; bool arr; } lv_[MAX_DEPTH];
  enum St : uint8_t { VAL, FIRST, KEY, KEY1, COLON, AFTER, INSTR, ESC, HEX4, TOKEN };
  char  buf_[MAX_STR]; int len_, depth_; uint32_t cp_, hi_; uint8_t hexn_;
  St st_; bool bad_, complete_, isKey_;
  void put(char c) { if (len_ < MAX_STR - 1) buf_[len_++] = c; }
  void putCp(uint32_t cp);
  bool step(char c);
  bool finishToken();
  void popped();
};
