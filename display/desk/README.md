# Desk Display

Shows Outlook events, To Do tasks and flagged emails on a Waveshare ESP32-S3-Touch-LCD-4.3
(not the 4.3B). The PC sends them over encrypted Bluetooth. No Wi-Fi, internet or cloud.

**Status:** the logic and the screens are tested on a PC, and the display program compiles for the
chip. Nothing has run on the real board or over real Bluetooth yet.

| Folder | What it is |
|---|---|
| `pc/desk-display.ps1` | Runs on the work PC. Reads classic Outlook, watches the lock, sends. |
| `firmware/` | Runs on the display (ESP-IDF 5.5, LVGL 9.3). |
| `test/` | Tests that need neither the board nor Outlook. |

## Prayer times

Top right: the current prayer and its time, with the next one below. Start the PC program with
`-City Riyadh` (or another city from the list in the script). Umm al-Qura method: Fajr 18.5 degrees,
Isha 90 minutes after Maghrib, 120 in Ramadan. Published times can differ by a minute or two.

In the last 15 minutes of the current prayer it turns orange with "Ends in ... min", and pulses gently
for 20 seconds at 15 and at 5 minutes left. The end is the next prayer, or sunrise for Fajr.

## Before a meeting

The meeting band brightens and fades slowly for 20 seconds, starting 5 minutes before the meeting.
Never for all-day events, and never by name while the PC is locked.

## Touch

Four pages in a ring: month, calendar, normal, to do. Swipe sideways to change page; past either end it
goes round to the other. The four dots at the bottom show where you are.

- **Normal:** swipe up or down on the left for the calendar, on the right for the reminders.
- **Calendar, to do:** six rows at a time, up to 12 items each. Swipe up or down for the rest.
- **Month:** swipe up for the next month, down for the last. Weeks start on Monday. A dot marks a day with
  something on the calendar, for the seven days ahead that the PC sends (12 events at most).

After 20 seconds without a touch it returns to the normal page, lists at the top. The heads-up before a
meeting also brings it back. Still view only: a touch never changes anything in Outlook, and while the PC
is locked it does nothing. If the touch chip fails, the rest goes on without it.

## When the PC is locked, off or away

- The clock, the date and the prayer times stay on. Events and reminders go.
- PC locked: the PC checks about twice a second and tells the display at once.
- Link lost, PC asleep or program stopped: they go at the latest 5 seconds after the last signal.
- In the 5 minutes before a meeting, with the PC locked, it shows "Meeting in 5 min" and the start
  time. No name, no reminders; the PC sends only the two times.
- "Go" means wiped from memory. They are never stored. After unlocking, the PC reads Outlook afresh.
- The PC leaves 48 days of prayer times on the display and tops them up when under a month is left.
- After a power cut the display has no time of day, so it stays dark until the PC connects once.
  The same goes if no city is set, or the 48 days run out: then it is dark whenever the PC is locked.
- Private items show only as "Private".

## Pairing

1. A new display shows "Ready to pair". On the PC: Settings > Bluetooth > Add device > Desk Display.
2. Type the six digits the display shows. From then on it accepts only that PC.
3. To pair another PC: plug the display in five times, unplugging it again within 4 seconds each time.
   Remove "Desk Display" from the old PC's Bluetooth settings too.

## Running the PC program

In Windows PowerShell 5.1, with Outlook open: `.\desk-display.ps1`. Add `-Preview` to see what would
be sent, without Bluetooth. Ask IT before running it on a work PC.

## Building and testing

- Display: `idf.py build` in `firmware/`, then `idf.py flash`.
- PC program: `pwsh test/test.ps1 payload.txt`
- Display logic and screens: compile `test/test.c`, `firmware/main/{model,ui,font_*}.c` and LVGL 9.3
  with `-DLV_CONF_INCLUDE_SIMPLE -Itest`, then run it with `payload.txt`.

Fonts: Poppins and Noto Kufi Arabic (SIL Open Font License), converted with `lv_font_conv`.
