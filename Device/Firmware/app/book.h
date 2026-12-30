// One open note: its pages while reading, and the texts of its Details. Reads from the card in bounded steps,
// so that even an hour of transcript opens at once.
#pragma once
#include <optional>
#include <string>
#include <vector>

#include "core/model/note.h"
#include "core/model/settings.h"
#include "core/ui/screens.h"
#include "services/library.h"

namespace app {

// A text that is read and wrapped as far as it is needed.
class Scroll {
 public:
  static constexpr size_t kStep = 16 * 1024;
  void open(std::unique_ptr<services::Reader> reader);    // null: empty
  void open(std::string text);
  void close();
  void layout(const ui::TextPlan& plan);                  // after opening and after a change of the text settings
  int pages() const;                                      // an estimate until the end has been read
  bool page(int n, std::vector<std::string>& lines);      // false if there is no such page or the card failed
  bool empty() const { return text_.empty(); }

 private:
  bool more();
  void wrap();
  std::unique_ptr<services::Reader> reader_;
  std::string text_;
  uint32_t size_ = 0;
  std::vector<text::Line> lines_;
  size_t wrapped_ = 0;                                    // bytes up to the start of the last, unfinished line
  ui::TextPlan plan_{160, 7, nullptr};
};

enum class Part : uint8_t { Transcript, Formatted, Topic, Insights, Category, Actions, Reflection };

struct Book {
  model::Note note;
  std::optional<model::Insights> insights;
  Scroll scroll;
  bool picture() const;                                   // a topic picture can be drawn
  std::vector<Part> parts() const;                        // what Details lists, in the order of spec 2.3
};
ui::S name(Part p, const model::Note& n);
services::Part readingPart(const model::Note& n);   // what the note's page shows: the translation, if there is one
// Everything Details shows as text, except the transcript and the formatted text, which come from the card.
std::string partText(Part p, const model::Insights& in, model::Language l);
bool openBook(services::Library& library, uint32_t number, Book& book);

}  // namespace app
