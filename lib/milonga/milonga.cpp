#include "milonga.h"

#include <ArduinoJson.h>   // header-only; works on ESP32 and natively
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace milonga {

// ------------------------------------------------------------ helpers ----
static std::string lower(const std::string &s) {
  std::string r(s);
  for (char &c : r) c = (char)std::tolower((unsigned char)c);
  return r;
}

static bool contains(const std::string &hay, const char *needle) {
  return hay.find(needle) != std::string::npos;
}

static std::string trim(const std::string &s, const char *ws = " \t\r\n-:,|/") {
  size_t b = s.find_first_not_of(ws);
  if (b == std::string::npos) return "";
  size_t e = s.find_last_not_of(ws);
  return s.substr(b, e - b + 1);
}

// ------------------------------------------------------------ text -------
std::string toDisplayAscii(const std::string &in) {
  // Map of common multi-byte UTF-8 sequences -> ASCII.
  struct Map { const char *from, *to; };
  static const Map maps[] = {
    {"\xC3\xA1", "a"}, {"\xC3\xA9", "e"}, {"\xC3\xAD", "i"}, {"\xC3\xB3", "o"}, {"\xC3\xBA", "u"},
    {"\xC3\x81", "A"}, {"\xC3\x89", "E"}, {"\xC3\x8D", "I"}, {"\xC3\x93", "O"}, {"\xC3\x9A", "U"},
    {"\xC3\xB1", "n"}, {"\xC3\x91", "N"}, {"\xC3\xBC", "u"}, {"\xC3\xA8", "e"}, {"\xC3\xA0", "a"},
    {"\xC3\xA7", "c"}, {"\xC3\xB6", "o"}, {"\xC3\xA4", "a"},
    {"\xE2\x80\x98", "'"}, {"\xE2\x80\x99", "'"}, {"\xE2\x80\x9C", "\""}, {"\xE2\x80\x9D", "\""},
    {"\xE2\x80\x93", "-"}, {"\xE2\x80\x94", "-"}, {"\xE2\x80\xA6", "..."}, {"\xE2\x80\xA2", "*"},
    {"\xC2\xA0", " "}, {"\xC2\xB7", "*"}, {"\xE2\x84\xA2", ""}, {"\xC2\xAE", ""},
  };
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size();) {
    unsigned char c = (unsigned char)in[i];
    if (c < 0x80) {
      if (c == '\n' || (c >= 0x20 && c < 0x7F)) out += (char)c;
      else if (c == '\t') out += ' ';
      i++;
      continue;
    }
    bool mapped = false;
    for (const Map &m : maps) {
      size_t n = std::char_traits<char>::length(m.from);
      if (in.compare(i, n, m.from) == 0) { out += m.to; i += n; mapped = true; break; }
    }
    if (mapped) continue;
    // Unknown multi-byte char (emoji etc.): skip the whole sequence.
    size_t len = (c >= 0xF0) ? 4 : (c >= 0xE0) ? 3 : (c >= 0xC0) ? 2 : 1;
    i += len;
  }
  return out;
}

static void appendEntity(std::string &out, const std::string &ent) {
  if (ent == "amp") out += '&';
  else if (ent == "lt") out += '<';
  else if (ent == "gt") out += '>';
  else if (ent == "quot") out += '"';
  else if (ent == "apos" || ent == "#39") out += '\'';
  else if (ent == "nbsp") out += ' ';
  else if (!ent.empty() && ent[0] == '#') {
    long cp = (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X'))
                  ? std::strtol(ent.c_str() + 2, nullptr, 16)
                  : std::strtol(ent.c_str() + 1, nullptr, 10);
    // Encode as UTF-8; toDisplayAscii() maps or drops it later.
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
      out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F));
      out += (char)(0x80 | (cp & 0x3F));
    }
  } else {
    out += '&'; out += ent; out += ';';   // unknown: keep literally
  }
}

