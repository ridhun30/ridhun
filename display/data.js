// Turns Microsoft Graph responses into what the page draws. No DOM, no network.
(function (root) {
  "use strict";

  // Graph sends UTC times with 7 decimals and no zone suffix.
  function utc(s) { return new Date(s.slice(0, 19) + "Z"); }
  // All-day events and due dates are calendar dates: never shift them by time zone.
  function dateOnly(s) {
    var p = s.slice(0, 10).split("-").map(Number);
    return new Date(p[0], p[1] - 1, p[2]);
  }
  function startOfDay(d) { return new Date(d.getFullYear(), d.getMonth(), d.getDate()); }
  function addDays(d, n) { return new Date(d.getFullYear(), d.getMonth(), d.getDate() + n); }

  function toEvent(raw, cfg) {
    var conv = raw.isAllDay ? dateOnly : utc;
    var hidden = cfg.hidePrivateTitles && (raw.sensitivity === "private" || raw.sensitivity === "confidential");
    return {
      title: hidden ? "Private" : (raw.subject || "(No title)"),
      place: hidden ? "" : ((raw.location && raw.location.displayName) || ""),
      start: conv(raw.start.dateTime),
      end: conv(raw.end.dateTime),
      allDay: !!raw.isAllDay
    };
  }

  // One entry per day from today. Multi-day events appear on each day they cover.
  function groupByDay(rawEvents, now, cfg) {
    var events = rawEvents.filter(function (e) { return !e.isCancelled; })
      .map(function (e) { return toEvent(e, cfg); });
    var days = [];
    for (var i = 0; i <= cfg.daysAhead; i++) {
      var from = addDays(now, i), to = addDays(now, i + 1);
      days.push({
        date: from,
        events: events.filter(function (e) {
          return e.start < to && (e.end > from || (+e.start === +e.end && e.start >= from));
        }).sort(function (a, b) { return (b.allDay - a.allDay) || (a.start - b.start) || (a.end - b.end); })
      });
    }
    return days;
  }

  // Overdue first, then by date, then undated; important first within a date.
  function toReminders(rawTasks, now) {
    var today = startOfDay(now);
    return rawTasks.filter(function (t) { return t.status !== "completed"; }).map(function (t) {
      var remind = t.isReminderOn && t.reminderDateTime ? utc(t.reminderDateTime.dateTime) : null;
      var due = t.dueDateTime ? dateOnly(t.dueDateTime.dateTime) : (remind ? startOfDay(remind) : null);
      return {
        title: t.title || "(No title)", list: t.listName || "", due: due, remind: remind,
        important: t.importance === "high", overdue: !!due && due < today
      };
    }).sort(function (a, b) {
      return ((a.due ? +a.due : Infinity) === (b.due ? +b.due : Infinity) ? 0
        : (a.due ? +a.due : Infinity) - (b.due ? +b.due : Infinity)) ||
        (b.important - a.important) || a.title.localeCompare(b.title);
    });
  }

  function sample(now) {
    function iso(day, h, m) {
      var d = addDays(now, day); d.setHours(h, m || 0); return { dateTime: d.toISOString().slice(0, 19) };
    }
    function date(day) {
      var d = addDays(now, day);
      return { dateTime: d.getFullYear() + "-" + ("0" + (d.getMonth() + 1)).slice(-2) + "-" + ("0" + d.getDate()).slice(-2) + "T00:00:00" };
    }
    function ev(s, a, b, place) { return { subject: s, start: a, end: b, location: { displayName: place || "" } }; }
    return {
      events: [
        ev("Team stand-up", iso(0, 9), iso(0, 9, 15), "Teams"),
        ev("Budget review", iso(0, 11), iso(0, 12), "Room 4"),
        ev("Dentist", iso(0, 16, 30), iso(0, 17, 15)),
        { subject: "Office closed", isAllDay: true, start: date(1), end: date(2) },
        ev("Project check-in", iso(2, 10), iso(2, 10, 45), "Teams"),
        ev("Lunch with Sam", iso(2, 12, 30), iso(2, 13, 30), "Canteen"),
        ev("Planning workshop", iso(4, 13), iso(4, 16), "Room 2")
      ],
      tasks: [
        { title: "Send expense report", dueDateTime: date(-1), importance: "high", listName: "Work" },
        { title: "Pick up parcel", dueDateTime: date(0), isReminderOn: true, reminderDateTime: iso(0, 17, 30), listName: "Home" },
        { title: "Reply to supplier quote", dueDateTime: date(0), listName: "Work" },
        { title: "Book car service", dueDateTime: date(3), listName: "Home" },
        { title: "Replace smoke alarm battery", listName: "Home" }
      ]
    };
  }

  var api = { groupByDay: groupByDay, toReminders: toReminders, sample: sample, addDays: addDays, startOfDay: startOfDay };
  if (typeof module !== "undefined") module.exports = api; else root.DisplayData = api;
})(this);
