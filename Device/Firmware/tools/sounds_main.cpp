// Writes every sound as a WAV file into a folder, to listen to or to measure: sounds <folder> [volume]
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "core/audio/wav.h"
#include "core/sound/cues.h"

int main(int argc, char** argv) {
  if (argc < 2) return std::fprintf(stderr, "usage: sounds <existing folder> [volume, 20 to 100]\n"), 2;
  static const char* const kNames[sound::kCues] = {
      "recording-starts", "recording-ends", "select", "switch", "back", "settings-held", "home-held",
      "sync-done", "computer-attached", "computer-detached", "note-deleted", "screenshot", "transcript-ready",
      "volume-20", "volume-40", "volume-60", "volume-80", "volume-100", "connect-opens", "connect-closes"};
  static const char* const kThemes[] = {"-pluck", "-click", "-soft"};
  const int volume = argc > 2 ? std::atoi(argv[2]) : 100;
  int files = 0;
  for (int c = 0; c < sound::kCues; c++)
    for (int t = 0; t < (sound::isKey(sound::Cue(c)) ? 3 : 1); t++) {
      sound::CueStream stream(sound::Cue(c), model::Theme(t), volume);
      std::vector<int16_t> pcm(stream.samples());
      stream.render(pcm.data(), pcm.size());
      const std::string name = std::string(argv[1]) + "/" + kNames[c] + (sound::isKey(sound::Cue(c)) ? kThemes[t] : "") + ".wav";
      const auto header = audio::wavHeader(uint32_t(pcm.size()));
      std::FILE* f = std::fopen(name.c_str(), "wb");
      if (!f) return std::fprintf(stderr, "cannot write %s\n", name.c_str()), 1;
      const bool ok = std::fwrite(header.data(), 1, header.size(), f) == header.size() &&
                      std::fwrite(pcm.data(), 2, pcm.size(), f) == pcm.size();
      if (std::fclose(f) || !ok) return std::fprintf(stderr, "cannot write %s\n", name.c_str()), 1;
      files++;
    }
  std::printf("%d sounds\n", files);
  return 0;
}