std::string htmlToText(const std::string &html) {
  // 1) tags -> nothing / newline, entities decoded
  std::string t;
  t.reserve(html.size());
  for (size_t i = 0; i < html.size();) {
    char c = html[i];
    if (c == '<') {
      size_t e = html.find('>', i);
      if (e == std::string::npos) break;
      std::string tag = lower(html.substr(i + 1, e - i - 1));
      std::string name = tag.substr(0, tag.find_first_of(" /\t"));
      if (!tag.empty() && tag[0] == '/') name = tag.substr(1, tag.find_first_of(" \t", 1) - 1);
      // <br> always breaks the line (so <br><br> makes a blank line). Block tags
      // only START a new line, so "</p><p>" doesn't create an empty one.
      bool block = name == "p" || name == "div" || name == "li" || name == "tr" ||
                   (name.size() == 2 && name[0] == 'h' && std::isdigit((unsigned char)name[1]));
      if (name == "br") t += '\n';
      else if (block && !t.empty() && t.back() != '\n') t += '\n';
      i = e + 1;
    } else if (c == '\xC2' && i + 1 < html.size() && html[i + 1] == '\xA0') {
      t += ' '; i += 2;                       // raw UTF-8 non-breaking space
    } else if (c == '&') {
      size_t e = html.find(';', i);
      if (e != std::string::npos && e - i <= 8) {
        appendEntity(t, html.substr(i + 1, e - i - 1));
        i = e + 1;
      } else {
        t += c; i++;
      }
    } else {
      t += c; i++;
    }
  }
  // 2) collapse spaces within lines, squeeze blank lines, trim
  std::string out, line;
  bool lastBlank = true;
  auto flush = [&]() {
    std::string l = trim(line, " \t\r");
    if (l.empty()) {
      if (!lastBlank) { out += '\n'; lastBlank = true; }
    } else {
      out += l; out += '\n'; lastBlank = false;
    }
    line.clear();
  };
  for (char c : t) {
    if (c == '\n') flush();
    else if (c == ' ' || c == '\t' || c == '\r') { if (!line.empty() && line.back() != ' ') line += ' '; }
    else line += c;
  }
  flush();
  return trim(out, "\n");
}

// ------------------------------------------------------------ time -------
LocalTime parseLocalTime(const std::string &iso, bool allDay) {
  LocalTime t;
  int y = 0, mo = 0, d = 0, h = 0, mi = 0;
  if (allDay) {
    if (std::sscanf(iso.c_str(), "%4d-%2d-%2d", &y, &mo, &d) != 3) return t;
  } else {
    if (std::sscanf(iso.c_str(), "%4d-%2d-%2dT%2d:%2d", &y, &mo, &d, &h, &mi) != 5) return t;
  }
  t.year = y; t.month = mo; t.day = d; t.hour = h; t.minute = mi; t.allDay = allDay;
  return t;
}

std::string formatTime(const LocalTime &t) {
  int h12 = t.hour % 12;
  if (h12 == 0) h12 = 12;
  char buf[12];
  std::snprintf(buf, sizeof(buf), "%d:%02d%s", h12, t.minute, t.hour < 12 ? "am" : "pm");
  return buf;
}

std::string formatTimeRange(const LocalTime &s, const LocalTime &e) {
  if (s.allDay) return "all day";
  if (!e.valid()) return formatTime(s);
  return formatTime(s) + "-" + formatTime(e);
}

// ------------------------------------------------------------ fields -----
Kind classify(const std::string &rawTitle) {
  const std::string t = lower(toDisplayAscii(rawTitle));   // "práctica" -> "practica"
  if (contains(t, "milong")) return Kind::Milonga;         // milonga, milonguita
  if (contains(t, "practica")) return Kind::Practica;      // incl. "Class & Practica"
  // Social-dance words win over class words: "Tango Party in the Park w/ lesson & dance"
  static const char *social[] = {"party", "dance", "social", "ball", "festival"};
  for (const char *w : social)
    if (contains(t, w)) return Kind::Other;
  static const char *excluded[] = {"class", "workshop", "seminar", "lesson", "intensive",
                                   "bootcamp", "private"};
  for (const char *w : excluded)
    if (contains(t, w)) return Kind::Excluded;
  return Kind::Other;   // dances without a keyword: "Monthly Tango", festivals, ...
}

