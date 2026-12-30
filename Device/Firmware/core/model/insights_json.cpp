#include "core/model/insights_json.h"

#include "core/text/text.h"

namespace model {

namespace {
constexpr int kWidth = 3;
// Far above anything useful; keeps one strange reply from filling the memory.
constexpr size_t kItems = 24, kItemBytes = 2000, kDraftTimes = 4;
bool within(int v, int low, int high) { return v >= low && v <= high; }

void pairs(json::Writer& w, std::string_view name, const std::vector<Action>& list, const char* first, const char* second) {
  w.key(name).array();
  for (const Action& a : list) w.object().member(first, a.title).member(second, a.detail).endObject();
  w.endArray();
}

// Reads members of one object and remembers whether anything was wrong, so that a reader is one line per member.
class Fields {
 public:
  Fields(const json::Value* v, size_t most) : v_(v), most_(most), ok_(v && v->isObject()) {}
  bool ok() const { return ok_; }
  void fail() { ok_ = false; }
  size_t most() const { return most_; }
  // Null stands for "absent": the provider must name every member.
  const json::Value* get(const char* name) const {
    const json::Value* v = ok_ ? v_->find(name) : nullptr;
    return v && v->type == json::Value::Type::Null ? nullptr : v;
  }
  void text(const char* name, std::string& out, bool required = true, size_t times = 1) {
    const json::Value* v = get(name);
    if (v && v->isString()) out = std::string(text::clip(v->text, most_ * times));
    else if (v || required) ok_ = false;
  }
  void list(const char* name, std::vector<std::string>& out) {
    each(name, [&](const json::Value& v) { v.isString() ? add(out, std::string(text::clip(v.text, most_))) : fail(); });
  }
  template <class T> void add(std::vector<T>& list, T item) { if (list.size() < kItems) list.push_back(std::move(item)); }
  void number(const char* name, int& out) {
    const json::Value* v = get(name);
    const auto n = v ? v->integer() : std::nullopt;
    if (n && *n >= -1000000 && *n <= 1000000) out = int(*n); else ok_ = false;
  }
  void cost(std::optional<double>& out) {
    const json::Value* v = get("estimatedCostUSD");
    if (v && v->isNumber() && v->number >= 0) out = v->number; else if (v) ok_ = false;
  }
  template <class F> void each(const char* name, F&& f) {
    const json::Value* v = get(name);
    if (!v || !v->isArray()) { ok_ = false; return; }
    for (const json::Value& item : v->items) f(item);
  }
  template <class F> void part(const char* name, F&& f) {      // an optional object
    const json::Value* v = get(name);
    if (!v) return;
    Fields inner(v, most_);
    f(inner);
    if (!inner.ok()) ok_ = false;
  }

