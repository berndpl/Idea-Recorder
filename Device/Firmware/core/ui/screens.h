// Every screen as data plus one function that draws it. Nothing here waits, reads or remembers.
// Positions follow the owner's captures (spec 3.10); other sizes, margins and sides are derived from them.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/gfx/canvas.h"
#include "core/model/note.h"
#include "core/model/settings.h"
#include "core/text/text.h"
#include "core/ui/strings.h"

namespace ui {

struct Status {
  int battery = 100;
  bool wifi = false, bluetooth = false, sync = false, charging = false, computer = false;
};
struct Context {
  model::Settings settings;
  Status status;
  int64_t utc = 0;                                  // 0 if the clock was never set
  int64_t now = 0;                                  // the same in local seconds
};

enum class Select : uint8_t { None, Back, Open, Play, Stop, Record, Next, Finish, Change, Undo, Explain };
enum class Switch : uint8_t { None, Next, First, Menu, Other, Volume, Moment, Confirm };
struct Chrome {
  Select select = Select::None;
  Switch other = Switch::None;
  std::string title;       // Top navigation only: page title or problem words
  int page = 0, pages = 1;
  std::string notice;      // white on a solid bar, over the header or the first row
};

// ---- What each screen needs ----
struct TopicPicture { model::Insights insights; uint32_t seed = 0; };
struct Home {
  uint32_t total = 0;
  int page = 0;
  int focus = -1;                  // -2 nothing, -1 Record, otherwise a row on this page; Settings follows the last note
  std::vector<model::Note> notes;  // the rows of this page
  std::string bar;                 // replaces the Record cell: recording, saved, a new problem
  uint32_t busyNote = 0;           // this row shows `busy` instead of its first line
  S busy = S::Transcribing;
  uint32_t processingNote = 0;   // This note keeps its drawing while processing.
  bool summarizing = false;      // Otherwise the processing note is being transcribed.
  std::optional<TopicPicture> visual;  // The last ready Topic picture, with its own seed.
  bool recording = false;
  bool hideTopicText = false;
};
struct Row { std::string label, value; bool solid = false; std::string brief = {}; };  // brief: a shorter value, if one exists
struct List {
  bool heading = false;            // the title is also shown with side navigation
  std::vector<Row> rows;
  int focus = -1;                  // -1: the back arrow
  int first = 0;
  std::vector<std::string> notes;  // lines below the rows
  bool apart = false;              // more air above those lines
  bool secondaryNotes = true;
  std::string footer;
};
struct Reading {
  std::string heading;             // empty: the waveform line instead
  uint8_t wave[model::kWaveBars] = {};
  uint32_t seconds = 0;
  uint32_t number = 0;
  std::string language;            // of a translated note, for its badge
  std::vector<std::string> lines;
};
struct Picture { model::Insights insights; uint32_t seed = 0; uint8_t wave[model::kWaveBars] = {}; uint32_t seconds = 0; bool header = true; };
struct Point { int64_t t; uint8_t percent; };
struct BatteryPage {
  int percent = 0, millivolts = 0;
  std::string left;                // time left, or why there is none
  std::string empty;               // instead of the graph
  std::string from;
  int64_t begin = 0, end = 0;
  std::vector<Point> points;
};
struct StoragePage { uint64_t used = 0, total = 0, parts[5] = {}; };  // recordings, generated, screenshots, other, free
struct CardPage { std::vector<Row> rows; std::string hint; bool warning = false; };
struct Message {                   // explanations, Connect, questions, start-up problems
  std::string title;
  std::vector<std::string> body;
  std::vector<std::string> choices;  // rows below the text
  int focus = -1;
  bool centered = false;
  std::string footer;               // at the bottom, set apart by a line, as the Settings row of an empty Home
};
struct RadioPage { std::string station, title; int volume = 80; };
struct NoCard { std::string text; };
struct Charge { int percent = 0; std::vector<Point> points; int64_t begin = 0, end = 0; };

// Sleep
struct HeroSleep { std::optional<TopicPicture> visual; bool hideTopicText = false; };

using Body = std::variant<Home, List, Reading, Picture, BatteryPage, StoragePage, CardPage, Message, RadioPage, NoCard, Charge,
                          TopicPicture, HeroSleep>;

void draw(gfx::Canvas& c, const Context& ctx, const Chrome& chrome, const Body& body);

// ---- Layout questions the application asks before it reads from the card ----
struct HomePlan { int first, later; bool hero; };   // Selectable notes per page; the Hero preview is not a row.
HomePlan homePlan(const model::Settings& s);
// Settings is the last row, two lines high, and stands on the last page.
int homePages(const HomePlan& p, uint32_t total);
int homePage(const HomePlan& p, int position);        // position -1 is Record
int homeStart(const HomePlan& p, int page);           // position of the first note on a page
int visibleRows(const model::Settings& s, bool heading, bool footer = false);
struct TextPlan { int width, lines; const font::Face* face; };
TextPlan textPlan(const model::Settings& s, bool heading);
gfx::Turn turn(const model::Settings& s);

// The drawing of a topic.
void topicPicture(gfx::Canvas& c, gfx::Rect r, const model::Insights& in, uint32_t seed, model::Style style,
                  model::TopicText words);
// The same layout before and after the topic arrives. A null topic draws its processing state.
void heroTopicPicture(gfx::Canvas& c, gfx::Rect r, const model::Insights* in, uint32_t seed, model::Style style,
                      model::TopicText words, int labelTop);

// Whole-number circle functions: degrees in, 1024 times the value out.
int isin(int degrees);
inline int icos(int degrees) { return isin(degrees + 90); }

}  // namespace ui
