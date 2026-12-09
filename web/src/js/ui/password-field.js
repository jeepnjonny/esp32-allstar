import { h } from "../core/dom.js";

/**
 * Wrap a password input with a Show/Hide button, so the user can check what
 * they typed. The input itself is returned by the caller and stays usable.
 */
export function withShowToggle(input) {
  const wrapper = h("div", { class: "pw" }, input);
  const button = h("button", {
    type: "button",
    "aria-label": "Show password",
    "aria-pressed": "false",
  }, "Show");

  button.addEventListener("click", () => {
    const show = input.type === "password";
    input.type = show ? "text" : "password";
    button.textContent = show ? "Hide" : "Show";
    button.setAttribute("aria-pressed", String(show));
    button.setAttribute("aria-label", (show ? "Hide" : "Show") + " password");
    input.focus();
  });

  wrapper.append(button);
  return wrapper;
}
