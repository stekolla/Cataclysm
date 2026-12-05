---
name: ui-development
description: Implement or modify Cataclysm game interfaces, including menus, editors, and bundled Lua UI. Use when choosing components, changing keyboard interactions, or migrating a screen.
---

# UI Development

1. **Define the interaction.** Identify what the player browses, selects, edits, or confirms.
   Record the existing controls, what commits a change, and what Escape must leave unchanged.
2. **Choose an existing component.** Check the [component inventory](../../../docs/en/ui-components.md)
   and read a comparable production consumer. Extend a component only when it fits the component's
   purpose. Before introducing one, explain why reuse, composition, or a small extension will
   not meet the requirement.
3. **Keep gameplay in the caller.** The caller owns authoritative state, eligibility, validation,
   and persistence. Pass presentation data and stable IDs to the UI; act on the result explicitly.
   Follow the [architecture skill](../architecture/SKILL.md) if the work changes gameplay rules,
   subsystem boundaries, persistent state, or Lua bindings.
4. **Preserve keyboard behavior.** Follow [menu and input standards](../../../docs/en/change-a-menu.md).
   Use the appropriate input context, check contextual shortcuts for conflicts, and display hints
   from active bindings. Test compact-keyboard access, independent detail scrolling where applicable,
   and focus after closing nested screens.
5. **Update reusable demonstrations.** Add or update a [gallery example](../../../docs/en/ui-components.md#development-component-gallery)
   when introducing or materially changing a reusable component. Use the production component
   in the demo; do not replace production-flow checks with gallery checks.
6. **Verify and report.** Use [build validation](../build-validation/SKILL.md) to select checks.
   Follow [browser testing](../browser-testing/SKILL.md) to inspect actual rendering and exercise
   changed interactions at normal and minimum sizes. Report what passed, any limitations found,
   and what you could not verify.

## Choose a component

| Player interaction                          | Start with                                                                                             |
| ------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| Select a general action or entry            | `uilist`                                                                                               |
| Edit values or configuration                | `settings_list`                                                                                        |
| Browse entries with substantial information | `detail_list`                                                                                          |
| Switch between peer pages                   | `tab_navigation`                                                                                       |
| Confirm a decision                          | `query_popup`                                                                                          |
| Edit text                                   | `string_input_popup` for one line; `string_editor_window` for multiline text                           |
| Select gameplay items or quantities         | Existing inventory selector and preset                                                                 |
| Read bounded scrollable text                | `text_viewport` for folded text inside a panel; `scrolling_text_view` for a dedicated scrolling window |
| Build a bundled Lua interface               | [Supported Lua UI bindings](../../../docs/en/write-bundled-lua.md#standard-settings-and-detail-menus)  |
