# Map editor frontend

The editor is a standalone TypeScript and Canvas application. From this directory, run
`npm ci`, then `npm run build` to generate `dist/` for the local map editor server. For live
frontend development, run `npm run dev` with the API server on `http://127.0.0.1:8765` or set
`MAP_EDITOR_API` to another local address. The browser uses the same-origin `/api` routes.

Run `npm test` for unit tests and `npm run test:browser` for mocked browser workflows. If the
Playwright browser is missing, install Chromium with `npx playwright install chromium`.

On the canvas, use the scroll wheel to zoom and middle-button dragging or the Pan tool to
move the view. Arrow keys move between cells; hold Shift to extend a selection. Enter uses
the current tool. With a line or rectangle tool, Enter anchors the shape and a second
Enter stages it. Escape cancels the active gesture or clears the selection. Use the toolbar
or Ctrl/Cmd+Z to undo a staged edit; use Save or Ctrl/Cmd+S to write changes to the checkout.

Placement ranges have one canvas marker at their anchor. Ownership metadata and warnings
remain available in the inspector; per-cell warning markers are off by default. Update
previews target the overmap tile containing the inspected cell and never change editor history.
The assistant is optional and available for one map
at a time; accepting a proposal stages an undoable edit without saving.

For headless export, `window.renderMapPNG(key, tilesetId?)` returns a PNG data URL of the
saved definition using the same orthographic renderer, without viewport overlays or edits.
