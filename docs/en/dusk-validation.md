# Validate Dusk artwork

Run the [Dusk workflow](../../.github/workflows/dusk.yml) locally with Python 3.12 or newer,
the [art dependencies](../../scripts/requirements.txt), Node 22.2 or newer and the
[JSON formatter prerequisites](../../build-scripts/README.md#format-and-lint).
Start from the repository root.

```sh
python3 -B scripts/check_dusk.py --base main
```

The check rebuilds each atlas in a fresh directory under `out/`. It compares decoded pixels,
configuration and file names with the bundled atlases. It never installs art or accepts a review.
Use [the generation commands](change-the-bundled-tileset.md) to install changes deliberately.
Omit `--base main` when a checkout has no local main branch and only current previews are needed.

## Resolve a coverage failure

Run `python3 -B scripts/dusk_local/coverage.py` for the fast check. Open
`out/dusk-review/coverage.csv` for each ID, state, source file and resolution. The report counts
lookups. A single wearable item may have a ground sprite, a worn layer and an overmap marker.

- Assign an ID in the [local drawing programs](../../scripts/dusk_local/) or the
  [overmap drawing programs](../../scripts/dusk_overmap/). Add multiple IDs to one drawing when
  the objects share a silhouette. A parent found incidentally during gameplay does not count.
- For terrain or furniture with deliberate `looks_like` reuse, record the exact target in
  [exceptions.csv](../../scripts/dusk_local/exceptions.csv). The target must have a direct
  registration in the same atlas. Chains and cycles fail.
- For an invisible trigger, an internal placeholder or a character layer intentionally left
  clear, leave the target empty and give the reason. Remove the decision once artwork exists.
  Review exceptions alongside the content change.

The audit covers declared items and monsters, terrain, furniture, traps, fields, vehicle
components and their broken and explicitly openable states, clothing, gun layers, mutations,
bionics, effects, overmap terrain, weather and markers. Inspect generated content, inherited
state combinations, handheld tools, pose changes and conditional visibility in the game.
The renderer still controls what a player can see.

## Review an assembled location

Run `python3 -B scripts/dusk_overmap/review.py --base main`. Look under `out/dusk-review/`
or download the pull request's **dusk-review** artifact. The check compares occupied cells,
orientations, floors, modules, variants, nested sites and the actual pixels they reference.
A shared drawing can reopen several locations. Changing an atlas index alone leaves the
review intact.

1. Compare each affected floor at normal and reduced zoom. Look for shifted boundaries,
   severed lanes, implausible entrances and hints about hidden rooms. Check the
   [editor preview](../../utilities/map-editor/README.md) and inspect partial reveal in game.
2. Check representative joins in game for procedural sites. The sheets show fixed chunks,
   modules and samples of variants. Sparse world boundaries are displayed as inventories.
3. Fix any art or placement issues and regenerate. Ask the reviewer to inspect the final
   sheets. Only after review, record the exact site and digest printed by the check.

```sh
python3 -B scripts/dusk_overmap/review.py --accept "overmap_special/Prison" REVIEWED_DIGEST
```

Use the literal value `removed` only after reviewing a removal. Each invocation accepts one
site. It still reports failure if other reviews remain. Include the changed
[review records](../../scripts/dusk_overmap/reviewed.tsv) in the same change. A later edit
that changes the digest requires a new review.

The initial records capture the existing layouts, including locations with multiple floors.
They cover a wider set than the dedicated illustrations. The records attest to a specific
layout and artwork. Reviewer identity and independent approval belong to the pull request.

## Enforce before merge

Once the workflow has run on GitHub, make **Dusk coverage and illustration review** a
required check on `main`. Verify it against a proposed change with an unreviewed footprint
and another with an unmapped ID. Confirm each blocks merging, then confirm that deliberate
artwork and review clear the failures. A local pass cannot verify branch protection.
