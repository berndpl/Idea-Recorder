#include "tests/support/card_check.h"

#include <algorithm>
#include <cstring>

namespace cardtest {
namespace {

uint32_t u16(const uint8_t* p) { return uint32_t(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) { return u16(p) | u16(p + 2) << 16; }
void w16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v), p[1] = uint8_t(v >> 8); }
void w32(uint8_t* p, uint32_t v) { w16(p, v), w16(p + 2, v >> 16); }
constexpr uint32_t kEnd = 0x0FFFFFF8;

struct Volume {
  uint32_t start = 0, perCluster = 0, fat = 0, fatSize = 0, data = 0, root = 0, clusters = 0;
  explicit Volume(const sim::Image& i) {
    const uint8_t* b = i.at(0);
    if (b[0] != 0xEB) start = u32(b + 446 + 8), b = i.at(start);
    if (u16(b + 510) != 0xAA55 || !b[13]) return;
    perCluster = b[13], fat = start + u16(b + 14), fatSize = u32(b + 36), data = fat + 2 * fatSize, root = u32(b + 44);
    clusters = (u32(b + 32) - (data - start)) / perCluster;
  }
  uint32_t link(const sim::Image& i, uint32_t c) const { return u32(i.at(fat + c / 128) + c % 128 * 4) & 0x0FFFFFFF; }
  void setLink(sim::Image& i, uint32_t c, uint32_t v) const {
    for (uint32_t copy = 0; copy < 2; copy++) {
      sim::Sector s;
      const uint32_t at = fat + copy * fatSize + c / 128;
      std::memcpy(s.data(), i.at(at), s.size());
      w32(&s[c % 128 * 4], v);
      i.set(at, s.data());
    }
  }
  uint32_t sector(uint32_t c) const { return data + (c - 2) * perCluster; }
  bool good(uint32_t c) const { return c >= 2 && c < clusters + 2; }
};

struct Entry { std::string name; uint32_t first, size; bool folder; std::vector<std::pair<uint32_t, uint32_t>> places; };

std::vector<uint32_t> chain(const sim::Image& i, const Volume& v, uint32_t c, const std::string& path, std::vector<uint8_t>* used, Report* r) {
  std::vector<uint32_t> out;
  while (c) {
    if (!v.good(c)) { if (r) r->errors.push_back(path + ": points outside the card"); break; }
    if (used && (*used)[c]) { if (r) r->errors.push_back(path + ": cluster " + std::to_string(c) + " belongs to two files"); break; }
    if (used) (*used)[c] = 1;
    out.push_back(c);
    if (out.size() > v.clusters) break;
    const uint32_t next = v.link(i, c);
    if (next >= kEnd) break;
    if (next < 2) { if (r) r->errors.push_back(path + ": chain leads into free space"); break; }
    c = next;
  }
  return out;
}

std::vector<Entry> entries(const sim::Image& i, const Volume& v, const std::vector<uint32_t>& clusters, const std::string& path, Report* r) {
  std::vector<Entry> out;
  std::u16string longName;
  std::vector<std::pair<uint32_t, uint32_t>> places;
  for (uint32_t c : clusters) for (uint32_t s = 0; s < v.perCluster; s++) {
    const uint8_t* b = i.at(v.sector(c) + s);
    for (uint32_t e = 0; e < 512; e += 32) {
      const uint8_t* d = b + e;
      if (!d[0]) return out;
      if (d[0] == 0xE5) { longName.clear(), places.clear(); continue; }
      places.push_back({v.sector(c) + s, e});
      if (d[11] == 0x0F) {
        std::u16string part;
        for (int k : {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}) {
          const char16_t ch = char16_t(u16(d + k));
          if (!ch || ch == 0xFFFF) break;
          part += ch;
        }
        longName = part + longName;
        continue;
      }
      if (!(d[11] & 0x08) && d[0] != '.') {
        Entry n{"", u16(d + 20) << 16 | u16(d + 26), u32(d + 28), bool(d[11] & 0x10), places};
        if (longName.empty()) {
          for (int k = 0; k < 8 && d[k] != ' '; k++) n.name += char(d[k]);
          if (d[8] != ' ') n.name += '.';
          for (int k = 8; k < 11 && d[k] != ' '; k++) n.name += char(d[k]);
        } else {
          for (char16_t ch : longName) n.name += ch < 128 ? char(ch) : '?';
        }
        for (char ch : n.name) if (r && uint8_t(ch) < 32) r->errors.push_back(path + ": a name of garbage");
        out.push_back(std::move(n));
      }
      longName.clear(), places.clear();
    }
  }
  return out;
}

void walk(const sim::Image& i, const Volume& v, const std::vector<uint32_t>& clusters, const std::string& path, std::vector<uint8_t>& used, Report& r) {
  for (const Entry& e : entries(i, v, clusters, path, &r)) {
    FileOnCard f;
    const std::string name = path + "/" + e.name;
    f.size = e.size, f.folder = e.folder;
    f.clusters = chain(i, v, e.first, name, &used, &r);
    if (!r.files.emplace(name, f).second) r.errors.push_back(name + ": twice");
    if (e.folder) {
      if (f.clusters.empty()) r.errors.push_back(name + ": folder without a cluster");
      else if (u16(i.at(v.sector(f.clusters[0])) + 26) != (f.clusters[0] & 0xFFFF)) r.errors.push_back(name + ": folder without its own entry");
      else if (r.files.size() < 100000) walk(i, v, f.clusters, name, used, r);
    } else {
      const uint32_t need = uint32_t((uint64_t(e.size) + v.perCluster * 512 - 1) / (v.perCluster * 512));
      if (f.clusters.size() < need) r.errors.push_back(name + ": shorter than its size");
      else r.excess += uint32_t(f.clusters.size()) - need;
    }
  }
}

// The clusters of the folder that holds `path`, and the last part of the path.
std::vector<uint32_t> parent(const sim::Image& i, const Volume& v, const std::string& path, std::string& name) {
  std::vector<uint32_t> at = chain(i, v, v.root, "", nullptr, nullptr);
  size_t from = 1;
  for (size_t slash; (slash = path.find('/', from)) != path.npos; from = slash + 1) {
    const std::string part = path.substr(from, slash - from);
    bool found = false;
    for (const Entry& e : entries(i, v, at, "", nullptr)) if (e.folder && e.name == part) { at = chain(i, v, e.first, "", nullptr, nullptr), found = true; break; }
    if (!found) return {};
  }
  name = path.substr(from);
  return at;
}

uint32_t take(sim::Image& i, const Volume& v, uint32_t count) {
  uint32_t first = 0, last = 0;
  for (uint32_t c = 3; count && c < v.clusters + 2; c++) {
    if (v.link(i, c)) continue;
    v.setLink(i, c, 0x0FFFFFFF);
    if (last) v.setLink(i, last, c);
    else first = c;
    last = c, count--;
  }
  return first;
}

void addEntry(sim::Image& i, const Volume& v, const std::vector<uint32_t>& folder, const std::string& name, uint32_t first, uint32_t size, bool isFolder) {
  static uint32_t unique = 0;
  char plain[12];
  std::snprintf(plain, sizeof plain, "T~%06u   ", unsigned(unique++ % 1000000));
  uint8_t sum = 0;
  for (int k = 0; k < 11; k++) sum = uint8_t((sum >> 1) + (sum << 7) + plain[k]);
  std::vector<std::array<uint8_t, 32>> all;
  const uint32_t parts = uint32_t((name.size() + 12) / 13);
  for (uint32_t p = parts; p--;) {
    std::array<uint8_t, 32> d{};
    d[0] = uint8_t(p + 1) | (p + 1 == parts ? 0x40 : 0), d[11] = 0x0F, d[13] = sum;
    int n = 0;
    for (int k : {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}) {
      const size_t at = p * 13 + uint32_t(n++);
      w16(&d[size_t(k)], at < name.size() ? uint8_t(name[at]) : at == name.size() ? 0 : 0xFFFF);
    }
    all.push_back(d);
  }
  std::array<uint8_t, 32> d{};
  std::memcpy(d.data(), plain, 11);
  d[11] = isFolder ? 0x10 : 0x20, w16(&d[20], first >> 16), w16(&d[26], first), w32(&d[28], size), w16(&d[24], 0x5A21);
  all.push_back(d);
  size_t done = 0;
  for (uint32_t c : folder) for (uint32_t s = 0; s < v.perCluster; s++) {
    sim::Sector b;
    std::memcpy(b.data(), i.at(v.sector(c) + s), b.size());
    for (size_t e = 0; e < 512 && done < all.size(); e += 32) if (!b[e]) std::memcpy(&b[e], all[done++].data(), 32);
    i.set(v.sector(c) + s, b.data());
    if (done == all.size()) return;
  }
}
void stateFree(sim::Image& i, const Volume& v) {
  sim::Sector info;
  std::memcpy(info.data(), i.at(v.start + 1), 512);
  if (u32(&info[488]) != 0xFFFFFFFF) w32(&info[488], examine(i).free), i.set(v.start + 1, info.data());
}
}  // namespace

