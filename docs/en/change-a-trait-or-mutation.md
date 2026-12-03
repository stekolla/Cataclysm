# Change a trait or mutation

Start with a comparable [mutation definition](../../data/json/mutations). Changes to costs,
eligibility, or category membership can affect progression as well as character creation.
Do not infer the odds of granting a trait from its point cost.

## Eligibility and selection

In the [mutation code](../../src/mutation.cpp), category-directed mutagens and the untargeted
`ANY` path use different selection rules. `BALANCED_MUTATIONS` changes the untargeted selection
and the forced-negative roll for a directed mutation. Verify the path that actually grants or
removes the trait.

For cosmetic traits, compare [character creation](../../src/newcharacter.cpp) and
[trait-group generation](../../src/trait_group.cpp). `MALE_EXCLUSIVE` and `FEMALE_EXCLUSIVE`
restrict eligibility. The corresponding `PREFERRED` flags influence automatic selection;
do not use them to prohibit a manual selection.

## Groups of alternatives

Use the mutation's `types` field to refer to a [mutation type](../../data/json/mutations/mutation_type.json).
`mandatory_one` also enables swapping on conflict; `swap_on_conflict` alone allows an optional
exclusive choice. Use a valid `default_trait` for an existing character or template that
lacks a required type. Follow the shipped `skin_tone` entry and check
[the type implementation](../../src/game/mutation_type.cpp) when adding a group.

Load the data and test the relevant selection: allowed and disallowed characters, a switch
between alternatives, or directed and untargeted progression. For overlapping appearance
sprites, see [mutation and bionic overlays](add-game-sprites.md#mutation-sprites).
