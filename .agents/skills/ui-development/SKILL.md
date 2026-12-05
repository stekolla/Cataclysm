---
name: ui-development
description: Choose UI patterns and implement or modify Cataclysm menus, editors, categorized content, keyboard interactions, and bundled Lua UI.
---

# UI Development

1. Identify what the player is trying to accomplish, which action commits a change, and how cancellation works.
2. Consult the [UI pattern guide](../../../docs/en/ui-patterns.md) and choose the appropriate pattern.
3. Inspect the matching [component gallery example](../../../docs/en/ui-components.md#development-component-gallery) and a production consumer.
4. Reuse the existing component. Extend it when a generally useful capability is missing.
   Check the [shared framed-menu primitives](../../../docs/en/ui-components.md#framed-menus)
   before adding geometry. They own frame, title, panes, spacing, and footer placement;
   the screen or component owns content and interaction. Document any necessary deviation.
5. Keep authoritative gameplay state, availability, validation, and persistence in the caller.
6. Follow the [keyboard standards](../../../docs/en/change-a-menu.md). Verify actual input and rendering at normal and minimum sizes using the [browser harness](../browser-testing/SKILL.md).
7. Capture and inspect screenshots of the production interface at normal and narrow supported
   viewport sizes, and wide when placement depends on width. Verify semantic ordering,
   appropriate information density, visible current values, effective space utilization, useful
   descriptions, and the absence of unnecessary interaction. Evaluate whether the layout fits the
   player's actual task; component reuse alone does not establish good UI design.
8. Update component documentation and gallery examples when shared behavior changes. Use [build validation](../build-validation/SKILL.md) to select checks and report remaining verification limits.

Do not represent categories of equivalent entries as horizontal tabs. Use static headings for
modest collections and an expandable vertical tree for large hierarchical collections. Make
search independent of expansion and restore browsing state by stable ID.
For distinct functional views, use `tab_navigation` and the canonical `menu_style::draw_menu_tabs`
with shared menu geometry. Do not draw a separate tab strip or manage a second active tab index.

| Interaction                                    | Component or pattern                     |
| ---------------------------------------------- | ---------------------------------------- |
| Simple selection                               | `uilist`                                 |
| Categorized selection                          | Grouped vertical list                    |
| Large hierarchical catalogue                   | Expandable `catalogue::tree`             |
| Selection with substantial details             | Grouped `detail_list`                    |
| Multiple selections                            | Multi-selection `detail_list`            |
| Property editing                               | `settings_list`                          |
| Property editing with substantial descriptions | Grouped `settings_list` with detail pane |
| Distinct functional screens                    | `tab_navigation`                         |
| Final review                                   | `sectioned_summary`                      |
| Focused confirmation                           | `query_popup`                            |
