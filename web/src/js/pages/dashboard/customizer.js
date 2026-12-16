import { h, labelFor } from "../../core/dom.js";
import { renderApp } from "../../core/commands.js";
import { state } from "../../core/state.js";
import { saveConfig } from "../settings/save.js";
import { customizerTileIds, DEFAULT_LAYOUT, moveTile, setTileShown, TILES } from "./tiles.js";

/**
 * Show, hide and order the tiles. The page below previews the result while
 * the layout is edited; Save writes it to the node, so every browser that
 * opens the node sees the same layout.
 */
export function dashboardCustomizer() {
  const selected = state.tileEdit;
  const available = customizerTileIds(selected);

  const apply = list => {
    state.tileEdit = list;
    renderApp();
  };

  const move = (index, delta) => apply(moveTile(selected, index, delta));

  return h("div", { class: "card cz" },
    h("h2", {}, "Customize dashboard"),
    h("p", { class: "muted" }, "Tick the tiles to show and use the arrows to order them. Every browser that opens this node sees the same layout."),
    ...available.map(id => {
      const index = selected.indexOf(id);
      const isOn = index >= 0;
      const checkbox = h("input", { type: "checkbox", class: "toggle", role: "switch" });
      checkbox.checked = isOn;
      checkbox.onchange = () => apply(setTileShown(selected, id, checkbox.checked));

      return h("div", { class: "czr" },
        checkbox,
        labelFor(TILES.find(tile => tile.id === id).title, checkbox),
        h("button", {
          class: "b sec",
          disabled: !isOn || index === 0,
          "aria-label": "Move up",
          onclick: () => move(index, -1),
        }, "↑"),
        h("button", {
          class: "b sec",
          disabled: !isOn || index === selected.length - 1,
          "aria-label": "Move down",
          onclick: () => move(index, 1),
        }, "↓"));
    }),
    h("div", { class: "row", style: "margin-top:12px" },
      h("button", {
        class: "b",
        onclick: async () => {
          if (await saveConfig({ dash_tiles: selected.join(",") })) {
            state.tileEdit = null;
            renderApp();
          }
        },
      }, "Save layout"),
      h("button", { class: "b sec", onclick: () => { state.tileEdit = null; renderApp(); } }, "Cancel"),
      h("button", { class: "b sec", onclick: () => apply(DEFAULT_LAYOUT.split(",")) }, "Reset to default")));
}
