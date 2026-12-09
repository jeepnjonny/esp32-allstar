/** Tiny DOM helpers. Every view builds plain elements with these. */

/** Find one element. */
export function $(selector, root = document) {
  return root.querySelector(selector);
}

/**
 * Create an element.
 *
 * attrs accepts:
 *   class      -> className
 *   on<event>  -> event listener ("onclick", "oninput", ...)
 *   true       -> empty attribute
 *   false/null -> skipped
 *   anything   -> string attribute
 * Children may be strings, nodes, or nested arrays; null/false are skipped.
 */
export function h(tag, attrs = {}, ...children) {
  const element = document.createElement(tag);

  for (const [key, value] of Object.entries(attrs || {})) {
    if (key.startsWith("on")) element.addEventListener(key.slice(2), value);
    else if (key === "class") element.className = value;
    else if (value === true) element.setAttribute(key, "");
    else if (value !== false && value != null) element.setAttribute(key, value);
  }

  appendChildren(element, children);
  return element;
}

/** Append children, flattening arrays and skipping empty values. */
export function appendChildren(element, children) {
  for (const child of children.flat(Infinity)) {
    if (child == null || child === false) continue;
    element.append(child.nodeType ? child : document.createTextNode(String(child)));
  }
  return element;
}

let labelCounter = 0;

/** A <label> tied to its input, so tapping the text focuses the field. */
export function labelFor(text, input) {
  if (!input.id) input.id = "field-" + ++labelCounter;
  return h("label", { for: input.id }, text);
}

/** Set several text values at once; harmless when an element is missing. */
export function setText(element, text) {
  if (element) element.textContent = text;
}