 private:
  const json::Value* v_;
  size_t most_;                                         // bytes of one text
  bool ok_;
};

void readPairs(Fields& f, const char* name, std::vector<Action>& out, const char* first, const char* second) {
  f.each(name, [&](const json::Value& item) {
    Fields one(&item, f.most());
    Action a;
    one.text(first, a.title), one.text(second, a.detail);
    if (!one.ok()) f.fail();
    f.add(out, std::move(a));
  });
}

void readMark(Fields& f, Mark& mark) {
  int version = 0;
  f.number("version", version), f.text("metaphor", mark.metaphor);
  f.each("strokes", [&](const json::Value& item) {
    Fields one(&item, f.most());
    Stroke s;
    one.number("width", s.width);
    one.each("points", [&](const json::Value& p) {
      const auto n = p.integer();
      n && *n >= 0 && *n <= 200 ? s.points.push_back(int(*n)) : one.fail();
    });
    if (!one.ok()) f.fail();
    mark.strokes.push_back(std::move(s));
  });
  f.each("dots", [&](const json::Value& item) {
    Fields one(&item, f.most());
    Dot d{};
    one.number("x", d.x), one.number("y", d.y), one.number("radius", d.radius);
    if (!one.ok()) f.fail();
    mark.dots.push_back(d);
  });
  if (version != 1 || !valid(mark)) f.fail();
}

void readActions(Fields& f, Actions& a) {
  f.text("category", a.category);
  if (!knownCategory(a.category)) f.fail();
  readPairs(f, "tasks", a.tasks, "title", "detail"), readPairs(f, "groceries", a.groceries, "title", "detail");
  readPairs(f, "places", a.places, "name", "query");
  f.part("writing", [&](Fields& w) {
    Writing& t = a.writing.emplace();
    w.text("kind", t.kind), w.text("title", t.title), w.text("audience", t.audience), w.text("draft", t.draft, true, kDraftTimes);
    w.list("keyPoints", t.keyPoints);
  });
  f.part("meeting", [&](Fields& m) {
    Meeting& t = a.meeting.emplace();
    m.text("topic", t.topic), m.text("when", t.when);
    m.list("attendees", t.attendees), m.list("agenda", t.agenda), m.list("questions", t.questions);
  });
}
}  // namespace

bool knownCategory(std::string_view c) {
  for (const char* k : {"tasks", "groceries", "places", "writing", "meeting", "idea"}) if (c == k) return true;
  return false;
}

bool valid(const Mark& m) {
  if (m.metaphor.size() > 120 || m.metaphor.find_first_not_of(" \t\r\n") == std::string::npos) return false;
  if (m.strokes.empty() || m.strokes.size() > 3 || m.dots.size() > 4) return false;
  for (const Stroke& s : m.strokes) {
    if (s.width != kWidth || s.points.size() < 4 || s.points.size() > 14 || s.points.size() % 2) return false;
    for (int p : s.points) if (!within(p, 14, 186)) return false;
  }
  for (const Dot& d : m.dots) if (!within(d.x, 19, 181) || !within(d.y, 19, 181) || !within(d.radius, 3, 7)) return false;
  return true;
}

void write(json::Writer& w, const Insights& in) {
  w.object().member("title", in.title).member("topic", in.topic).member("mindMapCenter", in.center);
  w.member("madeBy", in.madeBy).member("takeaways", in.takeaways).member("mindMapBranches", in.branches);
  if (in.cost) w.member("estimatedCostUSD", *in.cost);
  if (in.mark && valid(*in.mark)) {
    w.key("visualMark").object().member("version", 1).member("metaphor", in.mark->metaphor).key("strokes").array();
    for (const Stroke& s : in.mark->strokes) {
      w.object().member("width", s.width).key("points").array();
      for (int p : s.points) w.value(p);
      w.endArray().endObject();
    }
    w.endArray().key("dots").array();
    for (const Dot& d : in.mark->dots) w.object().member("x", d.x).member("y", d.y).member("radius", d.radius).endObject();
    w.endArray().endObject();
  }
  if (in.actions && knownCategory(in.actions->category)) {
    const Actions& a = *in.actions;
    w.key("actions").object().member("category", a.category);
    pairs(w, "tasks", a.tasks, "title", "detail"), pairs(w, "groceries", a.groceries, "title", "detail");
    pairs(w, "places", a.places, "name", "query");
    if (a.writing) {
      w.key("writing").object().member("kind", a.writing->kind).member("title", a.writing->title);
      w.member("audience", a.writing->audience).member("draft", a.writing->draft).member("keyPoints", a.writing->keyPoints).endObject();
    }
    if (a.meeting) {
      w.key("meeting").object().member("topic", a.meeting->topic).member("when", a.meeting->when);
      w.member("attendees", a.meeting->attendees).member("agenda", a.meeting->agenda);
      w.member("questions", a.meeting->questions).endObject();
    }
    w.endObject();
  }
  if (in.reflection) {
    const Reflection& r = *in.reflection;
    w.key("reflection").object().member("opening", r.opening).member("insight", r.insight).member("question", r.question);
    w.member("nextSteps", r.nextSteps);
    if (!r.perspective.empty()) w.member("perspective", r.perspective);
    if (!r.madeBy.empty()) w.member("madeBy", r.madeBy);
    if (r.cost) w.member("estimatedCostUSD", *r.cost);
    w.endObject();
  }
  w.endObject();
}

std::string toJson(const Insights& insights) {
  std::string out;
  json::Writer w(out);
  write(w, insights);
  return out;
}

static std::optional<Insights> read(const json::Value& root, size_t most) {
  Fields f(&root, most);
  std::optional<Insights> in(std::in_place);
  f.text("title", in->title), f.text("topic", in->topic), f.text("mindMapCenter", in->center);
  f.text("madeBy", in->madeBy, false);                    // not in the provider's reply
  f.list("takeaways", in->takeaways), f.list("mindMapBranches", in->branches), f.cost(in->cost);
  if (const json::Value* v = f.get("visualMark")) {
    Fields m(v, most);
    readMark(m, in->mark.emplace());
    if (!m.ok()) in->mark.reset();
  }
  f.part("actions", [&](Fields& a) { readActions(a, in->actions.emplace()); });
  f.part("reflection", [&](Fields& r) {
    Reflection& t = in->reflection.emplace();
    r.text("opening", t.opening), r.text("insight", t.insight), r.text("question", t.question), r.list("nextSteps", t.nextSteps);
    r.text("perspective", t.perspective, false), r.text("madeBy", t.madeBy, false), r.cost(t.cost);
  });
  if (!f.ok()) in.reset();
  return in;
}

std::optional<Insights> insightsFromJson(std::string_view text) {
  const auto root = json::parse(text);
  if (!root) return std::nullopt;
  auto in = read(*root, kItemBytes);
  // Hardly ever: shorter and shorter texts until everything fits.
  for (size_t most = kItemBytes / 2; in && most >= 60 && text.size() > kInsightsBytes / 2 && toJson(*in).size() > kInsightsBytes; most /= 2)
    in = read(*root, most);
  return in;
}

}  // namespace model
