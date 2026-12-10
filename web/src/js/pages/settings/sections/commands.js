import { h } from "../../../core/dom.js";
import { state } from "../../../core/state.js";
import { showToast } from "../../../ui/toast.js";
import { stackCell } from "../../../ui/table.js";
import { markDirty } from "../dirty.js";
import { listEditor } from "../list-editor.js";
import { dtmfLogins } from "./logins.js";

/**
 * DTMF commands: runs on this node, macros that run other commands, and the
 * dashboard's Quick command buttons.
 *
 * A command ends with # or 2 seconds of silence. Node actions take the node
 * number right after the code, so with *3 connect, *32000 links node 2000.
 * Node 0 means the node named by the last command. The longest match wins.
 */
export function pageDtmf(app) {
  const actions = state.actions || [];
  const actionByName = Object.fromEntries(actions.map(action => [action.name, action]));
  const body = h("tbody");

  const exampleText = (code, actionName) => {
    const action = actionByName[actionName];
    if (!action || !action.node) return code;
    const examples = { login: " 1234 123456", cat_freq: " 146*52*3", cat_tx_tone: " 100*0", cat_rx_tone: " 100*0", cat_mode: " 1", cat_mem: " 12" };
    return code + (examples[actionName] ?? " 2000");
  };

  const addRow = command => {
    const code = h("input", {
      value: command.code,
      maxlength: 7,
      "aria-label": "Code",
      style: "width:84px;min-width:72px;font-variant-numeric:tabular-nums",
    });
    const actionSelect = h("select", { "aria-label": "Action" },
      ...actions.map(action => h("option", { value: action.name },
        action.label + (action.node && (!action.arg || action.arg === "<node>") ? " (add node number)" : ""))));
    actionSelect.value = command.action;
    const login = h("input", { type: "checkbox", "aria-label": "Needs login" });
    login.checked = !!command.login;

    const exampleCell = h("td", {
      class: "muted ex",
      "data-label": "Example",
      style: "white-space:nowrap;font-variant-numeric:tabular-nums",
    }, exampleText(command.code, command.action));

    const row = h("tr", {},
      stackCell("Code", code),
      h("td", { "data-label": "Action", style: "min-width:160px;width:100%" }, actionSelect),
      exampleCell,
      stackCell("Login", h("div", { style: "text-align:center" }, login)),
      stackCell("", h("button", {
        class: "b sec",
        onclick: () => { row.remove(); markDirty(); },
      }, "Remove")));

    const updateExample = () => {
      exampleCell.textContent = exampleText(code.value, actionSelect.value);
    };
    code.addEventListener("input", updateExample);
    actionSelect.addEventListener("change", updateExample);

    row.read = () => ({
      code: code.value.trim().toUpperCase(),
      action: actionSelect.value,
      login: login.checked,
    });
    body.append(row);
  };

  const defaults = state.config.commands_default || [];
  const fill = list => {
    body.replaceChildren();
    list.forEach(addRow);
  };
  fill(state.config.commands || defaults);

  const commandsCard = h("div", { class: "card", "data-list": "commands" },
    h("h2", {}, "Commands"),
    h("p", { class: "muted" }, "Key a code on the radio or the front-panel mic. A command ends with # or 2 seconds of silence. Node actions take the node number right after the code, so with *3 connect, *32000 links node 2000, and node 0 means the last node a command named. The longest matching code wins, so *3 and *31 can both exist. The defaults are AllStarLink's (rpt.conf)."),
    h("table", { class: "stack" },
      h("thead", {}, h("tr", {},
        h("th", {}, "Code"),
        h("th", {}, "Action"),
        h("th", { class: "ex" }, "Example"),
        h("th", { title: "Needs a DTMF login, once logins are set up below" }, "Login"),
        h("th"))),
      body),
    h("div", { class: "row", style: "margin-top:10px" },
      h("button", {
        class: "b sec",
        onclick: () => { addRow({ code: "*", action: "connect" }); markDirty(); },
      }, "Add command"),
      h("button", {
        class: "b sec",
        onclick: () => {
          fill(defaults);
          markDirty();
          showToast("Defaults restored. Save to keep them.");
        },
      }, "Restore defaults")));

  commandsCard.read = () => [...body.children]
    .map(row => row.read())
    .filter(command => command.code.length > 1);

  const macros = listEditor(
    "Macros",
    state.config.macros,
    [["code", "Code"], ["cmd", "Runs command", "text", 47]],
    { code: "*5", cmd: "" },
    "A macro runs commands from the table above. For example, *51 can run *355553 to link the parrot. Several commands in a row, like *32000*81. Macros are checked before the commands above.",
    "macros");

  const quick = listEditor(
    "Dashboard buttons",
    state.config.quick || [],
    [["label", "Name"], ["cmd", "Runs command"]],
    { label: "", cmd: "" },
    "One-tap buttons on the dashboard's Quick commands tile. Each runs a command on this node, as if keyed on the radio. Up to 6.",
    "quick");

  app.append(commandsCard, macros, quick, dtmfLogins());
}
