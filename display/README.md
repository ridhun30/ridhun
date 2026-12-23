# My day

A full-screen, view-only page showing an Outlook / Microsoft 365 calendar and
Microsoft To Do reminders. It is plain HTML and JavaScript: no build step and no
server of its own. The browser talks directly to Microsoft Graph.

## See it with sample data

From this folder run `python3 -m http.server 8000`, then open
http://localhost:8000. Sample data shows until a client ID is set, or whenever
`?demo` is on the URL.

## Connect your account

1. In https://entra.microsoft.com go to **App registrations > New registration**.
2. Under **Redirect URI** choose **Single-page application** and enter the exact
   address the page is opened at, e.g. `http://localhost:8000/`. Microsoft
   accepts plain `http` only for localhost; anything else must be `https`.
3. Under **API permissions** add the Microsoft Graph *delegated* permissions
   `Calendars.Read` and `Tasks.Read`. No client secret is needed.
4. Copy the **Application (client) ID** into `config.js`. For a single-tenant
   registration, also set `tenant` to the **Directory (tenant) ID**.
5. Open the page, sign in, and choose **Stay signed in**.

A work account may not be allowed to register apps or approve these
permissions. In that case IT has to do steps 1-3 or grant consent.

## Good to know

- Only the default calendar is shown, not shared or secondary ones.
- Browser sign-ins last about a day. The page then renews by itself with a brief
  reload; if your organisation's policy demands a fresh sign-in, a button appears.
- Anyone who can use the device can see the calendar, and the sign-in is stored
  in its browser.
- Items that do not fit the screen are counted as "+ N more".

Tests: `node --test display/test/*.test.js` from the repository root.
