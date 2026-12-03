# Items Cookbook

Here are some common tasks that you might want to do with items.
[For more on item(game objects), check here.](game_objects.md)

## Item data conventions

For comestibles, `healthy` grants general health immediately when positive. Ordinary food has no
health penalty. A comestible with `health_supplement` shares the once-per-day supplement cooldown.

Use `meal_calorie_multiplier` only for selected prepared foods. It defaults to `1.0` and applies
after calculating the calories contributed by ingredients. The bonus appears in inspection and
applies when eating the finished dish, but does not transfer when the dish is used as an ingredient.
The initial examples are `soup_veggy` (+10% calories, +1 health) and `soup_meat` (+25% calories,
+4 health).

- Use `str_sp` for translatable names with identical singular and plural forms.
- Give digital files, including scanned books, at least 1 ml volume. Zero-volume items are rejected.
- For standalone item groups, use `[ "item_id", weight ]` entries in `items`.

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

## Moving items from one tripoint to another

```cpp
auto move_item( map &here, const tripoint &src, const tripoint &dest ) -> void
{
    map_stack items_src = here.i_at( src );
    map_stack items_dest = here.i_at( dest );

    items_src.move_all_to( &items_dest );
}
```
