// Settings for the display. Nothing in here is a secret.
window.DISPLAY_CONFIG = {
  // "Application (client) ID" from your Microsoft Entra app registration.
  // While this is empty the page shows sample data.
  clientId: "",

  // "organizations" = work/school account, "consumers" = personal Outlook.com
  // account. For a single-tenant registration, use your Directory (tenant) ID.
  tenant: "organizations",

  daysAhead: 5,            // days to show after today
  refreshMinutes: 5,
  showFlaggedEmails: false, // include To Do's "Flagged emails" list
  hidePrivateTitles: true,  // show "Private" instead of the title of private events
  nightStarts: 20,          // dark colours from this hour...
  nightEnds: 7              // ...until this hour
};
