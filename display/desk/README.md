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

## Before a meeting

The meeting band brightens and fades slowly for 20 seconds, starting 5 minutes before the meeting.
Never for all-day events, and never while the display is dark.

## When the display goes dark

- PC locked: the PC checks about twice a second and tells the display at once.
- Exception while locked: in the 5 minutes before a meeting it shows "Meeting in 5 min" and the start
  time. No name, no reminders; the PC sends only the two times.
- Link lost, PC asleep or program stopped: dark at the latest 5 seconds after the last signal.
- Dark means the light is off and the events are wiped from memory. They are never stored, so
  unplugging also clears them. After unlocking, the PC reads Outlook afresh and sends again.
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
