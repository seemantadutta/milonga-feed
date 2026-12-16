#!/usr/bin/env python3
"""Build events.json from the All Seattle Tango public calendar. No API key.

1. Download the calendar's public iCal feed.
2. Expand recurring events (RRULE, EXDATE, moved instances) for today .. today+DAYS
   in Pacific time: the same thing the Calendar API's singleEvents=true does.
3. Hand each instance, in the Calendar API's JSON shape, to the MilongaCal parser
   (lib/milonga, built as ./feed) so the phone shows exactly what the eINK
   device shows.
4. Write a small JSON file for widgets.

Usage: build_feed.py FEED_BINARY OUT_JSON [ICS_FILE]
(ICS_FILE is for local testing; without it the feed is downloaded.)
"""
import base64
import datetime as dt
import json
import subprocess
import sys
import urllib.request
from zoneinfo import ZoneInfo

import icalendar
import recurring_ical_events

# The public "Milongas and Practicas" calendar shown on allseattletango.com.
# Not a personal calendar: anyone who opens the site's calendar page sees it.
CAL_ID = "303dv79v9olf53l5lv2kle2ivs@group.calendar.google.com"
ICS_URL = ("https://calendar.google.com/calendar/ical/"
           + CAL_ID.replace("@", "%40") + "/public/basic.ics")
TZ = ZoneInfo("America/Los_Angeles")
DAYS = 30  # same window as the device (DAYS_AHEAD)


def iso(value):
    """iCal DTSTART/DTEND value -> Calendar API {"dateTime"} or {"date"}."""
    if isinstance(value, dt.datetime):
        if value.tzinfo is None:
            value = value.replace(tzinfo=TZ)
        return {"dateTime": value.astimezone(TZ).isoformat()}
    return {"date": value.isoformat()}


def event_link(ev):
    """Best-effort link to the event's page on Google Calendar."""
    uid = str(ev.get("UID", ""))
    if not uid:
        return None
    base = uid.split("@")[0]
    rid = ev.get("RECURRENCE-ID")
    if rid is not None or ev.get("RRULE") is not None:
        start = (rid or ev.get("DTSTART")).dt
        if isinstance(start, dt.datetime):
            base += "_" + start.astimezone(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        else:
            base += "_" + start.strftime("%Y%m%d")
    eid = base64.urlsafe_b64encode(f"{base} {CAL_ID}".encode()).decode().rstrip("=")
    return "https://www.google.com/calendar/event?eid=" + eid


def main():
    feed_bin, out_path = sys.argv[1], sys.argv[2]
    if len(sys.argv) > 3:
        ics = open(sys.argv[3], "rb").read()
    else:
        req = urllib.request.Request(ICS_URL, headers={"User-Agent": "milonga-feed"})
        ics = urllib.request.urlopen(req, timeout=60).read()
    cal = icalendar.Calendar.from_ical(ics)

    now = dt.datetime.now(TZ)
    first = now.date()
    last = first + dt.timedelta(days=DAYS)
    lo = dt.datetime.combine(first, dt.time(), TZ)
    hi = dt.datetime.combine(last + dt.timedelta(days=1), dt.time(), TZ)

    items, links = [], []
    for ev in recurring_ical_events.of(cal).between(lo, hi):
        if str(ev.get("STATUS", "")).upper() == "CANCELLED":
            continue
        start = ev.get("DTSTART")
        if start is None:
            continue
        end = ev.get("DTEND")
        items.append({
            "summary": str(ev.get("SUMMARY", "")),
            "description": str(ev.get("DESCRIPTION", "")),
            "location": str(ev.get("LOCATION", "")),
            "start": iso(start.dt),
            "end": iso(end.dt) if end is not None else iso(start.dt),
        })
        links.append(event_link(ev))

    window = [first.strftime("%Y%m%d"), last.strftime("%Y%m%d")]
    run = subprocess.run([feed_bin, *window], input=json.dumps({"items": items}),
                         capture_output=True, text=True, check=True)
    parsed = json.loads(run.stdout)

    events = []
    for e, url in zip(parsed, links):
        if e is None:
            continue
        if url:
            e["url"] = url
        events.append(e)
    events.sort(key=lambda e: (e["date"], e["startMin"]))

    doc = {
        "version": 1,
        "source": "allseattletango.com public calendar",
        "fetchedAt": int(now.timestamp()),
        "from": first.isoformat(),
        "to": last.isoformat(),
        "events": events,
    }
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(doc, f, ensure_ascii=False, separators=(",", ":"))
    print(f"{len(items)} instances in window, {len(events)} shown, "
          f"{len(json.dumps(doc))} bytes")


if __name__ == "__main__":
    main()
