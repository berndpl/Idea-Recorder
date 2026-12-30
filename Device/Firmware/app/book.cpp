#include "app/book.h"

#include "core/model/insights_json.h"
#include "core/text/text.h"

namespace app {

using model::Insights;
using ui::S;
using ui::tr;

void Scroll::close() {
  reader_.reset();
  text_.clear(), lines_.clear(), wrapped_ = 0, size_ = 0;
}
void Scroll::open(std::unique_ptr<services::Reader> reader) {
  close();
  reader_ = std::move(reader);
  if (!reader_) return;
  size_ = reader_->size();
  more();
}
void Scroll::open(std::string text) {
  close();
  text_ = std::move(text);
  size_ = uint32_t(text_.size());
}
bool Scroll::more() {
  if (!reader_ || text_.size() >= size_) return false;
  const size_t had = text_.size(), want = std::min<size_t>(kStep, size_ - had);
  text_.resize(had + want);
  size_t got = 0;
  while (got < want) {
    const int n = reader_->read(text_.data() + had + got, want - got);
    if (n <= 0) break;
    got += size_t(n);
  }
  text_.resize(had + got);
  if (got < want) size_ = uint32_t(text_.size());         // damaged or shorter than promised: show what there is
  if (text_.size() >= size_) reader_.reset();             // lets go of the file, so that the note can be deleted
  return got > 0;
}
void Scroll::layout(const ui::TextPlan& plan) {
  plan_ = plan;
  lines_.clear(), wrapped_ = 0;
  wrap();
}
void Scroll::wrap() {
  if (!plan_.face) return;
  auto fresh = text::wrap(text_, *plan_.face, plan_.width, wrapped_);
  // The last line may continue in the part of the text that was not read yet.
  if (text_.size() < size_ && !fresh.empty()) wrapped_ = fresh.back().start, fresh.pop_back();
  else wrapped_ = text_.size();
  lines_.insert(lines_.end(), fresh.begin(), fresh.end());
}
int Scroll::pages() const {
  if (lines_.empty()) return 0;
  const int known = int((lines_.size() + size_t(plan_.lines) - 1) / size_t(plan_.lines));
  if (text_.size() >= size_) return known;
  const int guess = int(uint64_t(known) * size_ / text_.size());
  return guess > known ? guess : known + 1;
}
bool Scroll::page(int n, std::vector<std::string>& out) {
  out.clear();
  const size_t from = size_t(n) * size_t(plan_.lines), to = from + size_t(plan_.lines);
  while (lines_.size() < to && more()) wrap();
  if (from >= lines_.size()) return false;
  for (size_t i = from; i < to && i < lines_.size(); i++) out.push_back(text_.substr(lines_[i].start, lines_[i].length));
  return true;
}

bool Book::picture() const { return insights && !insights->center.empty(); }

std::vector<Part> Book::parts() const {
  std::vector<Part> v;
  if (note.text == model::TextState::Done) v.push_back(Part::Transcript);
  if (note.formatted) v.push_back(Part::Formatted);
  if (!insights) return v;
  if (picture()) v.push_back(Part::Topic);
  if (!insights->takeaways.empty() || !insights->topic.empty()) v.push_back(Part::Insights);
  if (insights->actions && !insights->actions->category.empty()) v.push_back(Part::Category);
  if (insights->actions && !partText(Part::Actions, *insights, model::Language::English).empty()) v.push_back(Part::Actions);
  if (insights->reflection) v.push_back(Part::Reflection);
  return v;
}

S name(Part p, const model::Note& n) {
  if (n.translated() && p == Part::Transcript) return S::Original;
  if (n.translated() && p == Part::Formatted) return S::Translation;
  static const S names[] = {S::Transcript, S::FormattedText, S::TopicVisual, S::Insights, S::Category, S::SuggestedActions, S::Reflection};
  return names[int(p)];
}

namespace {
struct Text {
  std::string out;
  model::Language l;
  void para(std::string_view s) {
    if (s.empty()) return;
    if (!out.empty()) out += "\n";
    out += s;
  }
  void labeled(S label, std::string_view s) {
    if (!s.empty()) para(std::string(tr(label, l)) + ": " + std::string(s));
  }
  void list(S label, const std::vector<std::string>& items) {
    if (items.empty()) return;
    para(std::string(tr(label, l)) + ":");
    for (const auto& i : items) para("- " + i);
  }
  void list(S label, const std::vector<model::Action>& items, bool details) {
    if (items.empty()) return;
    para(std::string(tr(label, l)) + ":");
    for (const auto& i : items) para("- " + i.title + (details && !i.detail.empty() ? ": " + i.detail : ""));
  }
};
S category(std::string_view c) {
  if (c == "tasks") return S::Tasks;
  if (c == "groceries") return S::Groceries;
  if (c == "places") return S::Places;
  if (c == "writing") return S::Writing;
  if (c == "meeting") return S::Meeting;
  return S::Idea;
}
}  // namespace

std::string partText(Part p, const Insights& in, model::Language l) {
  Text t{{}, l};
  switch (p) {
    case Part::Insights:
      t.para(in.title);
      t.labeled(S::TopicLine, in.topic);
      for (const auto& s : in.takeaways) t.para("- " + s);
      break;
    case Part::Category:
      if (in.actions) t.para(tr(category(in.actions->category), l));
      break;
    case Part::Actions:
      if (!in.actions) break;
      t.list(S::Tasks, in.actions->tasks, true);
      t.list(S::Groceries, in.actions->groceries, true);
      t.list(S::Places, in.actions->places, false);
      if (const auto& w = in.actions->writing) {
        t.para(w->title);
        t.labeled(S::KindLine, w->kind), t.labeled(S::AudienceLine, w->audience);
        t.list(S::KeyPoints, w->keyPoints), t.labeled(S::Draft, w->draft);
      }
      if (const auto& m = in.actions->meeting) {
        t.para(m->topic);
        t.labeled(S::When, m->when);
        t.list(S::Attendees, m->attendees), t.list(S::Agenda, m->agenda), t.list(S::Questions, m->questions);
      }
      break;
    case Part::Reflection:
      if (const auto& r = in.reflection) {
        t.para(r->opening), t.para(r->insight), t.para(r->perspective);
        t.labeled(S::Question, r->question);
        t.list(S::NextSteps, r->nextSteps);
      }
      break;
    default: break;
  }
  return t.out;
}

services::Part readingPart(const model::Note& n) { return n.formatted && n.translated() ? services::Part::Formatted : services::Part::Text; }

bool openBook(services::Library& library, uint32_t number, Book& book) {
  book.insights.reset(), book.scroll.close();
  if (!library.find(number, book.note)) return false;
  if (book.note.formatted) {                         // an empty file marks a text that was too long to format
    const auto formatted = library.read(number, services::Part::Formatted);
    book.note.formatted = formatted && formatted->size() > 0;
  }
  std::string json;
  if (book.note.insights && library.readText(number, services::Part::Insights, json, model::kInsightsBytes)) book.insights = model::insightsFromJson(json);
  return true;
}

}  // namespace app
