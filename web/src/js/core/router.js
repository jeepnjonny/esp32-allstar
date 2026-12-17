import { $, setText } from "./dom.js";
import { state } from "./state.js";
import { confirmLeave, logOut, renderApp, showLoginPage } from "./commands.js";
import { renderNav } from "../ui/nav.js";

const pageRenderers = new Map();
const pageCleanups = new Map();

/** Pages register themselves once; the router never imports them. */
export function registerPage(id, renderPage, cleanup) {
  pageRenderers.set(id, renderPage);
  if (cleanup) pageCleanups.set(id, cleanup);
}

/** Draw the header, navigation and the open page. */
export function render() {
  updateHeader();

  renderNav({
    authed: !!state.session?.authed,
    active: state.page,
    onSelect: openPage,
    onLogin: showLoginPage,
    onLogout: logOut,
  });

  const app = $("#app");
  app.replaceChildren();
  const renderPage = pageRenderers.get(state.page) || pageRenderers.get("dashboard");
  if (renderPage) renderPage(app);
}

function updateHeader() {
  const status = state.status || {};
  setText($("#title"), status.node ? `Node ${status.node}` : "AllStar Node");
  setText($("#subtitle"), status.callsign || "");
}

/** Switch page. Settings remembers nothing, as before. */
function openPage(id) {
  if (state.page === id && (id !== "settings" || (!state.section && !state.query))) return;
  if (!confirmLeave()) return;

  if (state.page !== id) pageCleanups.get(state.page)?.();
  if (location.hash) history.replaceState(null, "", location.pathname + location.search);
  state.page = id;
  state.section = null;
  state.query = "";
  state.tileEdit = null;
  renderApp();
}
