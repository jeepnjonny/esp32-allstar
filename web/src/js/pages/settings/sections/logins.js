import { api } from "../../../core/api.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { showToast } from "../../../ui/toast.js";
import { listEditor } from "../list-editor.js";

/**
 * DTMF logins (AllStarLink TOTP): *A1, the 4-digit ID, then the 6-digit code
 * from an authenticator app. The key is made here and shown once to scan.
 */
export function dtmfLogins() {
  const editor = listEditor(
    "DTMF logins",
    state.config.dtmf_users || [],
    [["id", "ID (4 digits)"], ["name", "Name"]],
    { id: "", name: "" },
    "With at least one login here, commands ticked Login above need *A1, the ID and the 6-digit code from an authenticator app first (for example *A11234 then the code). A login lasts 5 minutes after the last command; *A3 logs out. Five wrong codes lock that ID out for a minute. The node's clock must be set (it uses NTP). The web page never needs a login.",
    "dtmf_users");

  const status = h("p", { class: "muted" });
  const userSelect = h("select", { "aria-label": "Login ID" });
  const output = h("div", { class: "muted", style: "word-break:break-all;margin-top:8px" });

  const makeKey = h("button", {
    class: "b sec",
    onclick: async () => {
      const id = userSelect.value;
      if (!id) return;

      if (state.config.secrets_set.otp?.[id]
        && !confirm(`Replace the key for ${id}? Its authenticator entry stops working.`)) return;

      const secret = randomBase32();
      try {
        await api("/api/secrets", { otp: { id, secret } });
      } catch (error) {
        return showToast(error.message, true);
      }

      state.config.secrets_set.otp = state.config.secrets_set.otp || {};
      state.config.secrets_set.otp[id] = true;
      refresh();

      const label = encodeURIComponent(`${state.config.callsign || "AllStar"} ${state.config.node || ""} ${id}`.trim());
      output.replaceChildren(
        h("p", {}, `Key for ${id}: `, h("b", { style: "font-family:monospace" }, secret)),
        h("p", {}, "Type the key into the authenticator app (time-based, 6 digits, 30 seconds), or open this link on the phone: ",
          h("a", { href: `otpauth://totp/${label}?secret=${secret}&issuer=AllStar`, style: "color:var(--acc)" }, "add to authenticator")),
        h("p", {}, "It is shown only now."));
    },
  }, "Make a new key");

  const refresh = () => {
    const keys = state.config.secrets_set?.otp || {};
    const ids = (state.config.dtmf_users || []).map(user => user.id).filter(Boolean);
    const current = userSelect.value;

    status.textContent = ids.length
      ? "Keys set: " + ids.map(id => `${id} ${keys[id] ? "yes" : "NO"}`).join(", ")
      : "No logins yet: anyone can run every command. Add one and press Save, then make its key.";

    userSelect.replaceChildren(...ids.map(id => h("option", { value: id }, id)));
    if (ids.includes(current)) userSelect.value = current;
    userSelect.disabled = makeKey.disabled = !ids.length;
  };

  editor.append(
    status,
    h("div", { class: "row", "data-non-field": true }, h("div", {}, userSelect), makeKey),
    output);
  refresh();

  return editor;
}

/** 160 random bits, base32 (the format authenticator apps expect). */
function randomBase32() {
  const alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
  const bytes = crypto.getRandomValues(new Uint8Array(20));

  let bits = 0;
  let value = 0;
  let text = "";
  for (const byte of bytes) {
    value = (value << 8) | byte;
    bits += 8;
    while (bits >= 5) {
      text += alphabet[(value >> (bits - 5)) & 31];
      bits -= 5;
    }
  }
  return text;
}
