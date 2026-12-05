---
name: browser-testing
description: Validate Cataclysm user interfaces, keyboard navigation, dialogue, gameplay (including Lua), browser rendering and resizing, and save/load in the running browser game.
---

# Interactive Browser Testing

For general-purpose UI components, open the **UI Component Gallery** from the development
browser build's title screen with `./browser press Control+g`. The
[gallery](../../../docs/en/ui-components.md#development-component-gallery) uses production
widgets without needing a world. Use `status` to check actual canvas dimensions after resizing;
the browser viewport can be smaller than the effective game canvas.

1. Determine whether the existing `wasm-tiles` player and assets contain the changes under test.
   If compilation or asset refresh is needed, follow [build validation](../build-validation/SKILL.md).
   The [browser harness](../../../build-scripts/README.md#interactive-browser-testing) never builds.
2. Run `./browser start` to start or reuse a checkout-local session. Use `./browser reset` only when
   a fresh, empty test profile is needed; it discards the existing harness session.
3. Check `./browser status` and inspect a `./browser screenshot`. Runtime initialization and
   correct canvas sizing do not prove that the intended screen is visible.
4. Navigate with actual `press`, `type`, or short `sequence` commands. Establish the current screen
   before sending a sequence; never blindly replay a long sequence.
5. Inspect what changed and capture screenshots at meaningful checkpoints. For focus, rendering, or
   startup problems, check `status` and `logs --errors` before trying to recover.
6. For save/load, use the game's normal save action before `reload`; reloading does not save.
   Stop the harness when it is no longer needed, unless the session should be preserved for follow-up.
7. Report what was actually observed and what remains unverified. Source inspection, successful
   compilation, and automated test passes do not substitute for browser interaction when evaluating UI changes.

## Compact-keyboard validation

Every supported UI operation needs a default route on a compact laptop keyboard. For input
changes, start with a fresh harness profile and check the affected screens using ordinary US
keyboard keys only. Don't use the harness's synthetic Page Up/Down, Home/End, Insert, forward
Delete, function or keypad keys, or the mouse in this pass.

Check ordinary and accelerated navigation, independent description scrolling without moving
the selection, tab changes, contextual shortcuts, filter and editor text entry, and Escape
through nested screens. Compare the hints with the configured bindings and check modal focus
after returning. Then run a separate regression pass for retained extended shortcuts. Record
any screen you couldn't reach or state you couldn't reproduce. Synthetic input tests do not
establish compatibility with every physical keyboard layout.
