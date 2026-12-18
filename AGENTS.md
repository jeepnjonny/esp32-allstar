# Agent guide for esp32-allstar

## Keep the docs in sync

When you add, remove, or change a function or feature, update the docs in
the same change. Do not leave this for later.

1. Read the source first. Every doc claim must match the code.
2. Update the [README.md](README.md) feature table and any build, hardware,
   or behaviour statement that changed.
3. Update [docs/user-guide.md](docs/user-guide.md). This file is the node's
   onboard help.
4. Update the matching guide in [docs/how-to/](docs/how-to/) if the task
   steps changed. Update other `docs/` pages that state the changed fact.
5. Rebuild the generated web pages after you change `docs/user-guide.md` or
   `web/src/`:

   ```sh
   cd web
   npm ci
   npm run build
   ```

   This writes `web/dist/index.html` and `web/dist/help.html`.
6. Commit both `web/dist/` files with the source change. CI fails if they
   are out of date.

The onboard help is `web/dist/help.html`, built from `docs/user-guide.md` by
`web/tools/build-help.mjs`. Local doc links show as plain text on that page.
Keep the wording clear without the links.
