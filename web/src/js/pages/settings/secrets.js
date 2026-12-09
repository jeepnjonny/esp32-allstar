import { api } from "../../core/api.js";
import { h } from "../../core/dom.js";
import { state } from "../../core/state.js";
import { withShowToggle } from "../../ui/password-field.js";
import { showToast } from "../../ui/toast.js";

export const SET_PLACEHOLDER = "set (leave blank to keep)";

/**
 * Store one secret input's value, then show it as set. The cached config
 * would otherwise keep saying "not set" until a full page reload.
 */
export async function saveSecret(input) {
  if (!input.value) return false;

  const key = input.dataset.secret;
  await api("/api/secrets", { [key]: input.value });

  input.value = "";
  input.placeholder = SET_PLACEHOLDER;
  if (state.config?.secrets_set) state.config.secrets_set[key] = true;
  return true;
}

/** Password field with its own Set button; the value is never re-shown. */
export function secretRow(label, key, isSet, hint) {
  const input = h("input", {
    type: "password",
    id: "secret-" + key,
    "data-secret": key,
    placeholder: isSet ? SET_PLACEHOLDER : "not set",
    autocomplete: "new-password",
  });

  return h("div", { class: "field" },
    h("div", { class: "lbl" },
      h("label", { for: input.id }, label),
      hint ? h("span", { class: "hint" }, hint) : ""),
    h("div", { class: "row", style: "flex-wrap:nowrap" },
      h("div", { style: "flex:1;min-width:0" }, withShowToggle(input)),
      h("button", {
        class: "b sec",
        onclick: () => saveSecret(input)
          .then(saved => saved && showToast(label + " saved"))
          .catch(error => showToast(error.message, true)),
      }, "Set")));
}