Report examine(const sim::Image& i) {
  Report r;
  const Volume v(i);
  if (!v.perCluster || v.clusters < 65525) { r.errors.push_back("not FAT32"); return r; }
  std::vector<uint8_t> used(v.clusters + 2);
  walk(i, v, chain(i, v, v.root, "/", &used, &r), "", used, r);
  uint32_t taken = 0;
  for (uint32_t s = 0; s < (v.clusters + 2 + 127) / 128; s++) {
    if (std::memcmp(i.at(v.fat + s), i.at(v.fat + v.fatSize + s), 512)) r.fatsEqual = false;
    if (i.blank(v.fat + s)) continue;
    for (uint32_t c = std::max(2u, s * 128); c < std::min(v.clusters + 2, (s + 1) * 128); c++) {
      if (v.link(i, c)) taken++, r.lost += !used[c];
      else if (used[c]) r.errors.push_back("cluster " + std::to_string(c) + " is used and marked free");
    }
  }
  r.free = v.clusters - taken, r.freeStated = u32(i.at(v.start + 1) + 488);
  return r;
}
std::string contents(const sim::Image& i, const FileOnCard& f) {
  const Volume v(i);
  std::string out;
  out.reserve(f.size);
  for (uint32_t c : f.clusters) for (uint32_t s = 0; s < v.perCluster && out.size() < f.size; s++) {
    out.append(reinterpret_cast<const char*>(i.at(v.sector(c) + s)), std::min<size_t>(512, f.size - out.size()));
  }
  return out;
}
bool sameFile(const sim::Image& a, const FileOnCard& fa, const sim::Image& b, const FileOnCard& fb) {
  if (fa.size != fb.size || fa.clusters != fb.clusters) return fa.size == fb.size && contents(a, fa) == contents(b, fb);
  const Volume v(a);
  for (uint32_t c : fa.clusters) for (uint32_t s = 0; s < v.perCluster; s++) {
    if (!a.sameSector(b, v.sector(c) + s)) return contents(a, fa) == contents(b, fb);
  }
  return true;
}
bool wavSamples(const std::string& f, std::vector<int16_t>& out) {
  const auto* p = reinterpret_cast<const uint8_t*>(f.data());
  if (f.size() < 44 || f.compare(0, 4, "RIFF") || f.compare(8, 4, "WAVE") || u32(p + 4) != f.size() - 8) return false;
  bool format = false;
  for (size_t at = 12; at + 8 <= f.size();) {
    const uint32_t n = u32(p + at + 4);
    if (n > f.size() - at - 8) return false;
    if (!f.compare(at, 4, "fmt ")) {
      format = n == 16 && u16(p + at + 8) == 1 && u16(p + at + 10) == 1 && u32(p + at + 12) == 16000 && u32(p + at + 16) == 32000 && u16(p + at + 22) == 16;
    } else if (!f.compare(at, 4, "data")) {
      out.resize(n / 2);
      std::memcpy(out.data(), p + at + 8, out.size() * 2);
      return format && at + 8 + n == f.size();
    }
    at += 8 + n + (n & 1);
  }
  return false;
}

