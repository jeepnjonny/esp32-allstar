import { api } from "../core/api.js";
import { h, labelFor } from "../core/dom.js";
import { formatDuration, formatMemory } from "../core/format.js";
import { state } from "../core/state.js";
import { wifiPicker } from "../features/wifi-picker.js";
import { withShowToggle } from "../ui/password-field.js";
import { showToast } from "../ui/toast.js";
import { saveConfig } from "./settings/save.js";
import { secretRow } from "./settings/secrets.js";

const BYTES_PER_MB = 1048576;

/** System page: WiFi, password, radio test, firmware, backup, diagnostics, restart. */
export function pageSystem(app) {
  const system = state.status?.sys || {};

  const ssid = h("input", {
    value: state.config.secrets_set.wifi_ssid || "",
    autocapitalize: "none",
    autocorrect: "off",
    spellcheck: "false",
  });
  const wifiPassword = h("input", { type: "password", placeholder: "password" });
  const backupFile = h("input", { type: "file", accept: ".json" });
  const diff = h("pre", { style: "display:none" });
  let pendingRestore = null;

  const applyRestore = h("button", {
    class: "b",
    id: "apply",
    disabled: true,
    onclick: () => pendingRestore && saveConfig(pendingRestore).then(ok => {
      if (ok) diff.style.display = "none";
    }),
  }, "Apply restore");

  app.append(
    h("div", { class: "card" },
      h("h2", {}, "WiFi"),
      wifiPicker(ssid, wifiPassword, false, "Network audio may drop for a few seconds."),
      h("div", { class: "field" }, labelFor("Network", ssid), ssid),
      h("div", { class: "field" }, labelFor("Password", wifiPassword), withShowToggle(wifiPassword)),
      h("div", { class: "row", style: "margin-top:8px" },
        h("button", {
          class: "b",
          onclick: () => {
            if (!ssid.value) return showToast("Choose a network first", true);
            if (!confirm(`Join "${ssid.value}"? If the password is wrong the node loses its connection and opens its setup network after 3 minutes.`)) return;

            api("/api/secrets", { wifi_ssid: ssid.value, wifi_pass: wifiPassword.value })
              .then(() => showToast("Joining " + ssid.value))
              .catch(error => showToast(error.message, true));
          },
        }, "Join"))),

    h("div", { class: "card" },
      h("h2", {}, "Admin password"),
      secretRow("New password (8+ characters)", "admin_password", true)),

    h("div", { class: "card" },
      h("h2", {}, "Radio test"),
      h("p", { class: "muted" }, "Keys a port's radio for 10 seconds with a 1 kHz tone, to set its TX level and check the PTT wiring. Watch that port's TX meter on the dashboard."),
      h("div", { class: "row" }, ...[1, 2].map(port => {
        const name = state.status?.ports?.[port - 1]?.label || `Port ${port}`;
        return h("button", {
          class: "b",
          onclick: () => {
            if (!confirm(`Key ${name} for 10 seconds with a 1 kHz tone?`)) return;
            api("/api/ptt_test", { port })
              .then(() => showToast(`${name}: transmitting for 10 s`))
              .catch(error => showToast(error.message, true));
          },
        }, `${name}: 10 s PTT test`);
      })),
      h("div", { class: "kv", style: "margin-top:10px" },
        h("span", {}, "Supply"),
        h("span", { class: system.supply_low ? "err" : "" },
          system.usb_only
            ? "USB power (DC input not connected)"
            : system.supply_mv
              ? (system.supply_mv / 1000).toFixed(1) + " V" + (system.supply_low ? ", too low: the 5 V regulator needs at least 6.5 V" : "")
              : "not measured"),
        h("span", {}, "Mic sense"), h("span", {}, system.mic_sense_mv + " mV"),
        h("span", {}, "Mic PTT sense"), h("span", {}, system.ptt_sense_mv + " mV"))),

    firmwareCard(),

    h("div", { class: "card" },
      h("h2", {}, "Backup and restore"),
      h("p", { class: "muted" }, "The backup leaves out passwords."),
      h("div", { class: "row" },
        h("button", {
          class: "b sec",
          onclick: () => {
            const config = { ...state.config };
            delete config.secrets_set;
            delete config.commands_default;   // the firmware's built-in table, not a setting
            const link = h("a", {
              href: URL.createObjectURL(new Blob([JSON.stringify(config, null, 1)], { type: "application/json" })),
              download: `node-${state.config.node || "config"}.json`,
            });
            link.click();
          },
        }, "Download backup"),
        backupFile,
        applyRestore),
      diff),

    h("div", { class: "card" },
      h("h2", {}, "Diagnostics"),
      h("div", { class: "kv" },
        h("span", {}, "Internal RAM"),
        h("span", {}, `${formatMemory(system.heap_int, system.heap_int_total)} (lowest ${system.heap_int_min / 1024 | 0} KB)`),
        h("span", {}, "PSRAM"), h("span", {}, formatMemory(system.heap_psram, system.heap_psram_total)),
        h("span", {}, "Audio overruns"), h("span", {}, String(system.audio_overruns)),
        h("span", {}, "Last restart"), h("span", {}, system.reset_reason || "unknown"),
        h("span", {}, "PTT faults since restart"), h("span", {}, String(system.ptt_faults || 0)),
        h("span", {}, "Key-ups / TX time / timeouts"),
        h("span", {}, `${system.keyups} / ${formatDuration(system.tx_s)} / ${system.timeouts}`),
        // Spare stack per task: under 500 bytes is close to overflowing.
        h("span", {}, "Spare task stack"),
        h("span", {}, ...Object.entries(system.stack_free || {}).map(([task, free], index) =>
          h("span", { class: free < 500 ? "err" : "" },
            (index ? ", " : "") + `${task} ${free}`)))),
      h("div", { class: "row", style: "margin-top:10px" },
        h("button", {
          class: "b sec",
          onclick: () => fetch("/api/logs").then(response => response.text()).then(text => {
            const log = document.getElementById("log");
            log.textContent = text;
            log.scrollTop = 1e9;
          }),
        }, "Show log"),
        h("button", {
          class: "b sec",
          onclick: () => fetch("/api/logs").then(response => response.text()).then(text => {
            const now = new Date();
            const pad = value => String(value).padStart(2, "0");
            const link = h("a", {
              href: URL.createObjectURL(new Blob([text], { type: "text/plain" })),
              download: `node-${state.config.node || "log"}-${now.getFullYear()}${pad(now.getMonth() + 1)}${pad(now.getDate())}-${pad(now.getHours())}${pad(now.getMinutes())}.log`,
            });
            link.click();
          }),
        }, "Download log")),
      h("pre", { id: "log" })),

    h("div", { class: "card" },
      h("h2", {}, "Restart"),
      h("div", { class: "row" },
        h("button", {
          class: "b sec",
          onclick: () => {
            if (!confirm("Restart the node? Links drop and the repeater is off the air for about 10 seconds.")) return;
            api("/api/reboot", {}).then(() => {
              showToast("Rebooting");
              setTimeout(() => location.reload(), 12000);
            });
          },
        }, "Reboot"),
        h("button", {
          class: "b red",
          onclick: () => {
            if (prompt("Type RESET to erase all settings and passwords") !== "RESET") return;
            api("/api/factory_reset", {}).then(() => showToast("Erased, rebooting"));
          },
        }, "Factory reset"))));

  backupFile.addEventListener("change", async () => {
    const file = backupFile.files[0];
    if (!file) return;

    try {
      const restore = JSON.parse(await file.text());
      const lines = [];

      for (const [key, value] of Object.entries(restore)) {
        if (key === "version" || key === "commands_default" || key === "secrets_set") continue;
        if (!(key in state.config)) {
          lines.push(`${key}: not a setting on this firmware, the node will refuse this backup`);
          continue;
        }
        if (JSON.stringify(value) !== JSON.stringify(state.config[key])) {
          lines.push(`${key}: ${JSON.stringify(state.config[key])} -> ${JSON.stringify(value)}`);
        }
      }

      diff.textContent = lines.length ? lines.join("\n") : "No differences.";
      diff.style.display = "block";
      pendingRestore = restore;
      delete pendingRestore.version;
      delete pendingRestore.commands_default;   // older backups carry it
      delete pendingRestore.secrets_set;
      applyRestore.disabled = !lines.length;
    } catch {
      showToast("Not a valid backup file", true);
    }
  });
}

