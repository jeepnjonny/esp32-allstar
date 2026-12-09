# Web page

The node serves one page, `dist/index.html`, embedded gzip-compressed in the
firmware. That file is built from the readable source in `src/` and committed,
so building the firmware never needs Node.js. Only editing the page does.

## Editing the page

```
cd web
npm install          # once: esbuild and ws
npm run dev          # preview at http://127.0.0.1:3000 with a mock node
# edit files in src/, reload the browser
npm run build        # writes dist/index.html, prints its size
```

Commit `src/` and `dist/index.html` together. CI rebuilds the page and fails
if `dist/index.html` does not match `src/`. Never edit `dist/` by hand.

The preview serves `src/` directly as ES modules, so there is no build step
while editing. Its settings schema, defaults and DTMF actions are read from
`main/config.h` and `main/cmd_table.c`, so a new setting shows up in the
preview as soon as it is in the firmware. The status, links and other sample
data are in `tools/mock-server.mjs`. Use `HOST=0.0.0.0 npm run dev` to open it
from a phone on the same network.

## Layout

| Path | What it holds |
|---|---|
| `src/index.html` | Page shell: header, nav, `#app` |
| `src/styles/` | `tokens.css` colors, `base.css`, `components.css`, `forms.css`, `responsive.css` (phone layout) |
| `src/js/main.js` | Entry point: registers the pages and boots |
| `src/js/core/` | `api.js` fetch helper, `dom.js` (`h()` element builder), `state.js` (the one shared store), `router.js`, `format.js` |
| `src/js/features/` | Session and login, WebSocket, connect, Wi-Fi picker, mu-law encoder for voice uploads |
| `src/js/pages/dashboard/` | Tiles, live values from the WebSocket, customizer, control operator tile |
| `src/js/pages/settings/` | Schema-driven fields, sections, save and unsaved-change guard; `schema.js` decides which section each setting goes in, `sections/` holds the hand-built editors (commands, logins, peers, tones, voice) |
| `src/js/pages/system.js` | Wi-Fi, passwords, firmware update, backup and restore, log, reboot |
| `src/js/ui/` | Small shared widgets |
| `tools/build.mjs` | Bundles and minifies `src/` into `dist/index.html` (esbuild) |
| `tools/mock-server.mjs` | The preview server |

A new setting in `main/config.h` appears on the Settings page by itself. It
lands in the section `schema.js` maps its group to, or in "Other".

## Size

The firmware stores the gzip of `dist/index.html`. `npm run build` prints both
sizes; at the time of writing the page is 66 KB, 24 KB gzipped.
