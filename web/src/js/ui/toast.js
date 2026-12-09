import { $ } from "../core/dom.js";

let hideTimer;

/** Show a short status message at the bottom of the page. */
export function showToast(message, isError = false) {
  const toast = $("#toast");
  if (!toast) return;

  toast.textContent = message;
  toast.style.color = isError ? "var(--bad)" : "";
  toast.style.display = "block";

  clearTimeout(hideTimer);
  hideTimer = setTimeout(() => {
    toast.style.display = "none";
  }, 3500);
}
