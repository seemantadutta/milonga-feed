#include "schedule.h"

namespace milonga {

// Howard Hinnant's days_from_civil / civil_from_days.
long daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned)(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (long)doe - 719468;
}

Ymd civilFromDays(long z) {
  z += 719468;
  const long era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned)(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  Ymd r;
  r.d = (int)(doy - (153 * mp + 2) / 5 + 1);
  r.m = (int)(mp < 10 ? mp + 3 : mp - 9);
  r.y = (int)(yoe + era * 400 + (r.m <= 2));
  return r;
}

Ymd addDays(const Ymd &a, int n) { return civilFromDays(daysFromCivil(a.y, a.m, a.d) + n); }
int weekday(const Ymd &a) {
  long z = daysFromCivil(a.y, a.m, a.d);
  return (int)((z % 7 + 11) % 7);             // 1970-01-01 was a Thursday (4)
}
int daysBetween(const Ymd &a, const Ymd &b) {
  return (int)(daysFromCivil(b.y, b.m, b.d) - daysFromCivil(a.y, a.m, a.d));
}

bool isFetchHour(int h) { return h >= 7 && h <= 23; }
bool isWakeHour(int h) { return h == 0 || isFetchHour(h); }

static const int EARLY_S = 120;   // accept wakes up to 2 min before the hour
static const int LATE_S = 5;      // aim a little after the hour

int slotHour(int h, int m, int s) {
  int t = h * 3600 + m * 60 + s + EARLY_S;
  return (t / 3600) % 24;
}

uint32_t secondsUntilNextWake(int h, int m, int s) {
  int now = h * 3600 + m * 60 + s;
  int slot = slotHour(h, m, s);
  // the slot's start, as seconds from today's midnight (may be tomorrow 00:00)
  int slotStart = (now + EARLY_S) / 3600 * 3600;
  int next = slotStart + 3600;
  int nh = slot + 1;
  while (!isWakeHour(nh % 24)) { next += 3600; nh++; }
  return (uint32_t)(next - now + LATE_S);
}

}  // namespace milonga
