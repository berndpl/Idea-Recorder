// What the application knows about a note. The files behind it are private to the note library.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace model {

enum class TextState : uint8_t { None, Waiting, Running, Done, NoSpeech, Failed };  // Failed is permanent
// Of a note in a language the owner did not choose. Text: the text is translated, title and insights are still to be made from it.
// TooLong: the text stays as it is. The numbers are on the card.
enum class Translation : uint8_t { None, Text, TooLong, Done };
constexpr int kWaveBars = 48;

// One fixed-size line of the list: enough to draw a row and to answer a sync without opening other files.
struct Note {
  uint32_t number = 0;
  int64_t created = 0;          // UTC seconds, 0 if the clock was not set
  uint32_t samples = 0;         // at 16 kHz
  uint32_t audioBytes = 0;      // size of the WAV file
  TextState text = TextState::None;
  bool insights = false, formatted = false, compact = false, moments = false;
  uint8_t attempts = 0;
  int64_t retryAt = 0;          // UTC seconds, or 0
  uint32_t formattedCost = 0;   // of the request that formatted the text, in billionths of a US dollar; 0 if not known
  std::string language;         // spoken in, ISO 639-1; "und": not recognised; empty: not known yet
  Translation translation = Translation::None;  // the transcript itself is never translated
  uint8_t wave[kWaveBars] = {}; // 0-15, loudness over time
  std::string title;            // shortened for the row
  std::string category;
  std::string preview;          // beginning of the text
  uint32_t seconds() const { return samples / 16000; }
  bool translated() const { return translation == Translation::Text || translation == Translation::Done; }  // then `formatted` is the translation
};

struct Action { std::string title, detail; };
struct Dot { int x, y, radius; };
struct Stroke { int width = 3; std::vector<int> points; };
struct Mark { std::string metaphor; std::vector<Stroke> strokes; std::vector<Dot> dots; };
struct Writing { std::string kind, title, audience, draft; std::vector<std::string> keyPoints; };
struct Meeting { std::string topic, when; std::vector<std::string> attendees, agenda, questions; };
struct Actions {
  std::string category;         // tasks, groceries, places, writing, meeting or idea
  std::vector<Action> tasks, groceries, places;  // a place keeps its query in detail
  std::optional<Writing> writing;
  std::optional<Meeting> meeting;
};
struct Reflection {
  std::string opening, insight, question, perspective, madeBy;
  std::vector<std::string> nextSteps;
  std::optional<double> cost;
};
struct Insights {
  std::string language;         // of the transcript; only from the provider, kept with the note's row and not in the file
  std::string title, topic, center, madeBy;
  std::vector<std::string> takeaways, branches;
  std::optional<double> cost;
  std::optional<Mark> mark;
  std::optional<Actions> actions;
  std::optional<Reflection> reflection;
};

}  // namespace model