void addFile(sim::Image& i, const std::string& path, const std::string& data) {
  const Volume v(i);
  std::string name;
  for (size_t slash = path.find('/', 1); slash != path.npos; slash = path.find('/', slash + 1)) {
    const std::string folder = path.substr(0, slash);
    if (!parent(i, v, folder + "/x", name).empty()) continue;
    const std::vector<uint32_t> above = parent(i, v, folder, name);
    const uint32_t c = take(i, v, 1);
    sim::Sector s{};
    for (int k = 0; k < 2; k++) {
      std::memset(&s[size_t(k * 32)], ' ', 11), s[size_t(k * 32)] = '.', s[size_t(k * 32 + 11)] = 0x10;
      const uint32_t to = k ? (above[0] == v.root ? 0 : above[0]) : c;
      w16(&s[size_t(k * 32 + 20)], to >> 16), w16(&s[size_t(k * 32 + 26)], to);
    }
    s[33] = '.';
    i.set(v.sector(c), s.data());
    const sim::Sector none{};
    for (uint32_t k = 1; k < v.perCluster; k++) if (!i.blank(v.sector(c) + k)) i.set(v.sector(c) + k, none.data());
    addEntry(i, v, above, name, c, 0, true);
  }
  const std::vector<uint32_t> folder = parent(i, v, path, name);
  const uint32_t bytes = v.perCluster * 512, count = uint32_t((data.size() + bytes - 1) / bytes), first = take(i, v, count);
  size_t at = 0;
  for (uint32_t c : chain(i, v, first, "", nullptr, nullptr)) for (uint32_t s = 0; s < v.perCluster && at < data.size(); s++, at += 512) {
    sim::Sector b{};
    std::memcpy(b.data(), data.data() + at, std::min<size_t>(512, data.size() - at));
    i.set(v.sector(c) + s, b.data());
  }
  addEntry(i, v, folder, name, first, uint32_t(data.size()), false);
  stateFree(i, v);
}
bool removeFile(sim::Image& i, const std::string& path) {
  const Volume v(i);
  std::string name;
  for (const Entry& e : entries(i, v, parent(i, v, path, name), "", nullptr)) {
    if (e.name != name) continue;
    for (auto [sector, at] : e.places) {
      sim::Sector s;
      std::memcpy(s.data(), i.at(sector), s.size());
      s[at] = 0xE5;
      i.set(sector, s.data());
    }
    for (uint32_t c : chain(i, v, e.first, "", nullptr, nullptr)) v.setLink(i, c, 0);
    stateFree(i, v);
    return true;
  }
  return false;
}
void occupy(sim::Image& i, uint32_t leave, uint32_t stated) {
  const Volume v(i);
  for (uint32_t s = v.clusters / 128 + 1; s--;) {
    sim::Sector now;
    std::memcpy(now.data(), i.at(v.fat + s), now.size());
    for (uint32_t e = 128; e--;) {
      const uint32_t c = s * 128 + e;
      if (c < 2 || c >= v.clusters + 2 || u32(&now[e * 4])) continue;
      if (leave) leave--;
      else w32(&now[e * 4], 0x0FFFFFFF);
    }
    i.set(v.fat + s, now.data()), i.set(v.fat + v.fatSize + s, now.data());
  }
  sim::Sector info;
  std::memcpy(info.data(), i.at(v.start + 1), 512);
  w32(&info[488], stated);
  i.set(v.start + 1, info.data());
}
void damageFile(sim::Image& i, const std::string& path, uint32_t offset) {
  const Volume v(i);
  const Report r = examine(i);
  const auto f = r.files.find(path);
  if (f == r.files.end()) return;
  const uint32_t at = v.sector(f->second.clusters[offset / 512 / v.perCluster]) + offset / 512 % v.perCluster;
  sim::Sector s;
  std::memcpy(s.data(), i.at(at), s.size());
  s[offset % 512] ^= 0x55;
  i.set(at, s.data());
}

}  // namespace cardtest
