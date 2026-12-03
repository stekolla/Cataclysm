# Add a field

Follow a shipped [field type](../../data/json/field_type.json) and its creator. A field definition
does not place itself; follow the emitter, mapgen, or an [ammo effect](define-damage-and-projectile-effects.md)
that creates it. Check the intensity it starts with separately from what each intensity does.

Read [the field loader](../../src/map/field_type.cpp) for accepted duration and intensity fields.
If it applies an effect, verify the target and effect through that field, not by adding the
effect directly to a character. Verify both a newly occupied tile and aging or removal;
selection, intensity decay, and effect application are separate behaviors.
