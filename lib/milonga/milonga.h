// milonga - event parsing for MilongaCal. Plain C++17, no Arduino headers,
// so it builds both for the ESP32 and natively for unit tests (pio test -e native).
//
// Input: Google Calendar API v3 events.list JSON
//   (singleEvents=true, timeZone=America/Los_Angeles,
//    fields=items(summary,description,location,start,end))
// Output: a list of Event with the display fields extracted best-effort.
#pragma once
#include <string>
#include <vector>

namespace milonga {

// Local (Pacific) wall-clock time, as Google returns it with timeZone=America/Los_Angeles.
struct LocalTime {
  int year = 0, month = 0, day = 0, hour = 0, minute = 0;
  bool allDay = false;          // "date" instead of "dateTime"
  bool valid() const { return year > 0; }
};

enum class Kind { Milonga, Practica, Other, Excluded };

// Prices split by what they buy. Empty string = not stated.
struct Fees {
  std::string cls;     // class / lesson only
  std::string event;   // the milonga or practica (dance only)
  std::string both;    // class + dance
  bool any() const { return !cls.empty() || !event.empty() || !both.empty(); }
};

struct Event {
  std::string title;            // display-cleaned (ASCII), as listed
  std::string name;             // title without the DJ / "@ venue" parts
  std::string venue;            // venue name (see extractVenue)
  std::string location;         // display-cleaned
  std::string description;      // HTML stripped, entities decoded, ASCII
  LocalTime start, end;
  Kind kind = Kind::Other;
  std::string dj;               // "" if not found
  std::string fee;              // e.g. "$20" or "$20/$30"; "" if not found
  Fees fees;                    // class / event / both breakdown
};

// ---- parsing -------------------------------------------------------------
// Parse the API JSON into events (all kinds, including Excluded). Returns
// false on malformed JSON; `error` gets a short reason.
bool parseEvents(const std::string &json, std::vector<Event> &out, std::string *error = nullptr);

// "2026-12-05T20:30:00-08:00" or "2026-12-05" (all-day)
LocalTime parseLocalTime(const std::string &iso, bool allDay);

// ---- field extraction (exposed for tests) -------------------------------
Kind classify(const std::string &title);
std::string extractDj(const std::string &title, const std::string &description);
std::string extractFee(const std::string &title, const std::string &description);
Fees extractFees(const std::string &description);
// Title without the DJ part and without "@ venue": "Milonga X - DJ Y" -> "Milonga X".
// If `venue` is non-empty, " at <venue>..." is dropped too.
std::string displayName(const std::string &title, const std::string &venue);
// Venue name: location up to the first comma; if the location is empty or
// starts with a street number, try the title ("@ X", " at X"), then a small
// alias table for known addresses, then the street itself.
// *fromTitle is set when the venue was taken from the title.
std::string extractVenue(const std::string &location, const std::string &title, bool *fromTitle = nullptr);

// HTML -> plain text: tags removed (<br>, </p>, </li> become newlines),
// entities decoded, whitespace collapsed per line, blank lines squeezed.
std::string htmlToText(const std::string &html);

// UTF-8 -> printable ASCII for the GFX fonts (0x20-0x7E): accented letters
// lose their accents, curly quotes and dashes become ASCII, emoji are dropped.
std::string toDisplayAscii(const std::string &utf8);

// ---- selection & formatting ----------------------------------------------
// Events to show for one calendar day: kind is Milonga/Practica/Other and the
// event STARTS on that day (a dance from 8pm to 12:30am belongs to its start day).
// Sorted by start time.
std::vector<Event> eventsForDay(const std::vector<Event> &all, int year, int month, int day);

// "8:30pm", "12:00am"
std::string formatTime(const LocalTime &t);
// "8:30pm-12:00am", or "all day"
std::string formatTimeRange(const LocalTime &start, const LocalTime &end);

const char *kindName(Kind k);

}  // namespace milonga