// Finds "DJ" as a word (also "DJs"), returns the name after it, cut at the
// first delimiter. Works on display-ASCII text.
static std::string djFrom(const std::string &s) {
  for (size_t i = s.find("DJ"); i != std::string::npos; i = s.find("DJ", i + 2)) {
    bool startOk = (i == 0) || !std::isalnum((unsigned char)s[i - 1]);
    size_t j = i + 2;
    if (j < s.size() && (s[j] == 's' || s[j] == 'S')) j++;     // "DJs"
    if (j < s.size() && std::isalnum((unsigned char)s[j])) startOk = false;  // "DJango"
    if (j < s.size() && s[j] == '\'') startOk = false;                      // "DJ'd"
    if (!startOk) continue;
    while (j < s.size() && (s[j] == ':' || s[j] == ' ' || s[j] == '-')) j++;
    // Read the name until a delimiter.
    size_t k = j;
    while (k < s.size()) {
      char c = s[k];
      if (c == '\n' || c == '(' || c == ',' || c == '|' || c == '!' || c == '.' || c == ';' ||
          c == '[')
        break;
      if (c == ' ' && k + 1 < s.size()) {
        char n = s[k + 1];
        if (n == '-' || n == '/' || n == '@' || n == '|' || std::isdigit((unsigned char)n)) break;
        // Words that end a name: "DJ X at 5th Annual...", "DJ X for the breaks"
        if (s.compare(k, 4, " at ") == 0 || s.compare(k, 5, " for ") == 0 ||
            s.compare(k, 4, " on ") == 0)
          break;
      }
      k++;
    }
    std::string name = trim(s.substr(j, k - j), " \t\r\n-:,|/\"'");
    if (!name.empty() && name.size() <= 40) return name;
  }
  return "";
}

std::string extractDj(const std::string &title, const std::string &description) {
  std::string t = toDisplayAscii(title);
  std::string dj = djFrom(t);
  if (dj.empty()) dj = djFrom(toDisplayAscii(description));
  if (dj.empty()) {
    std::string lt = lower(t);
    if (contains(lt, "live music") || contains(lt, "live orchestra") || contains(lt, "live band"))
      return "Live music";
  }
  return dj;
}

// Collect up to two distinct "$N" / "$N.NN" amounts: title first, then description.
std::string extractFee(const std::string &title, const std::string &description) {
  std::vector<std::string> found;
  for (const std::string *src : {&title, &description}) {
    const std::string &s = *src;
    for (size_t i = s.find('$'); i != std::string::npos && found.size() < 2; i = s.find('$', i + 1)) {
      size_t j = i + 1;
      while (j < s.size() && std::isdigit((unsigned char)s[j])) j++;
      if (j == i + 1) continue;                               // "$" without digits
      if (j + 2 < s.size() && s[j] == '.' && std::isdigit((unsigned char)s[j + 1]) &&
          std::isdigit((unsigned char)s[j + 2]) && s.compare(j, 3, ".00") != 0)
        j += 3;                                               // keep cents unless .00
      std::string amt = s.substr(i, j - i);
      if (std::find(found.begin(), found.end(), amt) == found.end()) found.push_back(amt);
    }
  }
  if (found.empty()) {
    std::string l = lower(title + " " + description);
    if (contains(l, "free admission") || contains(l, "no cover") || contains(l, "free entry"))
      return "free";
    return "";
  }
  return found.size() == 1 ? found[0] : found[0] + "/" + found[1];
}

// ------------------------------------------------------- fee breakdown ---
// Description -> phrases (split at newline, '|', ',', ';'). Each "$N" is
// labelled by the words between the previous amount (or phrase start) and the
// next amount (or phrase end): "Class $25 | Dance $15 | Both $35",
// "$20 lesson + dance, $10 dance only", "$20 for the dance | $30 for class and dance".
static bool anyWord(const std::string &ctx, std::initializer_list<const char *> words) {
  for (const char *w : words)
    if (contains(ctx, w)) return true;
  return false;
}

