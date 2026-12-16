// schedule - date math and the hourly wake plan. Plain C++17 (unit-tested natively).
#pragma once
#include <cstdint>

namespace milonga {

// ---- civil dates (proleptic Gregorian, no time zones) ---------------------
struct Ymd {
  int y, m, d;
  Ymd(int y_ = 0, int m_ = 0, int d_ = 0) : y(y_), m(m_), d(d_) {}
};
long daysFromCivil(int y, int m, int d);        // days since 1970-01-01
Ymd civilFromDays(long days);
Ymd addDays(const Ymd &a, int n);
int weekday(const Ymd &a);                      // 0 = Sunday
int daysBetween(const Ymd &a, const Ymd &b);    // b - a
inline long ymdKey(const Ymd &a) { return a.y * 10000L + a.m * 100 + a.d; }

// ---- wake plan ------------------------------------------------------------
// The device wakes on the hour. 07:00-23:00 it fetches; 00:00 it only redraws
// (the day changed); 01:00-06:00 it stays asleep.
bool isFetchHour(int hour);
bool isWakeHour(int hour);

// Which hourly slot a wake belongs to. The RTC clock drifts in deep sleep, so a
// wake at 06:58:40 counts as the 07:00 slot: up to 2 minutes early is accepted.
int slotHour(int hour, int minute, int second);

// Seconds from now (local wall clock) to the next wake slot after the current
// one, landing a few seconds after the hour.
uint32_t secondsUntilNextWake(int hour, int minute, int second);

}  // namespace milonga
