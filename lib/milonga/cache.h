// cache - the compact, display-ready event list kept in flash between wakes.
// Plain C++17 (unit-tested natively). Format: UTF-8-free ASCII text, one line
// per event, tab-separated, so it can be inspected and is easy to evolve.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "milonga.h"
#include "schedule.h"

namespace milonga {

struct CachedEvent {
  Ymd date;                  // start day (local)
  int startMin = 0;          // minutes after that day's midnight
  int endMin = 0;            // may exceed 1440 (ends after midnight)
  Kind kind = Kind::Other;
  std::string name, dj, venue, time;   // time = "8:30pm-12:00am"
  Fees fees;
};

struct Cache {
  int64_t fetchedAt = 0;     // epoch seconds of the fetch that produced it
  Ymd from, to;              // days covered (inclusive)
  std::vector<CachedEvent> events;   // sorted by date, then start
  bool empty() const { return from.y == 0; }
  bool covers(const Ymd &d) const { return !empty() && ymdKey(d) >= ymdKey(from) && ymdKey(d) <= ymdKey(to); }
};

// Keep the displayable events (not Excluded) that start within [from, to].
Cache buildCache(const std::vector<Event> &events, const Ymd &from, const Ymd &to, int64_t fetchedAt);

std::string serializeCache(const Cache &c);
bool deserializeCache(const std::string &s, Cache &out);

// Hash of what the screen would show (events + coverage, NOT fetchedAt), so an
// unchanged calendar means no flash write and no redraw.
uint32_t contentHash(const Cache &c);

// Events of one day, sorted by start.
std::vector<const CachedEvent *> eventsOn(const Cache &c, const Ymd &d);

// Rows for the fee block: {"Class","$25"}, {"Practica","$15"}, {"Both","$35"};
// without a class-only price the combined one is {"w/ Class","$20"};
// {"Fee","?"} when nothing was found.
struct FeeRow { std::string label, amount; };
std::vector<FeeRow> feeRows(const CachedEvent &e);

// "Milonga" / "Practica" / "Dance"
const char *kindLabel(Kind k);

}  // namespace milonga
