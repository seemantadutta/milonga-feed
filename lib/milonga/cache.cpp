#include "cache.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace milonga {

Cache buildCache(const std::vector<Event> &events, const Ymd &from, const Ymd &to, int64_t fetchedAt) {
  Cache c;
  c.fetchedAt = fetchedAt;
  c.from = from;
  c.to = to;
  for (const Event &e : events) {
    if (e.kind == Kind::Excluded || !e.start.valid()) continue;
    Ymd d{e.start.year, e.start.month, e.start.day};
    if (ymdKey(d) < ymdKey(from) || ymdKey(d) > ymdKey(to)) continue;
    CachedEvent ce;
    ce.date = d;
    ce.kind = e.kind;
    ce.startMin = e.start.allDay ? 0 : e.start.hour * 60 + e.start.minute;
    if (e.end.valid()) {
      int dd = daysBetween(d, Ymd{e.end.year, e.end.month, e.end.day});
      ce.endMin = e.end.allDay ? dd * 1440 : dd * 1440 + e.end.hour * 60 + e.end.minute;
    } else {
      ce.endMin = ce.startMin + 180;
    }
    ce.name = e.name.empty() ? e.title : e.name;
    ce.dj = e.dj;
    ce.venue = e.venue;
    ce.time = formatTimeRange(e.start, e.end);
    ce.fees = e.fees;
    c.events.push_back(std::move(ce));
  }
  std::stable_sort(c.events.begin(), c.events.end(), [](const CachedEvent &a, const CachedEvent &b) {
    long ka = ymdKey(a.date), kb = ymdKey(b.date);
    return ka != kb ? ka < kb : a.startMin < b.startMin;
  });
  return c;
}

static std::string clean(const std::string &s) {   // no tabs/newlines inside a field
  std::string r = s;
  for (char &ch : r)
    if (ch == '\t' || ch == '\n' || ch == '\r') ch = ' ';
  return r;
}

static std::string eventLines(const Cache &c) {
  std::string out;
  char head[48];
  for (const CachedEvent &e : c.events) {
    snprintf(head, sizeof(head), "%ld\t%d\t%d\t%d\t", ymdKey(e.date), e.startMin, e.endMin, (int)e.kind);
    out += head;
    for (const std::string *f : {&e.name, &e.dj, &e.venue, &e.time, &e.fees.cls, &e.fees.event, &e.fees.both}) {
      out += clean(*f);
      out += f == &e.fees.both ? '\n' : '\t';
    }
  }
  return out;
}

std::string serializeCache(const Cache &c) {
  char head[80];
  snprintf(head, sizeof(head), "MC1\t%lld\t%ld\t%ld\n", (long long)c.fetchedAt, ymdKey(c.from), ymdKey(c.to));
  return head + eventLines(c);
}

static Ymd fromKey(long k) { return Ymd{(int)(k / 10000), (int)(k / 100 % 100), (int)(k % 100)}; }

static std::vector<std::string> splitTabs(const std::string &line) {
  std::vector<std::string> f;
  size_t s = 0;
  for (;;) {
    size_t t = line.find('\t', s);
    f.push_back(line.substr(s, t == std::string::npos ? std::string::npos : t - s));
    if (t == std::string::npos) break;
    s = t + 1;
  }
  return f;
}

bool deserializeCache(const std::string &s, Cache &out) {
  Cache c;
  size_t pos = 0;
  bool first = true;
  while (pos < s.size()) {
    size_t nl = s.find('\n', pos);
    if (nl == std::string::npos) nl = s.size();
    std::vector<std::string> f = splitTabs(s.substr(pos, nl - pos));
    pos = nl + 1;
    if (first) {
      if (f.size() != 4 || f[0] != "MC1") return false;
      c.fetchedAt = std::strtoll(f[1].c_str(), nullptr, 10);
      c.from = fromKey(std::strtol(f[2].c_str(), nullptr, 10));
      c.to = fromKey(std::strtol(f[3].c_str(), nullptr, 10));
      first = false;
      continue;
    }
    if (f.size() == 1 && f[0].empty()) continue;
    if (f.size() != 11) return false;
    CachedEvent e;
    e.date = fromKey(std::strtol(f[0].c_str(), nullptr, 10));
    e.startMin = std::atoi(f[1].c_str());
    e.endMin = std::atoi(f[2].c_str());
    int k = std::atoi(f[3].c_str());
    if (k < 0 || k > 3) return false;
    e.kind = (Kind)k;
    e.name = f[4]; e.dj = f[5]; e.venue = f[6]; e.time = f[7];
    e.fees.cls = f[8]; e.fees.event = f[9]; e.fees.both = f[10];
    c.events.push_back(std::move(e));
  }
  if (first) return false;
  out = std::move(c);
  return true;
}

uint32_t contentHash(const Cache &c) {
  char cover[40];
  snprintf(cover, sizeof(cover), "%ld-%ld\n", ymdKey(c.from), ymdKey(c.to));
  std::string s = cover + eventLines(c);
  uint32_t h = 2166136261u;                      // FNV-1a
  for (unsigned char ch : s) { h ^= ch; h *= 16777619u; }
  return h;
}

std::vector<const CachedEvent *> eventsOn(const Cache &c, const Ymd &d) {
  std::vector<const CachedEvent *> r;
  for (const CachedEvent &e : c.events)
    if (ymdKey(e.date) == ymdKey(d)) r.push_back(&e);
  return r;
}

const char *kindLabel(Kind k) {
  switch (k) {
    case Kind::Milonga:  return "Milonga";
    case Kind::Practica: return "Practica";
    default:             return "Dance";
  }
}

std::vector<FeeRow> feeRows(const CachedEvent &e) {
  std::vector<FeeRow> r;
  if (!e.fees.cls.empty()) r.push_back({"Class", e.fees.cls});
  if (!e.fees.event.empty()) r.push_back({kindLabel(e.kind), e.fees.event});
  // "Both" only reads right next to a Class row; alone it is "w/ Class".
  if (!e.fees.both.empty()) r.push_back({e.fees.cls.empty() ? "w/ Class" : "Both", e.fees.both});
  if (r.empty()) r.push_back({"Fee", "?"});
  return r;
}

}  // namespace milonga
