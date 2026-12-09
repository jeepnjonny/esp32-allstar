import { h } from "../core/dom.js";

const PAGES = [
  ["dashboard", "Dashboard"],
  ["settings", "Settings"],
  ["system", "System"],
];

/**
 * Draw the page tabs and the Log out button.
 * Passing onLogout removes the button; it only exists while logged in.
 */
export function renderNav({ authed, active, onSelect, onLogin, onLogout }) {
  const nav = document.getElementById("nav");
  nav.replaceChildren();

  const oldLogout = document.getElementById("logout");
  if (oldLogout) oldLogout.remove();

  if (!authed) {
    nav.append(h("button", { onclick: onLogin }, "Log in"));
    return;
  }

  for (const [id, label] of PAGES) {
    nav.append(h("button", {
      class: active === id ? "on" : "",
      "aria-current": active === id ? "page" : false,
      onclick: () => onSelect(id),
    }, label));
  }

  document.querySelector("header").append(
    h("button", { id: "logout", onclick: onLogout }, "Log out"),
  );
}
