// Takes the screens listed in scene files, each on a freshly started simulated Recorder, by pressing its buttons.
//
//   captures [--part 1/4] [--only text] <output folder> <scene file>...
//
// A scene file holds blocks:  [name] how=tap|render|check setup=O|O-top|D|Left|Right|Large|German|LLG|Capitals  notes=L|<count>[@<MB>]
// followed by commands of tools/sim/script.h. The picture is taken after the last one; how=check takes none. In every block Wi-Fi,
// a phone and a computer can be asked for with "around". Settings may be preset with "set <name> <value>".
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

#include "tools/sim/script.h"

namespace {
struct Scene { std::string name, how = "tap", setup = "D", notes = "L"; std::vector<std::string> lines; };

std::vector<Scene> read(const std::string& path) {
  std::ifstream f(path);
  if (!f) std::cerr << "cannot read " << path << "\n", std::exit(2);
  std::vector<Scene> v;
  for (std::string line; std::getline(f, line);) {
    if (line.empty() || line[0] == '#') continue;
    if (line[0] != '[') { if (!v.empty()) v.back().lines.push_back(line); continue; }
    Scene s;
    s.name = line.substr(1, line.find(']') - 1);
    std::istringstream in(line.substr(line.find(']') + 1));
    for (std::string word; in >> word;) {
      const size_t eq = word.find('=');
      const std::string k = word.substr(0, eq), value = word.substr(eq + 1);
      if (k == "how") s.how = value;
      if (k == "setup") s.setup = value;
      if (k == "notes") s.notes = value;
    }
    // † in the rubric: the same scene in five setups, once in the tightest one, and once in capitals.
    if (s.setup == "all") {
      for (const char* one : {"D", "Left", "Right", "Large", "German", "LLG", "Capitals"}) v.push_back(s), v.back().setup = one, v.back().name += std::string("--") + one;
      // lines follow for all of them
    } else {
      v.push_back(s);
    }
  }
  // Copies of one block take the commands that were added to the last of them.
  for (size_t i = v.size(); i-- > 1;) {
    const std::string base = v[i].name.substr(0, v[i].name.find("--"));
    if (v[i - 1].lines.empty() && v[i - 1].name.substr(0, v[i - 1].name.find("--")) == base && v[i].name != base) v[i - 1].lines = v[i].lines;
  }
  return v;
}

void setup(const std::string& name, model::Settings& s) {
  using namespace model;
  if (name[0] == 'O') kit::owner(s);
  if (name == "O-top") s.navigation = Navigation::Top;
  if (name == "Left" || name == "LLG") s.navigation = Navigation::Left;
  if (name == "Right") s.navigation = Navigation::Right;
  if (name == "Capitals") s.capitals = true, s.navigation = Navigation::Left, s.size = Size::Large;   // the widest words, on the owner's layout
  if (name == "Large" || name == "LLG") s.size = Size::Large;
  if (name == "German" || name == "LLG") s.language = Language::German;
}
}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> files;
  std::string only;
  int part = 0, parts = 1;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--part") && i + 1 < argc) std::sscanf(argv[++i], "%d/%d", &part, &parts), part--;
    else if (!std::strcmp(argv[i], "--only") && i + 1 < argc) only = argv[++i];
    else files.push_back(argv[i]);
  }
  if (files.size() < 2) return std::cerr << "captures [--part 1/4] [--only text] <output folder> <scene file>...\n", 2;
  std::map<std::string, sim::Image> cards;
  std::vector<Scene> scenes;
  for (size_t i = 1; i < files.size(); i++) for (auto& s : read(files[i])) scenes.push_back(std::move(s));
  std::ofstream list(files[0] + "/captures-" + std::to_string(part + 1) + ".jsonl");
  int bad = 0, done = 0;
  for (size_t i = 0; i < scenes.size(); i++) {
    const Scene& s = scenes[i];
    if (int(i % size_t(parts)) != part || s.name.find(only) == std::string::npos) continue;
    if (!cards.count(s.notes)) {
      const size_t at = s.notes.find('@');           // 1@48: one note on a card of 48 MB, with small clusters
      const sim::Format small{.megabytes = at == std::string::npos ? 4096u : uint32_t(std::atoi(s.notes.c_str() + at + 1)), .sectorsPerCluster = at == std::string::npos ? 64u : 1u};
      cards[s.notes] = s.notes == "0" ? sim::Image() : kit::card(s.notes == "L" ? kit::library() : kit::notes(std::atoi(s.notes.c_str())), small);
    }
    kit::Kit k(0, [&](model::Settings& x) { setup(s.setup, x); });
    if (s.notes != "0") k.d.card_.image = cards[s.notes];
    k.d.audio_.keep = s.how == "check";      // sounds count there; a picture needs them only for "heard"
    for (const auto& line : s.lines) if (line.starts_with("heard")) k.d.audio_.keep = true;
    k.zone();
    script::Runner run(k, files[0]);
    std::string trouble;
    for (const std::string& line : s.lines) {
      const auto r = run.obey(line);
      if (!r.ok) { trouble = line + ": " + r.text; break; }
    }
    if (trouble.empty() && s.how != "check") {
      const auto r = run.obey("shot " + s.name);
      if (!r.ok) trouble = r.text;
    }
    done++;
    if (!trouble.empty()) {
      bad++, std::cout << "FAIL " << s.name << ": " << trouble << "\n";
      if (std::getenv("SHOW_LOG")) for (const std::string& l : k.d.lines) std::cout << "    " << l << "\n";
    }
    list << "{\"name\":\"" << s.name << "\",\"how\":\"" << s.how << "\",\"setup\":\"" << s.setup << "\",\"ok\":" << (trouble.empty() ? "true" : "false") << "}\n";
  }
  std::printf("%d screens, %d failed\n", done, bad);
  return bad != 0;
}
