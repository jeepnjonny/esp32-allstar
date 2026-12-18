/**
 * One store for the whole page. Modules read and write this object directly;
 * a re-render is asked for through core/router.js.
 */
export const state = {
  session: null,   // /api/session reply: authed, needs_setup, dash_tiles...
  status: null,    // last full /api/status reply, updated by the WebSocket
  config: null,    // /api/config
  schema: null,    // /api/schema: the settings definitions
  actions: null,   // /api/actions: DTMF actions for the command editor
  catProfiles: null,  // /api/cat/profiles list cache; load it through core/cat-profiles.js

  page: globalThis.location?.hash === "#radio" ? "radio" : "dashboard",  // #radio: first-run link to Radio setup
  section: null,   // open settings section, null on a phone shows the list
  query: "",       // settings search text
  tileEdit: null,  // tile id list while the dashboard is being customised
  dirty: false,    // unsaved settings edits

  socket: null,
  offline: false,
};
