import { h } from "../../core/dom.js";
import { renderApp } from "../../core/commands.js";
import { state } from "../../core/state.js";
import { dashboardCustomizer } from "./customizer.js";
import { renderDashboardLive } from "./live.js";
import { DEFAULT_LAYOUT, isTileAvailable, TILES } from "./tiles.js";

/**
 * The tiles to show, in order. The node's dash_tiles setting wins; the
 * session carries the same value for a public (not logged in) dashboard.
 */
function tileList() {
  return ((state.config ? state.config.dash_tiles : state.session.dash_tiles) ?? DEFAULT_LAYOUT)
    .split(",")
    .filter(isTileAvailable);
}

export function pageDashboard(app) {
  const tileIds = state.tileEdit || tileList();
  const grid = h("div", { class: "tiles" });

  for (const id of tileIds) {
    const tile = TILES.find(item => item.id === id);
    if (!tile) continue;

    const card = h("div", { class: "card" + (tile.wide ? " wide" : "") }, h("h2", {}, tile.title));
    tile.build(card);
    grid.append(card);
  }

  if (state.tileEdit) app.append(dashboardCustomizer());
  app.append(tileIds.length ? grid : h("p", { class: "muted" }, "No tiles shown."));

  if (state.session.authed && !state.tileEdit) {
    app.append(h("div", { class: "row", style: "justify-content:flex-end" },
      h("button", {
        class: "b sec",
        onclick: () => {
          state.tileEdit = tileList();
          renderApp();
        },
      }, "Customize dashboard")));
  }

  renderDashboardLive();
}
