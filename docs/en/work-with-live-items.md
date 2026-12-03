# Work with live items

An item can move between map stacks, vehicles, inventories, and containers. Use
[`safe_reference<item>`](../../src/safe_reference.h) if a reference may outlive that operation,
and still check validity before using it. It does not keep a destroyed item alive.

## Handle item lifetime

Use a borrowed reference for immediate access and `detached_ptr` for transfers that take ownership. `safe_reference<item>` can be serialized. `cache_reference<item>` is useful across turns but cannot be serialized. A safe reference follows the original stack after a split and the resulting stack after a merge.

## Processing nested items

Top-level map and vehicle active item caches track the outer item that is placed in the world. If a
nested item needs per-turn or periodic processing, its parent containers must also report that they
need processing so the outer item stays in the cache.

Use the normal item and `item_contents` mutation APIs when changing active state, processing-related
flags, or contents. These paths invalidate the cached processing-item list up the parent chain and
resync the placed top-level item with the map or vehicle active cache when needed. Avoid changing
`item_tags`, `item_contents` storage, or active state directly unless the caller also invalidates the
processing cache upward.

Processing cadence is inherited from the fastest processing child. A food container with an active
tool inside it must keep the active tool's one-turn cadence even though food-only containers can use
a slower rot cadence. If a mutation can change `item::processing_speed()`, re-adding the outer item
to the active cache moves an existing reference to the correct speed queue instead of leaving stale
entries behind.

When processing contents recursively, take a mutation-safe snapshot of `contents.processing_items()`
before detaching or processing children. Preserve parent container context such as sealed or
preserving containers while processing nested food so rot behavior remains unchanged.

For placement or consumption changes, exercise the mutation through the code that owns the
item and check that handles still resolve or invalidate as expected. The
[active item cache tests](../../tests/active_item_cache_test.cpp) cover placed items and
processing cadence.
