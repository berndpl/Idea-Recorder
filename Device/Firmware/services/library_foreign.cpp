#include "services/library_foreign.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <vector>

extern "C" {
#include "third_party/fatfs/ff.h"
}

namespace services {
namespace {
constexpr int kFolders = 400, kFiles = 20000, kDepth = 6;   // an end for cards full of other things

template <size_t N> bool oneOf(std::string_view s, const char* const (&list)[N]) {
  return std::any_of(std::begin(list), std::end(list), [&](const char* x) { return s == x; });
}
bool listName(std::string_view stem) {
  static constexpr const char* kWords[] = {"index", "list", "note", "memo", "recording", "catalog", "library", "database", "manifest"};
  return std::any_of(std::begin(kWords), std::end(kWords), [&](const char* w) { return stem.find(w) != stem.npos; });
}
}  // namespace

bool looksLikeRecorder(bool& readable) {
  static constexpr const char* kSound[] = {"wav", "mp3", "m4a", "aac", "ogg", "opus", "flac", "pcm", "amr", "adpcm"};
  static constexpr const char* kText[] = {"txt", "json", "jsonl", "ndjson", "md", "csv", "tsv", "dat", "bin", "idx", "db", "xml", "srt", "vtt"};
  struct Folder { std::string path; int depth; };
  std::vector<Folder> open{{"", 0}};
  int folders = 0, files = 0, numbered = 0, waves = 0;
  bool list = false;
  readable = true;
  while (!open.empty() && folders++ < kFolders && files < kFiles) {
    const Folder f = std::move(open.back());
    open.pop_back();
    FF_DIR dir;
    if (f_opendir(&dir, f.path.empty() ? "/" : f.path.c_str()) != FR_OK) { readable = false; continue; }
    std::vector<std::string> sound, text;
    FILINFO info;
    FRESULT r;
    while ((r = f_readdir(&dir, &info)) == FR_OK && info.fname[0] && files++ < kFiles) {
      std::string name = info.fname;
      if (name[0] == '.') continue;                      // left behind by computers
      std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
      const std::string path = f.path + "/" + name;
      if (info.fattrib & AM_DIR) {
        if (f.depth < kDepth && name != "system volume information") open.push_back({path, f.depth + 1});
        continue;
      }
      const size_t dot = name.rfind('.');
      const std::string stem = name.substr(0, dot), end = dot == name.npos ? "" : name.substr(dot + 1);
      if (oneOf(end, kSound)) {
        sound.push_back(stem);
        waves += end == "wav";
        if (end == "wav" && std::any_of(path.begin(), path.end(), [](unsigned char c) { return std::isdigit(c); })) numbered++;
      } else if (oneOf(end, kText)) {
        text.push_back(stem);
        list = list || (end != "txt" && end != "md" && listName(stem));   // "shopping list.txt" is no list of recordings
      }
    }
    if (r != FR_OK) readable = false;
    std::sort(text.begin(), text.end());
    for (const std::string& s : sound) if (std::binary_search(text.begin(), text.end(), s)) return true;
    if (numbered >= 2 || (list && waves)) return true;
  }
  return false;
}
}  // namespace services
