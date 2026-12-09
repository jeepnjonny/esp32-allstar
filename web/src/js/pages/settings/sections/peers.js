import { api } from "../../../core/api.js";
import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { withShowToggle } from "../../../ui/password-field.js";
import { showToast } from "../../../ui/toast.js";
import { listEditor } from "../list-editor.js";

/** Static peers (used for lookups, and the only links in AREDN mode) and phone app users. */
export function pagePeers(app) {
  const peers = listEditor(
    "Static peers",
    state.config.peers,
    [["node", "Node"], ["name", "Name", "", 23], ["host", "Host or IP"], ["port", "Port", "int"]],
    { node: "", name: "", host: "", port: 4569 },
    "Used first for lookups. In AREDN mode these are the only nodes that can link, in and out. The name is your own label: the dashboard's Connect tile lists these nodes by it.",
    "peers");

  // The node sends an IAX2 POKE to each peer; an answer means a node is listening there.
  const results = h("div", { class: "kv", style: "margin-top:10px" });

  const checkPeers = async () => {
    const list = peers.read().filter(peer => peer.host);
    if (!list.length) return showToast("No peers to check", true);

    results.replaceChildren();
    for (const peer of list) {
      const port = peer.port || 4569;
      const answer = h("span", { class: "muted" }, "checking…");
      results.append(
        h("span", {}, `${peer.node || "?"}${peer.name ? " (" + peer.name + ")" : ""} at ${peer.host}:${port}`),
        answer);

      try {
        const result = await api("/api/peer_check", { host: peer.host, port });
        answer.className = result.reachable ? "okt" : "err";
        answer.textContent = result.reachable
          ? `answers, ${result.rtt_ms} ms` + (result.ip && result.ip !== peer.host ? ` (${result.ip})` : "")
          : result.error;
      } catch (error) {
        answer.className = "err";
        answer.textContent = error.message;
      }
    }
  };

  peers.append(
    h("div", { class: "row", style: "margin-top:8px" },
      h("button", { class: "b sec", onclick: checkPeers }, "Check peers")),
    results);

  const phones = listEditor(
    "Phone app users",
    state.config.phones,
    [["user", "Username"], ["callsign", "Callsign"], ["enabled", "Enabled", "bool"]],
    { user: "", callsign: "", enabled: true },
    "For IAXRpt, Zoiper or DVSwitch Mobile connecting straight to this node with a username and password (MD5 login). Forward UDP " + state.config.iax_port + " to the node.",
    "phones");

  // Passwords go to saved users only; the status line follows every save.
  const status = h("p", { class: "muted" });
  const userSelect = h("select", { "aria-label": "Phone user" });
  const password = h("input", { type: "password", placeholder: "password", "aria-label": "Phone user password" });

  const setPassword = h("button", {
    class: "b sec",
    onclick: () => {
      const user = userSelect.value;
      if (!password.value) return showToast("Enter a password", true);

      api("/api/secrets", { phone: { user, pass: password.value } })
        .then(() => {
          password.value = "";
          state.config.secrets_set.phones = state.config.secrets_set.phones || {};
          state.config.secrets_set.phones[user] = true;
          refresh();
          showToast("Password set for " + user);
        })
        .catch(error => showToast(error.message, true));
    },
  }, "Set password");

  const refresh = () => {
    const saved = state.config.secrets_set.phones || {};
    const users = (state.config.phones || []).map(phone => phone.user).filter(Boolean);
    const current = userSelect.value;

    status.textContent = users.length
      ? "Passwords set: " + users.map(user => `${user} ${saved[user] ? "yes" : "NO"}`).join(", ")
      : "No users saved yet. Add one and press Save, then set its password.";

    userSelect.replaceChildren(...users.map(user => h("option", { value: user }, user)));
    if (users.includes(current)) userSelect.value = current;
    userSelect.disabled = password.disabled = setPassword.disabled = !users.length;
  };

  phones.append(
    status,
    h("div", { class: "row", "data-non-field": true },
      h("div", {}, userSelect), h("div", {}, withShowToggle(password)), setPassword));
  refresh();

  app.append(peers, phones);
}
