// Reads and checks a card image without any code of the firmware: its own FAT32 reader, its own WAV reader.
// tools/fatcheck.py is a second, separate implementation for image files.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "boards/sim/card.h"

namespace cardtest {

struct FileOnCard {
  uint32_t size = 0;
  bool folder = false;
  std::vector<uint32_t> clusters;
};
struct Report {
  std::vector<std::string> errors;                     // crossed or broken chains, wrong sizes, bad entries
  std::map<std::string, FileOnCard> files;             // by path, such as /DCIM/PHOTO.JPG
  uint32_t lost = 0;                                   // clusters in use that nothing refers to
  uint32_t excess = 0;                                 // clusters behind the end of a file
  uint32_t free = 0, freeStated = 0;                   // counted, and as FSInfo says
  bool fatsEqual = true;
};
Report examine(const sim::Image& image);
std::string contents(const sim::Image& image, const FileOnCard& file);
bool sameFile(const sim::Image& a, const FileOnCard& fa, const sim::Image& b, const FileOnCard& fb);

// The samples of a 16 kHz, 16 bit, mono WAV whose lengths are all right. False for anything else.
bool wavSamples(const std::string& file, std::vector<int16_t>& out);

// Puts files on a card as a computer would: long names, folders made on the way.
void addFile(sim::Image& image, const std::string& path, const std::string& data);
// Removes the folder entry, frees the clusters and corrects the free count, as a computer would.
bool removeFile(sim::Image& image, const std::string& path);
// Marks all but `leave` free clusters, from the end, as used. `stated` goes to FSInfo: what a computer claims.
void occupy(sim::Image& image, uint32_t leave, uint32_t stated);
void damageFile(sim::Image& image, const std::string& path, uint32_t offset);   // flips one byte

}  // namespace cardtest
