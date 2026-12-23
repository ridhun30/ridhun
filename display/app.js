(function () {
  "use strict";
  var cfg = window.DISPLAY_CONFIG, D = window.DisplayData;
  var SCOPES = ["Calendars.Read", "Tasks.Read"]; // read-only
  var GRAPH = "https://graph.microsoft.com/v1.0";
  var demo = !cfg.clientId || new URLSearchParams(location.search).has("demo");
  var $ = function (id) { return document.getElementById(id); };
  var client, raw = null, updatedAt = null, problem = "", loading = false;

  function el(tag, cls, text) {
    var n = document.createElement(tag);
    if (cls) n.className = cls;
    if (text != null) n.textContent = text;
    return n;
  }
  function time(d) { return d.toLocaleTimeString([], { hour: "2-digit", minute: "2-digit" }); }
  function dayName(d, now) {
    var diff = Math.round((D.startOfDay(d) - D.startOfDay(now)) / 864e5);
    if (diff === 0) return "Today";
    if (diff === 1) return "Tomorrow";
    if (diff === -1) return "Yesterday";
    return d.toLocaleDateString([], diff > 1 && diff < 7 ? { weekday: "long" } : { day: "numeric", month: "short" });
  }

  // ---- Drawing ----
  function eventRow(e, day, now) {
    var next = D.addDays(day, 1);
    var row = el("li", "event" + (e.end <= now ? " past" : "") + (!e.allDay && e.start <= now && e.end > now ? " current" : ""));
    var when = e.allDay || (e.start <= day && e.end >= next) ? "All day" : e.start < day ? "Until " + time(e.end) : time(e.start);
    row.appendChild(el("span", "when", when));
    var what = el("span", "what");
    what.appendChild(el("span", "title", e.title));
    var sub = [];
    if (!e.allDay && e.start >= day && e.end > e.start) sub.push("until " + (e.end > next ? dayName(e.end, now) + " " : "") + time(e.end));
    if (e.place) sub.push(e.place);
    if (sub.length) what.appendChild(el("span", "sub", sub.join(" · ")));
    row.appendChild(what);
    return row;
  }

  // The screen is view-only, so nothing should need scrolling. When space runs
  // out, drop finished events first, then the furthest away, and say how many.
  function fit(box) {
    var all = Array.prototype.slice.call(box.querySelectorAll("li")), hidden = 0, more = null;
    var isPast = function (li) { return li.classList.contains("past"); };
    // Removed from the end of this array, so the oldest finished event goes first.
    var rows = all.filter(function (li) { return !isPast(li); }).concat(all.filter(isPast).reverse());
    while (box.scrollHeight > box.clientHeight + 1 && rows.length > 1) {
      var li = rows.pop(), group = li.closest("section");
      li.remove(); hidden++;
      if (group && !group.querySelector("li")) group.remove();
      if (!more) { more = el("p", "more"); box.appendChild(more); }
      more.textContent = "+ " + hidden + " more";
    }
  }

  function draw() {
    var now = new Date(), hour = now.getHours();
    var s = cfg.nightStarts, e = cfg.nightEnds;
    document.body.classList.toggle("night", s > e ? hour >= s || hour < e : hour >= s && hour < e);
    $("clock").textContent = time(now);
    $("weekday").textContent = now.toLocaleDateString([], { weekday: "long" });
    $("date").textContent = now.toLocaleDateString([], { day: "numeric", month: "long" });

    var status = demo ? "Sample data" : problem || (updatedAt ? "Updated " + time(updatedAt) : "Loading…");
    if (!demo && problem && updatedAt) status += " Showing data from " + dayName(updatedAt, now).toLowerCase() + " " + time(updatedAt) + ".";
    $("status").textContent = status;
    $("status").classList.toggle("problem", !!problem);
    if (!raw) return;

    var days = D.groupByDay(raw.events, now, cfg);
    var upcoming = days[0].events.filter(function (x) { return !x.allDay && x.start > now; })[0];
    $("next").hidden = !upcoming;
    if (upcoming) {
      var mins = Math.ceil((upcoming.start - now) / 6e4);
      $("next-when").textContent = mins < 60 ? "In " + mins + " min" : "Next at " + time(upcoming.start);
      $("next-title").textContent = upcoming.title;
    }

    var agenda = $("agenda"); agenda.textContent = "";
    days.forEach(function (day, i) {
      if (i && !day.events.length) return;
      var sec = el("section", i ? "" : "today");
      sec.appendChild(el("h2", "", dayName(day.date, now)));
      var ul = el("ul");
      day.events.forEach(function (x) { ul.appendChild(eventRow(x, day.date, now)); });
      if (!day.events.length) ul.appendChild(el("li", "none", "Nothing scheduled"));
      sec.appendChild(ul); agenda.appendChild(sec);
    });
    fit(agenda);

    var box = $("reminders"); box.textContent = "";
    var list = el("ul");
    D.toReminders(raw.tasks, now).forEach(function (t) {
      var li = el("li", "reminder" + (t.overdue ? " overdue" : ""));
      li.appendChild(el("span", "title", (t.important ? "★ " : "") + t.title));
      var sub = [];
      if (t.overdue) sub.push("Overdue, " + dayName(t.due, now).toLowerCase());
      else if (t.due) sub.push(dayName(t.due, now));
      if (t.remind && t.remind > now) sub.push("reminder " + (+D.startOfDay(t.remind) === +t.due ? "" : dayName(t.remind, now) + " ") + time(t.remind));
      if (t.list) sub.push(t.list);
      li.appendChild(el("span", "sub", sub.join(" · ")));
      list.appendChild(li);
    });
    if (!list.children.length) list.appendChild(el("li", "none", "All done"));
    box.appendChild(list);
    fit(box);
  }

  // ---- Microsoft sign-in and data ----
  function showSignIn(show) { $("signin").hidden = !show; }

  async function token() {
    var account = client.getActiveAccount();
    try {
      return (await client.acquireTokenSilent({ scopes: SCOPES, account: account })).accessToken;
    } catch (err) {
      if (!(err instanceof msal.InteractionRequiredAuthError)) throw err;
      // Browser sign-ins expire after about a day. A full-page round trip normally
      // renews them unattended if "Stay signed in" was chosen. Try at most once
      // an hour so a real sign-in prompt cannot turn into a reload loop.
      var last = Number(localStorage.getItem("display.renewedAt") || 0);
      if (Date.now() - last > 36e5) {
        localStorage.setItem("display.renewedAt", String(Date.now()));
        await client.acquireTokenRedirect({ scopes: SCOPES, account: account });
      }
      showSignIn(true);
      throw new Error("Please sign in again.");
    }
  }

  async function getAll(url, bearer) {
    var out = [];
    while (url) {
      var res = await fetch(url, { headers: { Authorization: "Bearer " + bearer }, cache: "no-store" });
      if (!res.ok) throw new Error("Microsoft returned error " + res.status + ".");
      var body = await res.json();
      out = out.concat(body.value);
      url = body["@odata.nextLink"];
    }
    return out;
  }

  async function refresh() {
    if (demo) { raw = D.sample(new Date()); draw(); return; }
    if (loading || !client.getActiveAccount()) return;
    loading = true;
    try {
      var t = await token(), now = new Date();
      // A day of slack each side: Graph compares all-day events in UTC.
      var range = "startDateTime=" + D.addDays(now, -1).toISOString() + "&endDateTime=" + D.addDays(now, cfg.daysAhead + 2).toISOString();
      var results = await Promise.all([
        getAll(GRAPH + "/me/calendarView?" + range + "&$top=100&$orderby=start/dateTime&$select=subject,start,end,location,isAllDay,isCancelled,sensitivity", t),
        getAll(GRAPH + "/me/todo/lists", t)
      ]);
      var lists = results[1].filter(function (l) { return cfg.showFlaggedEmails || l.wellknownListName !== "flaggedEmails"; });
      var tasks = [];
      for (var i = 0; i < lists.length; i++) { // one at a time: Graph throttles bursts
        var items = await getAll(GRAPH + "/me/todo/lists/" + encodeURIComponent(lists[i].id) + "/tasks?$top=100&$filter=" + encodeURIComponent("status ne 'completed'"), t);
        items.forEach(function (x) { x.listName = lists[i].displayName; tasks.push(x); });
      }
      raw = { events: results[0], tasks: tasks };
      updatedAt = new Date(); problem = ""; showSignIn(false);
    } catch (err) {
      console.error(err);
      problem = err instanceof TypeError ? "Can't reach Microsoft." : err.message;
    } finally {
      loading = false; draw();
    }
  }

  async function start() {
    draw();
    if (!demo) {
      client = new msal.PublicClientApplication({
        auth: { clientId: cfg.clientId, authority: "https://login.microsoftonline.com/" + cfg.tenant, redirectUri: location.origin + location.pathname },
        cache: { cacheLocation: "localStorage" }
      });
      await client.initialize();
      $("signin-button").onclick = function () { client.loginRedirect({ scopes: SCOPES }); };
      try {
        var result = await client.handleRedirectPromise();
        if (result) client.setActiveAccount(result.account);
      } catch (err) { console.error(err); problem = "Sign-in failed: " + (err.errorMessage || err.message); }
      if (!client.getActiveAccount()) client.setActiveAccount(client.getAllAccounts()[0] || null);
      if (!client.getActiveAccount()) { showSignIn(true); problem = problem || "Not signed in."; draw(); }
    }
    await refresh();
    setInterval(refresh, cfg.refreshMinutes * 6e4);
  }

  // Keep the screen awake where the browser allows it.
  function stayAwake() {
    if (navigator.wakeLock && document.visibilityState === "visible") navigator.wakeLock.request("screen").catch(function () {});
  }
  document.addEventListener("visibilitychange", function () { stayAwake(); if (document.visibilityState === "visible" && (demo || client)) refresh(); });
  document.addEventListener("click", stayAwake);
  window.addEventListener("resize", draw);
  stayAwake();

  (function tick() { setTimeout(function () { draw(); tick(); }, 60050 - Date.now() % 60000); })();
  start().catch(function (err) { console.error(err); problem = "Couldn't start: " + err.message; draw(); });
})();