Fees extractFees(const std::string &description) {
  Fees f;
  std::string firstUnlabelled;
  std::string d = description;
  for (char &c : d)
    if (c == '|' || c == ',' || c == ';') c = '\n';
  size_t ls = 0;
  while (ls <= d.size()) {
    size_t le = d.find('\n', ls);
    if (le == std::string::npos) le = d.size();
    const std::string phrase = lower(d.substr(ls, le - ls));
    ls = le + 1;

    // positions of every "$<digits>" in the phrase
    std::vector<std::pair<size_t, size_t>> amts;   // [start, end)
    for (size_t i = phrase.find('$'); i != std::string::npos; i = phrase.find('$', i + 1)) {
      size_t j = i + 1;
      while (j < phrase.size() && std::isdigit((unsigned char)phrase[j])) j++;
      if (j == i + 1) continue;
      if (j + 2 < phrase.size() && phrase[j] == '.' && std::isdigit((unsigned char)phrase[j + 1]) &&
          std::isdigit((unsigned char)phrase[j + 2]) && phrase.compare(j, 3, ".00") != 0)
        j += 3;                                   // keep cents unless ".00"
      amts.push_back({i, j});
    }
    for (size_t k = 0; k < amts.size(); k++) {
      size_t b = (k == 0) ? 0 : amts[k - 1].second;
      size_t e = (k + 1 < amts.size()) ? amts[k + 1].first : phrase.size();
      const std::string ctx = phrase.substr(b, e - b);
      std::string amt = phrase.substr(amts[k].first, amts[k].second - amts[k].first);
      if (anyWord(ctx, {"student", "member", "senior", "vip", "table", "extra", "discount",
                        "package", "pass", "series", "month", "under ", "kids", "child", "parking"}))
        continue;
      bool cls = anyWord(ctx, {"class", "lesson", "workshop", "clase", "leccion"});
      bool dance = anyWord(ctx, {"dance", "milonga", "practica", "entrance", "entrada", "admission",
                                 "cover", "door", "social", "entry"});
      bool both = anyWord(ctx, {"both", "combo", "class+", "class +"}) || (cls && dance);
      std::string *slot = both ? &f.both : cls ? &f.cls : dance ? &f.event : nullptr;
      if (slot) {
        if (slot->empty()) *slot = amt;
      } else if (firstUnlabelled.empty()) {
        firstUnlabelled = amt;
      }
    }
    if (le == d.size()) break;
  }
  if (f.event.empty() && !firstUnlabelled.empty()) f.event = firstUnlabelled;
  return f;
}

// ------------------------------------------------------- name & venue ----
static bool startsWithDigit(const std::string &s) {
  return !s.empty() && std::isdigit((unsigned char)s[0]);
}

// Text after `marker` up to the first of the stop strings (or end).
static std::string after(const std::string &s, size_t from, std::initializer_list<const char *> stops) {
  size_t end = s.size();
  for (const char *st : stops) {
    size_t p = s.find(st, from);
    if (p != std::string::npos && p < end) end = p;
  }
  return trim(s.substr(from, end - from), " -:,|/!");
}

// Known addresses whose calendar location has no venue name.
static const char *aliasFor(const std::string &street) {
  struct Alias { const char *prefix, *name; };
  static const Alias aliases[] = {
    {"915 E Pine St", "Reverie Ballroom"},
  };
  for (const Alias &a : aliases)
    if (street.compare(0, std::char_traits<char>::length(a.prefix), a.prefix) == 0) return a.name;
  return nullptr;
}

std::string extractVenue(const std::string &location, const std::string &title, bool *fromTitle) {
  if (fromTitle) *fromTitle = false;
  std::string first = trim(location.substr(0, location.find(',')), " ");
  if (!first.empty() && !startsWithDigit(first)) return first;   // "Greenwood Masonic Lodge, ..."

  if (!first.empty())
    if (const char *a = aliasFor(first)) return a;               // "915 E Pine St" -> Reverie

  // From the title: "... @ Dance Underground / DJ ..." or "... at Dance Underground DJ: ..."
  size_t p = title.find(" @ ");
  if (p != std::string::npos) {
    std::string v = after(title, p + 3, {" - ", " / ", " DJ", " w/ ", " with ", " (", "!"});
    if (!v.empty()) { if (fromTitle) *fromTitle = true; return v; }
  }
  p = title.find(" at ");
  if (p != std::string::npos) {
    std::string v = after(title, p + 4, {" - ", " / ", " DJ", " w/ ", " with ", " (", "!"});
    if (!v.empty() && std::isupper((unsigned char)v[0])) { if (fromTitle) *fromTitle = true; return v; }
  }
  return first;   // street address, or "" when the location is empty
}

