import { api } from "../core/api.js";
import { indicator } from "../ui/indicator.js";

/**
 * Connect to a node, then follow the node's link events until the request
 * succeeds or fails. Gives up after 25 seconds. onSent runs once the node
 * has accepted the request.
 */
export async function connectNode(nodeNumber, mode, statusBox, onSent) {
  if (!nodeNumber) return;

  const show = (text, variant) => statusBox.replaceChildren(indicator(text, true, variant));

  // Only listen for events that happen after this request.
  let lastEventId = 0;
  try {
    const status = await api("/api/status");
    lastEventId = Math.max(0, ...(status.events || []).map(event => event.id));
  } catch {
    // No baseline; any event will do.
  }

  show(`Connecting ${nodeNumber}…`, "warn");
  try {
    await api("/api/connect", { node: nodeNumber, mode });
  } catch (error) {
    return show(error.message, "bad");
  }
  onSent?.();

  const deadline = Date.now() + 25000;
  while (Date.now() < deadline) {
    await new Promise(resolve => setTimeout(resolve, 1000));

    let status;
    try {
      status = await api("/api/status");
    } catch {
      continue;
    }

    const event = (status.events || []).find(item => item.node === nodeNumber && item.id > lastEventId);
    if (event) return show(`${nodeNumber}: ${event.msg}`, event.ok ? "on" : "bad");
  }

  show(`${nodeNumber}: no answer after 25 s`, "bad");
}
