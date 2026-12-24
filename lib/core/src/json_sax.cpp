// File: json_sax.cpp -- see json_sax.h. PROJECT: dpx_cyd_wled_remote
#include "json_sax.h"
#include <stdlib.h>

void JsonSax::reset() {
  memset(lv_, 0, sizeof lv_);
  len_ = depth_ = 0; cp_ = hi_ = 0; hexn_ = 0; st_ = VAL; bad_ = complete_ = isKey_ = false;
}
void JsonSax::popped() { if (!depth_) complete_ = true; st_ = AFTER; }

void JsonSax::putCp(uint32_t cp) {
  if (cp < 0x80) put((char)cp);
  else if (cp < 0x800) { put(0xC0 | cp >> 6); put(0x80 | (cp & 63)); }
  else if (cp < 0x10000) { put(0xE0 | cp >> 12); put(0x80 | (cp >> 6 & 63)); put(0x80 | (cp & 63)); }
  else { put(0xF0 | cp >> 18); put(0x80 | (cp >> 12 & 63)); put(0x80 | (cp >> 6 & 63)); put(0x80 | (cp & 63)); }
}

bool JsonSax::finishToken() {
  buf_[len_] = 0;
  const char *b = buf_;
  if (!strcmp(b, "true")) value(BOOL, b, 1);
  else if (!strcmp(b, "false")) value(BOOL, b, 0);
  else if (!strcmp(b, "null")) value(NUL, b, 0);
  else { char *e; double d = strtod(b, &e); if (e == b || *e) return false;
         value(NUM, b, d > 2147483647. ? 2147483647L : d < -2147483647. ? -2147483647L : (long)d); }
  popped();
  return true;
}

bool JsonSax::step(char c) {
  const bool ws = c == ' ' || c == '\n' || c == '\r' || c == '\t';
  switch (st_) {
    case INSTR:
      if (c == '\\') { st_ = ESC; return true; }
      if (c != '"') { put(c); return true; }
      buf_[len_] = 0;
      if (isKey_) { int n = len_ < MAX_KEY - 1 ? len_ : MAX_KEY - 1; memcpy(lv_[depth_ - 1].key, buf_, n); lv_[depth_ - 1].key[n] = 0; st_ = COLON; }
      else { value(STR, buf_, 0); popped(); }
      return true;
    case ESC:
      st_ = INSTR;
      switch (c) {
        case 'n': put('\n'); break; case 't': put('\t'); break; case 'r': put('\r'); break;
        case 'b': case 'f': put(' '); break;
        case 'u': st_ = HEX4; hexn_ = 0; cp_ = 0; break;
        case '"': case '\\': case '/': put(c); break;
        default: return false;
      }
      return true;
    case HEX4: {
      int v = c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1;
      if (v < 0) return false;
      cp_ = cp_ << 4 | v;
      if (++hexn_ < 4) return true;
      st_ = INSTR;
      if (cp_ >= 0xD800 && cp_ < 0xDC00) hi_ = cp_;
      else { putCp(cp_ >= 0xDC00 && cp_ < 0xE000 && hi_ ? 0x10000 + ((hi_ - 0xD800) << 10) + (cp_ - 0xDC00) : cp_); hi_ = 0; }
      return true;
    }
    case TOKEN:
      if (ws || c == ',' || c == '}' || c == ']') { if (!finishToken()) return false; return step(c); }
      if (len_ > 40) return false;
      put(c); return true;
    default: break;
  }
  if (ws) return true;
  switch (st_) {
    case FIRST:                                    // just after '[': value or ']'
      if (c == ']') { depth_--; end(true); popped(); return true; }
      // fall through
    case VAL:
      if (complete_) return false;
      len_ = 0;
      if (c == '"') { isKey_ = false; st_ = INSTR; return true; }
      if (c == '{' || c == '[') {
        if (depth_ >= MAX_DEPTH) return false;
        begin(c == '[');
        Level &l = lv_[depth_++]; l.key[0] = 0; l.idx = 0; l.arr = c == '[';
        st_ = l.arr ? FIRST : KEY1;
        return true;
      }
      if (c == '-' || (c >= '0' && c <= '9') || c == 't' || c == 'f' || c == 'n') { put(c); st_ = TOKEN; return true; }
      return false;
    case KEY1:
      if (c == '}') { depth_--; end(false); popped(); return true; }
      // fall through
    case KEY:
      if (c != '"') return false;
      len_ = 0; isKey_ = true; st_ = INSTR; return true;
    case COLON:
      if (c != ':') return false;
      st_ = VAL; return true;
    case AFTER: {
      if (!depth_) return false;                   // trailing garbage
      Level &l = lv_[depth_ - 1];
      if (c == ',') { l.idx++; st_ = l.arr ? VAL : KEY; return true; }
      if (c != (l.arr ? ']' : '}')) return false;
      bool a = l.arr; depth_--; end(a); popped(); return true;
    }
    default: return false;
  }
}

bool JsonSax::feed(const char *p, size_t n) {
  while (n-- && !bad_) if (!step(*p++)) bad_ = true;
  return !bad_;
}