std::string displayName(const std::string &title, const std::string &venue) {
  std::string t = title;
  // "DJ Tom Lee @ Reverie Ballroom Monthly Tango": DJ first, event after "@"/" - "
  if (t.compare(0, 3, "DJ ") == 0 || t.compare(0, 4, "DJs ") == 0) {
    size_t p = t.find(" @ ");
    if (p == std::string::npos) p = t.find(" - ");
    if (p != std::string::npos) t = t.substr(p + 3);
  } else {
    // Cut at the DJ marker ("DJ" as a word), then back over its connector.
    for (size_t i = t.find("DJ"); i != std::string::npos; i = t.find("DJ", i + 2)) {
      bool word = (i == 0 || !std::isalnum((unsigned char)t[i - 1])) &&
                  (i + 2 >= t.size() || !std::isalnum((unsigned char)t[i + 2]) || t[i + 2] == 's');
      if (!word) continue;
      t = t.substr(0, i);
      size_t w = t.find(" w/ ");                      // "... w/ host Michelle B & DJ Danni"
      if (w != std::string::npos) t = t.substr(0, w);
      break;
    }
  }
  size_t at = t.find(" @ ");                          // "Thursday Night Practica @ Dance Underground"
  if (at != std::string::npos) t = t.substr(0, at);
  if (!venue.empty()) {                              // "Saturday Night Milonga at Dance Underground"
    size_t a = t.find(" at " + venue);
    if (a != std::string::npos) t = t.substr(0, a);
  }
  // Trailing connectors left behind: " -", " /", " &", " with", " w/", ":"
  for (bool changed = true; changed;) {
    changed = false;
    std::string before = t;
    t = trim(t, " -:,|/&");
    for (const char *suf : {" with", " w/", " and", " feat.", " ft."}) {
      size_t n = std::char_traits<char>::length(suf);
      if (t.size() > n && t.compare(t.size() - n, n, suf) == 0) t = t.substr(0, t.size() - n);
    }
    changed = (t != before);
  }
  return t.empty() ? title : t;
}

const char *kindName(Kind k) {
  switch (k) {
    case Kind::Milonga:  return "milonga";
    case Kind::Practica: return "practica";
    case Kind::Other:    return "event";
    default:             return "excluded";
  }
}

// ------------------------------------------------------------ JSON -------
bool parseEvents(const std::string &json, std::vector<Event> &out, std::string *error) {
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, json);
  if (err) {
    if (error) *error = err.c_str();
    return false;
  }
  JsonArrayConst items = doc["items"].as<JsonArrayConst>();
  if (items.isNull()) {                     // no events in the window: valid, empty
    if (doc["error"].is<JsonObjectConst>()) {
      if (error) *error = doc["error"]["message"] | "API error";
      return false;
    }
    return true;
  }
  for (JsonObjectConst it : items) {
    if (std::string(it["status"] | "") == "cancelled") continue;
    Event e;
    std::string rawTitle = it["summary"] | "";
    std::string rawDesc = it["description"] | "";
    std::string rawLoc = it["location"] | "";

    if (it["start"]["dateTime"].is<const char *>())
      e.start = parseLocalTime(it["start"]["dateTime"].as<const char *>(), false);
    else
      e.start = parseLocalTime(it["start"]["date"] | "", true);
    if (it["end"]["dateTime"].is<const char *>())
      e.end = parseLocalTime(it["end"]["dateTime"].as<const char *>(), false);
    else
      e.end = parseLocalTime(it["end"]["date"] | "", true);

    e.title = trim(toDisplayAscii(rawTitle), " ");
    e.location = trim(toDisplayAscii(rawLoc), " ");
    e.description = toDisplayAscii(htmlToText(rawDesc));
    e.kind = classify(rawTitle);
    e.dj = extractDj(rawTitle, e.description);
    e.fee = extractFee(e.title, e.description);
    e.fees = extractFees(e.description);
    e.venue = extractVenue(e.location, e.title);
    e.name = displayName(e.title, e.venue);
    out.push_back(std::move(e));
  }
  return true;
}

// ------------------------------------------------------------ select -----
static long key(const LocalTime &t) {
  return ((((long)t.year * 13 + t.month) * 32 + t.day) * 24 + t.hour) * 60 + t.minute;
}

std::vector<Event> eventsForDay(const std::vector<Event> &all, int y, int m, int d) {
  std::vector<Event> r;
  for (const Event &e : all) {
    if (e.kind == Kind::Excluded) continue;
    if (e.start.year == y && e.start.month == m && e.start.day == d) r.push_back(e);
  }
  std::stable_sort(r.begin(), r.end(),
                   [](const Event &a, const Event &b) { return key(a.start) < key(b.start); });
  return r;
}

}  // namespace milonga
