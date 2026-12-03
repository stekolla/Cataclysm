# Apply a status effect

An [`effect_type` definition](../../data/json/effects.json) does not apply itself. Follow the
actual caller as well as a comparable definition: a `consume_drug` action, monster
`attack_effs`, an [enchantment](attach-an-enchantment.md), or a [dialogue effect](add-npc-dialogue.md).
Those callers do not all accept the same fields or duration format. Check whether the effect
should be global or on the body part actually hit.

## Duration, intensity, and removal

With `int_dur_factor`, [the effect implementation](../../src/effect.cpp) uses integer division
of duration by the factor, plus one, then caps the result. Check just below and at a multiple.
Scaling modifiers apply once per step above intensity 1. Follow `drunk` in the shipped
definitions rather than copying its numbers.

For `effects_on_remove`, expiry triggers the follow-up by default. Early removal needs
`allow_on_remove`. An expired parent has no duration left to give its follow-up; give that
follow-up an explicit duration instead. Do not set both an explicit duration and
`inherit_duration`, or both an explicit intensity and `inherit_intensity`. A follow-up inherits
the parent's body part unless the definition selects a different one. See `adrenaline`.

Use the [effect tests](../../tests/effects_test.cpp) as a starting point. Verify application,
reapplication, and both removal paths through the actual caller, including body-part scope
where applicable.
