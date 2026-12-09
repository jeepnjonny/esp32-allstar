import { state } from "../core/state.js";

/** The name given to a static peer in Settings, or "". */
export function peerName(node) {
  return (state.config?.peers || []).find(peer => peer.node === node && peer.name)?.name || "";
}

/** "2000 · Hub name", or just the number. */
export function nodeLabel(node) {
  const name = peerName(node);
  return name ? `${node} · ${name}` : node;
}
