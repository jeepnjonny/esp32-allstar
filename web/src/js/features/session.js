import { api } from "../core/api.js";
import { $, h, labelFor } from "../core/dom.js";
import { registerHandlers, renderApp } from "../core/commands.js";
import { state } from "../core/state.js";
import { withShowToggle } from "../ui/password-field.js";
import { wifiPicker } from "./wifi-picker.js";
import { autoSetClock } from "./clock-sync.js";
import { connectSocket } from "./socket.js";

/** Start the page: session, settings, status, then the live socket. */
export async function boot() {
  state.session = await api("/api/session");

  if (state.session.needs_setup) return showSetup();
  if (!state.session.authed && !state.session.public_dash) return showLogin();

  if (state.session.authed) {
    [state.config, state.schema, state.actions] = await Promise.all([
      api("/api/config"),
      api("/api/schema"),
      api("/api/actions"),
    ]);
  }

  if (!state.session.authed) state.page = "dashboard";  // #radio needs a login
  state.status = await api("/api/status");
  await autoSetClock();
  connectSocket();
  renderApp();
}

export function showLogin() {
  document.getElementById("logout")?.remove();
  $("#nav").replaceChildren();

  const app = $("#app");
  app.replaceChildren();

  const password = h("input", { type: "password", autofocus: true });
  const message = h("p", { class: "err" });

  const submit = async () => {
    try {
      await api("/api/login", { password: password.value });
      location.reload();
    } catch (error) {
      message.textContent = error.message;
    }
  };
  password.addEventListener("keydown", event => {
    if (event.key === "Enter") submit();
  });

  app.append(h("div", { class: "card center" },
    h("h2", {}, "Log in"),
    labelFor("Admin password", password),
    withShowToggle(password),
    message,
    h("button", { class: "b", onclick: submit }, "Log in")));
}

/** First run: choose the admin password and join a WiFi network. */
export function showSetup() {
  document.getElementById("logout")?.remove();
  $("#nav").replaceChildren();

  const app = $("#app");
  app.replaceChildren();

  const password = h("input", { type: "password", placeholder: "8 characters or more" });
  const passwordRepeat = h("input", { type: "password" });
  const ssid = h("input", {
    placeholder: "pick above, or type a hidden network's name",
    autocapitalize: "none",
    autocorrect: "off",
    spellcheck: "false",
  });
  const wifiPassword = h("input", { type: "password", placeholder: "password" });
  const message = h("p", { class: "err" });

  const save = async () => {
    if (password.value !== passwordRepeat.value) {
      message.textContent = "Passwords don't match";
      return;
    }

    try {
      await api("/api/setup", {
        admin_password: password.value,
        ssid: ssid.value,
        wifi_pass: wifiPassword.value,
      });
      showSetupDone(app);
    } catch (error) {
      message.textContent = error.message;
    }
  };

  app.append(h("div", { class: "card center" },
    h("h2", {}, "First-time setup"),
    h("p", { class: "muted" }, "Set the admin password and join your WiFi network. There is no default password."),
    labelFor("Admin password", password),
    withShowToggle(password),
    labelFor("Repeat password", passwordRepeat),
    withShowToggle(passwordRepeat),
    h("hr", { style: "border-color:var(--line)" }),
    labelFor("WiFi network", ssid),
    wifiPicker(ssid, wifiPassword, true),
    ssid,
    labelFor("WiFi password", wifiPassword),
    withShowToggle(wifiPassword),
    message,
    h("button", { class: "b", onclick: save }, "Save")));
}

function showSetupDone(app) {
  app.replaceChildren();
  app.append(h("div", { class: "card center" },
    h("h2", {}, "Saved"),
    h("p", {}, "The node is joining your network. Reconnect your phone or computer to that network, then open:"),
    h("p", { style: "font-size:18px;font-weight:600" },
      h("a", { href: "http://allstar-node.local/", style: "color:var(--acc)" }, "http://allstar-node.local/")),
    h("p", { class: "muted" }, "If that name doesn't open (some Android phones and older Windows PCs don't support it), use the node's address from your router, or key *05 on the radio to hear it spoken (in CW if the voice word pack isn't loaded)."),
    h("p", {}, "Next, set up your radio: the Radio setup page walks through the jumpers, receive and transmit levels, carrier detect and PTT."),
    h("div", { class: "row" },
      h("button", {
        class: "b",
        onclick: () => {
          location.hash = "radio";  // the page opens Radio setup after you log in
          location.reload();
        },
      }, "Log in and set up a radio"),
      h("button", { class: "b sec", onclick: () => location.reload() }, "Log in here"))));
}

async function logOut() {
  await api("/api/logout", {});
  location.reload();
}

registerHandlers({ showLogin, showSetup, logOut });
