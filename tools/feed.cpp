// feed - runs the MilongaCal parser (lib/milonga) on the command line.
//
// stdin : {"items":[...]} in the Google Calendar API v3 events.list shape
//         (summary, description, location, start, end, status), as written
//         by scripts/ics_to_items.py.
// argv  : FROM TO   window as YYYYMMDD keys, inclusive (Pacific dates)
// stdout: a JSON array with ONE entry per input item, same order. An entry is
//         null when the device would not show the event (class/workshop,
//         cancelled, outside the window); otherwise the display fields exactly
//         as the eINK screen gets them (buildCache + feeRows).
#include <ArduinoJson.h>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#include "cache.h"
#include "milonga.h"
#include "schedule.h"

using namespace milonga;

static Ymd fromKey(long k) { return Ymd{(int)(k / 10000), (int)(k / 100 % 100), (int)(k % 100)}; }

static const char *kindId(Kind k) {
  switch (k) {
    case Kind::Milonga:  return "milonga";
    case Kind::Practica: return "practica";
    default:             return "event";
  }
}

int main(int argc, char **argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: feed FROM_YYYYMMDD TO_YYYYMMDD < items.json\n");
    return 2;
  }
  const Ymd from = fromKey(std::strtol(argv[1], nullptr, 10));
  const Ymd to = fromKey(std::strtol(argv[2], nullptr, 10));

  std::string in((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
  JsonDocument src;
  if (deserializeJson(src, in)) {
    std::fprintf(stderr, "feed: bad input JSON\n");
    return 1;
  }

  JsonDocument out;
  JsonArray arr = out.to<JsonArray>();
  for (JsonObjectConst item : src["items"].as<JsonArrayConst>()) {
    // Parse this one item on its own, so the output lines up with the input.
    JsonDocument one;
    one["items"].add(item);
    std::string single;
    serializeJson(one, single);
    std::vector<Event> evs;
    std::string err;
    if (!parseEvents(single, evs, &err) || evs.empty()) { arr.add(nullptr); continue; }

    Cache c = buildCache(evs, from, to, 0);
    if (c.events.empty()) { arr.add(nullptr); continue; }
    const CachedEvent &e = c.events.front();

    JsonObject o = arr.add<JsonObject>();
    char date[11];
    std::snprintf(date, sizeof(date), "%04d-%02d-%02d", e.date.y, e.date.m, e.date.d);
    o["date"] = date;
    o["startMin"] = e.startMin;
    o["endMin"] = e.endMin;
    o["kind"] = kindId(e.kind);
    o["name"] = e.name;
    o["dj"] = e.dj;
    o["venue"] = e.venue;
    o["time"] = e.time;
    JsonArray rows = o["fees"].to<JsonArray>();
    for (const FeeRow &r : feeRows(e)) {
      JsonArray row = rows.add<JsonArray>();
      row.add(r.label);
      row.add(r.amount);
    }
  }
  serializeJson(out, std::cout);
  std::cout << "\n";
  return 0;
}
