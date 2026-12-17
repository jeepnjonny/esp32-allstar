import { h } from "../core/dom.js";
import { listenButton } from "../features/listen.js";

const PAGES = [
  ["dashboard", "Dashboard"],
  ["radio", "Radio setup", "Radio"],  // short label on phones
  ["settings", "Settings"],
  ["system", "System"],
];

/**
 * Draw the page tabs and the Listen and Log out buttons.
 * Those two only exist while logged in.
 */
export function renderNav({ authed, active, onSelect, onLogin, onLogout }) {
  const nav = document.getElementById("nav");
  nav.replaceChildren();

  for (const id of ["logout", "listen"]) document.getElementById(id)?.remove();

  if (!authed) {
    nav.append(h("button", { onclick: onLogin }, "Log in"));
    return;
  }

  for (const [id, label, short] of PAGES) {
    nav.append(h("button", {
      class: active === id ? "on" : "",
      "aria-current": active === id ? "page" : false,
      onclick: () => onSelect(id),
    }, short ? [h("span", { class: "long" }, label), h("span", { class: "short" }, short)] : label));
  }

  nav.append(h("button", { onclick: () => window.open("/help", "_blank", "noopener") }, "Help"));

  document.querySelector("header").append(
    listenButton(),
    h("button", { id: "logout", onclick: onLogout }, "Log out"),
  );
}