/**
 * Firmware: versions, online update from GitHub releases, file upload,
 * progress, and switching back to the previous version.
 */
function firmwareCard() {
  const info = h("div", { class: "kv" });
  const lastUpdate = h("p", { class: "muted", style: "display:none" });
  const results = h("div", { style: "margin-top:8px" });
  const bar = h("div", { class: "meter prog", style: "display:none;margin-top:10px" }, h("i", {}));
  const message = h("p", { class: "muted", style: "margin:6px 0 0" });
  const fileInput = h("input", { type: "file", accept: ".bin" });
  const switchBack = h("button", { class: "b sec", style: "display:none" });
  let timer = null;

  const showProgress = progress => {
    if (!progress || progress.state === "idle") {
      bar.style.display = "none";
      message.textContent = "";
      return;
    }

    bar.style.display = "block";
    bar.firstChild.style.width = (progress.total
      ? Math.min(100, progress.done / progress.total * 100)
      : progress.state === "done" ? 100 : 3) + "%";

    message.textContent = progress.msg + (progress.total && progress.state !== "done" && progress.state !== "error"
      ? ` - ${(progress.done / BYTES_PER_MB).toFixed(2)} of ${(progress.total / BYTES_PER_MB).toFixed(2)} MB`
      : "");
    message.className = progress.state === "error" ? "err" : "muted";
  };

  const showStatus = ota => {
    const running = ota.running;
    const other = ota.other;

    info.replaceChildren(
      h("span", {}, "Running"),
      h("span", {}, `${running.version} (built ${running.date})${running.pending ? " - startup check in progress" : ""}`),
      h("span", {}, "Previous version"),
      h("span", {}, other.usable ? `${other.version} (built ${other.date})` : "none"));

    lastUpdate.textContent = ota.last ? "Last update: " + ota.last : "";
    lastUpdate.style.display = ota.last ? "block" : "none";

    switchBack.style.display = other.usable ? "" : "none";
    switchBack.textContent = other.usable ? `Switch back to ${other.version}` : "";
    switchBack.onclick = () => {
      if (!confirm(`Restart the node on version ${other.version}?`)) return;
      api("/api/ota/switch", {})
        .then(() => { showToast("Restarting"); watch(); })
        .catch(error => showToast(error.message, true));
    };

    showProgress(ota.progress);
  };

  // Poll progress, then wait out the restart and reload.
  const watch = () => {
    clearInterval(timer);
    let missed = 0;

    timer = setInterval(async () => {
      try {
        const ota = await api("/api/ota");
        if (missed) {
          clearInterval(timer);
          location.reload();
          return;
        }
        showStatus(ota);
        if (ota.progress.state === "error") clearInterval(timer);
      } catch {
        missed++;
        message.textContent = "Restarting, this page reloads when the node is back...";
        message.className = "muted";
      }
    }, 1000);
  };

  const checkForUpdates = async () => {
    results.replaceChildren(h("p", { class: "muted" }, "Checking GitHub..."));
    try {
      const check = await api("/api/ota/check", {});
      if (check.error) {
        results.replaceChildren(h("p", { class: "err" }, "Couldn't check: " + check.error));
        return;
      }
      if (!check.newer) {
        results.replaceChildren(h("p", { class: "okt" }, `You're up to date. The newest release is ${check.latest}.`));
        return;
      }
      results.replaceChildren(
        h("p", {}, h("b", {}, `Version ${check.latest} is available`),
          check.published ? ` (released ${check.published.slice(0, 10)})` : ""),
        check.notes ? h("pre", { style: "max-height:200px;overflow:auto;white-space:pre-wrap" }, check.notes) : "",
        check.note ? h("p", { class: "muted" }, check.note) : "",
        h("button", {
          class: "b",
          onclick: () => api("/api/ota/install", {})
            .then(() => { showToast("Downloading"); watch(); })
            .catch(error => showToast(error.message, true)),
        }, `Install ${check.latest}`));
    } catch (error) {
      results.replaceChildren(h("p", { class: "err" }, error.message));
    }
  };

  const upload = button => {
    const file = fileInput.files[0];
    if (!file) {
      showToast("Choose a .bin file first", true);
      return;
    }
    button.disabled = true;

    const fail = text => {
      button.disabled = false;
      message.textContent = text;
      message.className = "err";
      showToast(text, true);
    };

    const request = new XMLHttpRequest();
    request.open("POST", "/api/ota");
    request.timeout = 180000;
    bar.style.display = "block";
    message.className = "muted";

    request.onerror = () => fail("Upload failed: lost contact with the node");
    request.ontimeout = () => fail("Upload timed out");
    request.upload.onprogress = event => {
      bar.firstChild.style.width = (event.loaded / event.total * 100) + "%";
      message.textContent = `Uploading - ${(event.loaded / BYTES_PER_MB).toFixed(2)} of ${(event.total / BYTES_PER_MB).toFixed(2)} MB`;
    };
    request.onload = () => {
      if (request.status === 200) {
        showToast("Installed, restarting");
        watch();
        return;
      }
      let text = "Failed (" + request.status + ")";
      try {
        text = JSON.parse(request.responseText).error || text;
      } catch {
        // Keep the status text.
      }
      fail(text);
    };
    request.send(file);
  };

  api("/api/ota").then(showStatus).catch(() => {});

  return h("div", { class: "card" },
    h("h2", {}, "Firmware"),
    info,
    lastUpdate,
    h("p", { class: "muted" }, "Updating drops all links and restarts the node. Settings are kept. A new version has to show working audio and a network within 5 minutes, or the node goes back to the version it had before."),
    h("h3", {}, "Online update"),
    h("div", { class: "row" },
      h("button", { class: "b", onclick: checkForUpdates }, "Check for updates"),
      switchBack),
    results,
    h("h3", {}, "Install from a file"),
    h("p", { class: "muted" }, "Use esp32-allstar.bin from a release or from your own build."),
    h("div", { class: "row" },
      h("div", { style: "flex:1" }, fileInput),
      h("button", { class: "b sec", onclick: event => upload(event.currentTarget) }, "Upload and install")),
    bar,
    message);
}
