#include "core/text/text.h"

namespace font {
const Glyph* Face::find(uint32_t code) const {
  int lo = 0, hi = count - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    if (glyphs[mid].code == code) return &glyphs[mid];
    if (glyphs[mid].code < code) lo = mid + 1;
    else hi = mid - 1;
  }
  return nullptr;
}
}  // namespace font

namespace text {

uint32_t next(std::string_view s, size_t& at) {
  const uint8_t b = uint8_t(s[at++]);
  if (b < 0x80) return b;
  const int more = b >= 0xF0 && b < 0xF5 ? 3 : b >= 0xE0 && b < 0xF0 ? 2 : b >= 0xC2 && b < 0xE0 ? 1 : 0;
  if (!more || at + size_t(more) > s.size()) return 0xFFFD;
  uint32_t code = b & (0x3Fu >> more);
  for (int i = 0; i < more; i++) {
    const uint8_t c = uint8_t(s[at + size_t(i)]);
    if ((c & 0xC0) != 0x80) return 0xFFFD;
    code = code << 6 | (c & 0x3F);
  }
  static const uint32_t least[] = {0, 0x80, 0x800, 0x10000};
  if (code < least[more] || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000)) return 0xFFFD;
  at += size_t(more);
  return code;
}

void append(std::string& out, uint32_t c) {
  if (c < 0x80) out += char(c);
  else if (c < 0x800) out += char(0xC0 | c >> 6), out += char(0x80 | (c & 0x3F));
  else if (c < 0x10000) out += char(0xE0 | c >> 12), out += char(0x80 | (c >> 6 & 0x3F)), out += char(0x80 | (c & 0x3F));
  else out += char(0xF0 | c >> 18), out += char(0x80 | (c >> 12 & 0x3F)), out += char(0x80 | (c >> 6 & 0x3F)), out += char(0x80 | (c & 0x3F));
}

static bool invisible(uint32_t c) {
  return c < 0x20 || (c >= 0x7F && c < 0xA0) || c == 0xAD || (c >= 0x300 && c < 0x370) ||
         (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x2064) ||
         (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF;
}

const font::Glyph* glyph(const font::Face& f, uint32_t c) {
  if (c == '\t') c = ' ';
  if (invisible(c)) return nullptr;
  if (const font::Glyph* g = f.find(c)) return g;
  if (const font::Glyph* g = f.more ? f.more->find(c) : nullptr) return g;
  if (c == 0xA0 || (c >= 0x2000 && c <= 0x200A) || c == 0x202F ) return f.find(' ');
  if (c == 0x2010 || c == 0x2011 || c == 0x2012 || c == 0x2212) return f.find('-');
  if (c == 0x2032) return f.find('\'');
  if (c == 0x2033) return f.find('"');
  return f.find(0xA4) ? f.find(0xA4) : f.find('?');  // one stand-in sign, so the layout stays intact
}

int width(std::string_view s, const font::Face& f) {
  int w = 0;
  for (size_t at = 0; at < s.size();)
    if (const font::Glyph* g = glyph(f, next(s, at))) w += f.advance(g);
  return w;
}

std::string fit(std::string_view s, const font::Face& f, int max) {
  int w = 0;
  const int dots = width("...", f);
  size_t keep = 0;  // the longest beginning that leaves room for the dots
  for (size_t at = 0; at < s.size();) {
    if (const font::Glyph* g = glyph(f, next(s, at))) w += f.advance(g);
    if (w + dots <= max) keep = at;
    if (w > max) {
      while (keep && s[keep - 1] == ' ') keep--;
      return dots <= max ? std::string(s.substr(0, keep)) + "..." : std::string();
    }
  }
  return std::string(s);
}

std::string upper(std::string_view s) {
  std::string out;
  for (size_t at = 0; at < s.size();) {
    uint32_t c = next(s, at);
    if (c == 0xDF) { out += "SS"; continue; }          // the capital form is rare and not in every font
    if ((c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7)) c -= 32;
    append(out, c);
  }
  return out;
}

std::string_view clip(std::string_view s, size_t bytes) {
  if (s.size() <= bytes) return s;
  while (bytes && (uint8_t(s[bytes]) & 0xC0) == 0x80) bytes--;
  return s.substr(0, bytes);
}

// Japanese has no spaces: a line may end between any two of its characters, except before and after these (the common part
// of JIS X 4051: closing brackets, full stops and small kana do not begin a line, opening brackets do not end one).
static bool dense(uint32_t c) { return (c >= 0x3000 && c < 0xA000) || (c >= 0xF900 && c < 0xFB00) || (c >= 0xFF00 && c < 0xFFF0); }
static bool among(uint32_t c, std::string_view list) {
  for (size_t at = 0; at < list.size();) if (next(list, at) == c) return true;
  return false;
}
static bool mayPart(uint32_t before, uint32_t after) {
  if (!dense(before) && !dense(after)) return false;
  return !among(after, "、。，．・：；？！゛゜ヽヾゝゞ々ー’”）〕］｝〉》」』】ぁぃぅぇぉっゃゅょゎァィゥェォッャュョヮヵヶ,.:;?!)]}%… ") &&
         !among(before, "‘“（〔［｛〈《「『【([{ ");
}

bool splitsWord(std::string_view s, const std::vector<Line>& lines) {
  for (size_t i = 0; i + 1 < lines.size(); i++) {
    const size_t e = lines[i].start + lines[i].length;
    if (!lines[i].length || lines[i + 1].start != e || e >= s.size() || s[e] == ' ') continue;
    size_t before = e - 1, after = e;
    while (before > lines[i].start && (uint8_t(s[before]) & 0xC0) == 0x80) before--;
    const uint32_t a = next(s, before);
    if (!mayPart(a, next(s, after))) return true;
  }
  return false;
}

std::vector<Line> wrap(std::string_view s, const font::Face& f, int max, size_t from, size_t limit) {
  std::vector<Line> out;
  size_t at = from;
  while (at < s.size() && out.size() < limit) {
    const size_t start = at;
    size_t end = at, resume = at;  // end of the last whole word, and where the next line begins
    bool haveWord = false;
    int w = 0;
    uint32_t last = 0;
    for (;;) {
      if (at >= s.size()) { end = resume = at; break; }
      const size_t before = at;
      const uint32_t c = next(s, at);
      if (c == '\n') { end = before; resume = at; break; }
      if (c == ' ' && before > start && s[before - 1] != ' ') { end = before; haveWord = true; }
      if (c == ' ') resume = at;
      if (last && mayPart(last, c)) end = resume = before, haveWord = true;
      last = c;
      const font::Glyph* g = glyph(f, c);
      w += g ? f.advance(g) : 0;
      if (w > max && c != ' ') {
        if (!haveWord) { end = resume = before > start ? before : at; }
        break;
      }
    }
    at = resume;
    if (end > start && s[end - 1] == '\r') end--;
    out.push_back({uint32_t(start), uint32_t(end - start)});
  }
  return out;
}

}  // namespace text
