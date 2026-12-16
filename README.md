# milonga-feed

An hourly JSON feed of Seattle milongas and practicas, built from the
[All Seattle Tango](https://allseattletango.com) public Google Calendar.
No API key is used anywhere.

**Feed URL:** `https://raw.githubusercontent.com/seemantadutta/milonga-feed/data/events.json`

## How it works

1. A GitHub Action runs 4 times a day (about 7am, noon, 4pm and 7pm Pacific).
2. It downloads the calendar's public iCal feed and expands recurring events for the next 30 days (Pacific time).
3. Each event goes through `lib/milonga`, the same parser the MilongaCal eINK display uses, to pull out the name, DJ, venue, time and fees.
4. The result is force-pushed as `events.json` to the `data` branch (one commit, no history).

## events.json

```json
{
  "version": 1,
  "fetchedAt": 1797404850,
  "from": "2026-12-15",
  "to": "2027-01-14",
  "events": [
    {
      "date": "2026-12-19",
      "startMin": 1260,
      "endMin": 1500,
      "kind": "milonga",
      "name": "Saturday Night Milonga",
      "dj": "Jiyub Lee",
      "venue": "Dance Underground",
      "time": "9:00pm-1:00am",
      "fees": [["Class", "$20"], ["Milonga", "$15"]],
      "url": "https://www.google.com/calendar/event?eid=..."
    }
  ]
}
```

`kind` is `milonga`, `practica` or `event`. Classes and workshops are left out.
`startMin`/`endMin` are minutes after midnight of `date` (`endMin` can pass 1440).
`fees` holds the rows the eINK display shows; `[["Fee", "?"]]` when none were found.

## Local run

```sh
pip install -r scripts/requirements.txt
g++ -std=gnu++17 -O2 -Ilib/milonga -Ithird_party tools/feed.cpp lib/milonga/*.cpp -o feed
python scripts/build_feed.py ./feed events.json
```

`lib/milonga` is copied from the MilongaCal project. `third_party/ArduinoJson.h` is
[ArduinoJson](https://arduinojson.org) 7.2.1 (MIT).
