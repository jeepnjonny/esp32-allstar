import { h } from "../../core/dom.js";
import { stackCell } from "../../ui/table.js";
import { markDirty } from "./dirty.js";

/**
 * Editable table for one config list.
 *
 * @param {string} title
 * @param {Array<object>} items     current rows
 * @param {Array<[string,string,string?,number?]>} columns  [field, label, type, maxLength]
 * @param {object} blankRow         row added by "Add"
 * @param {string} note             explanation above the table
 * @param {string} key              config key the section's Save sends
 *
 * The returned card has read() to collect the rows.
 */
export function listEditor(title, items, columns, blankRow, note, key) {
  const card = h("div", { class: "card", "data-list": key }, h("h2", {}, title));
  if (note) card.append(h("p", { class: "muted" }, note));

  const body = h("tbody");

  const addRow = item => {
    const inputs = columns.map(([field, , type, maxLength]) => {
      const input = h("input", {
        value: item[field] ?? "",
        type: type === "bool" ? "checkbox" : type === "int" ? "number" : "text",
        maxlength: maxLength,
      });
      if (type === "bool") input.checked = item[field] !== false;
      input.dataset.field = field;
      input.dataset.fieldType = type;
      return input;
    });

    const row = h("tr", {},
      ...columns.map(([, label], index) => stackCell(label, inputs[index])),
      stackCell("", h("button", {
        class: "b sec",
        onclick: () => { row.remove(); markDirty(); },
      }, "Remove")));

    body.append(row);
  };

  items.forEach(addRow);

  card.append(
    h("table", { class: "stack" },
      h("thead", {}, h("tr", {}, ...columns.map(([, label]) => h("th", {}, label)), h("th"))),
      body),
    h("div", { class: "row", style: "margin-top:8px" },
      h("button", {
        class: "b sec",
        onclick: () => { addRow(blankRow); markDirty(); },
      }, "Add")));

  card.read = () => [...body.children].map(row => {
    const values = {};
    row.querySelectorAll("input").forEach(input => {
      const type = input.dataset.fieldType;
      values[input.dataset.field] = type === "bool" ? input.checked
        : type === "int" ? Number(input.value)
        : input.value;
    });
    return values;
  });

  return card;
}
