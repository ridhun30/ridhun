// Run: TZ=Europe/London node --test display/test/
const test = require("node:test"), assert = require("node:assert");
const D = require("../data.js");
const cfg = { daysAhead: 2, hidePrivateTitles: true };
const now = new Date(2026, 6, 10, 12, 0); // local noon
const ev = (subject, s, e, extra) => ({ subject, start: { dateTime: s }, end: { dateTime: e }, ...extra });
const z = d => d.toISOString().slice(0, 19) + ".0000000";
const titles = d => d.events.map(e => e.title);

test("all-day events stay on their own date in any time zone", () => {
  const days = D.groupByDay([ev("Off", "2026-07-11T00:00:00.0000000", "2026-07-12T00:00:00.0000000", { isAllDay: true })], now, cfg);
  assert.deepEqual(days.map(titles), [[], ["Off"], []]);
});
test("timed events convert from UTC; multi-day events repeat", () => {
  const days = D.groupByDay([ev("Trip", z(new Date(2026, 6, 10, 22)), z(new Date(2026, 6, 11, 9))),
    ev("Late", z(new Date(2026, 6, 10, 23, 30)), z(new Date(2026, 6, 11, 0, 0)))], now, cfg);
  assert.deepEqual(days.map(titles), [["Trip", "Late"], ["Trip"], []]);
  assert.equal(days[0].events[0].start.getHours(), 22);
});
test("cancelled events are dropped and private ones hide title and place", () => {
  const s = z(now), e = z(new Date(2026, 6, 10, 13));
  const days = D.groupByDay([ev("X", s, e, { isCancelled: true }), ev("Secret", s, e, { sensitivity: "private", location: { displayName: "Clinic" } })], now, cfg);
  assert.deepEqual(titles(days[0]), ["Private"]);
  assert.equal(days[0].events[0].place, "");
});
test("reminders: overdue, today (important first), undated last, completed gone", () => {
  const due = s => ({ dateTime: s + "T00:00:00.0000000" });
  const r = D.toReminders([{ title: "undated" }, { title: "b", dueDateTime: due("2026-07-10") },
    { title: "c", importance: "high", dueDateTime: due("2026-07-10") }, { title: "old", dueDateTime: due("2026-07-09") },
    { title: "done", status: "completed" }], now);
  assert.deepEqual(r.map(t => t.title), ["old", "c", "b", "undated"]);
  assert.deepEqual(r.map(t => t.overdue), [true, false, false, false]);
});
