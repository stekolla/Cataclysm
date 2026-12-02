# Testing Cataclysm

The test cases in `tests/` use the [Catch2 framework](https://github.com/catchorg/Catch2).
Start with a named regression or a narrow tag that covers the behavior you changed.

## Run focused checks

Pass a quoted Catch2 test name, tag, or wildcard to a suite. Use `--list` to find eligible
case names. Listing uses the existing binary and skips game initialization. Use `--no-build`
when the binary already contains the C++ you need to verify. The Linux runner reads the current
JSON from the checkout and uses a fresh test directory for each focused run.

```sh
./test unit 'dialogue_escape_does_not_select_an_option'
./test integration --list
./test integration 'refugee_center_staff_offer_their_own_work' --no-build
./test data 'owen_mercer_dialogue' --no-build
./test wasm 'dialogue_window_handles_keyboard_input'
./test wasm 'dialogue_window_handles_keyboard_input' --no-build
```

Unit cases skip game initialization. Data cases use the production definition loader and test
fixtures without creating a playable world or loading a map. Integration cases use the game
harness. Focused Wasm builds update only the test executable and its assets. The runner rejects
filters that match no eligible cases.

`./test focus` and `./test focus --wasm` remain available for existing-build reruns. Prefer a
named suite so the runner can select the appropriate initialization. When invoking the Linux
binary directly, use a fresh `--user-dir` for each concurrent run.

To benchmark waiting near 576 burning tiles, build the Linux test runner and run the hidden
benchmark with a fixed seed:

```sh
bash build-scripts/run-docker.sh bash -ec '
  cmake --build --preset linux-tests
  PROFILE_WAIT_SCENE=fire out/build/linux-tests/tests/cata_test --rng-seed 1 \
    --user-dir="$(mktemp -d)" \
    "activity skip wait timing"
'
```

The benchmark reports milliseconds per game tick for field and map-cache work with a fixed
ground-fire footprint, then milliseconds per calendar turn for an actual one-minute wait. The
phase workload changes one source per tick to exercise lightmap rebuilds; it is not a breakdown
of the actual wait.

Use `PROFILE_WAIT_SCENE=fireplace` or `PROFILE_WAIT_SCENE=hay_fire` to benchmark a refueled
fireplace or a spreading fire across a submap boundary. Fixed-window waits still tick fields
in the submaps reached by fire; other submaps use the normal end-of-window batch update.

The open-ground scene also reports how many fire tiles remain above ground at the end of the
phase workload. Ground fires spread, grow, and naturally decay on three-second pulses, but
still age, consume local fuel, and respond to water between pulses.

## Choose validation by change

| Change                                  | Start with                                                                                         |
| --------------------------------------- | -------------------------------------------------------------------------------------------------- |
| Markdown                                | Formatting and affected links                                                                      |
| Dialogue wording or item prices         | Changed-file syntax and format checks, then `./test data game_data_loads_and_finalizes --no-build` |
| Dialogue conditions or knowledge gates  | A named data test with `--no-build` for JSON-only edits                                            |
| Mission objectives, rewards, or effects | A named data or integration test based on whether the effect needs a world                         |
| C++ logic                               | An incremental build and a named test                                                              |
| Browser input or rendering              | A named Wasm test using the affected window or renderer                                            |
| Browser assets                          | Refresh the asset packages and inspect the affected result                                         |

Run the affected full suite when a change touches shared behavior outside the focused checks
or the scope of a regression is unclear. Use a manual playthrough when behavior spans screens
or systems and automated checks leave a gap. [Serve the existing Wasm build](building.md#testing-and-reusing-a-browser-build).

```sh
./test unit          # Isolated Linux unit suite (also: ./test)
./test data          # Linux data suite
./test integration   # Linux gameplay integration suite
./test linux         # All three Linux suites
./test browser-smoke # Standalone player game startup, sizing, and browser saves
./test wasm          # Wasm suite and standalone player smoke checks
./test all           # Linux and Wasm routes, sequentially
```

CI runs the Linux unit suite. Use `[unit]` for isolated cases, `[data]` for cases that need
loaded definitions, and `[wasm]` for cases that need the browser, video, or GPU. Legacy cases
without one of those tags remain in integration. The launcher reports elapsed time separately
from test initialization and execution. Catch2 case durations measure individual assertions and
test setup within the case.

## Guidelines

Put tests for a named NPC's authored dialogue, trade, missions, or rewards in
`tests/npc/<npc_name>_test.cpp`. Keep multi-NPC progression tests with the settlement or
questline they cover, and keep dialogue engine and browser tests separate from NPC content.

Write isolated `[unit]` tests by default. Test the smallest behavior that proves the contract
without booting game systems. Use a data test for definition-dependent logic. Add an integration
test when the behavior needs interacting game systems, such as a save failure rolling back a
dimension transition. Give each new test a short
`///` comment explaining what it checks, why it matters, and how it exercises the behavior.

### Browser and UI changes

- Exercise the production refresh path in UI regression tests. Do not prepare layout or paging
  manually.
- For canvas changes, verify the running game's CSS size, backing pixel size, and terminal size
  on resize and high-DPI displays. SDL may overwrite canvas styles during startup.
- For world setup and save changes, test through the browser with the keyboard. Cancel once in
  setup and once in character creation; neither should add an entry to **Continue**. Start two
  games with the same seed and name, reload the page, and verify that deleting one leaves the
  other playable. Check death reload on both Survivor and Extinction.

Survivor is the baseline for new worlds. Keep difficulty balance in the preset table
in [`world.cpp`](../../../../src/world.cpp). Test the stored option values as well as the displayed
preset: loading a save must not reapply the current preset table. The original seed text is
for sharing, not for identifying the save directory.

### Mission and dialogue changes

- Give the avatar a valid ID in tests that assign missions, and restore the original ID afterward.
- Count stackable currency by charges when checking payments.
- Exercise conditional dialogue through response generation. A string condition missing from the
  condition dispatcher can silently evaluate to false.

### Test isolation

When creating tests, ensure that all objects used (directly or indirectly) are fully reset before
testing. Several tests have been rendered flaky by properties of randomly generated objects or
interactions between tests via global objects (often the player object). As a general guideline,
test cases should be standalone (one test should not rely on the output of another).

When generating objects with json definitions, use REQUIRE statements to assert the properties of
the objects that the test needs. This protects the test from shifting json definitions by making it
apparent what about the object changed to cause the test to break.

`clear_all_state()` disables normal map generation. When a test needs production mapgen, save the
previous `disable_mapgen` value and turn mapgen back on after clearing state.

Scratch mapgen can register NPCs in the overmap buffer, including on adjacent overmap tiles.
When a fixture can place NPCs, scope cleanup to the affected area and remove newly registered
NPCs and their faction memberships when the test exits.

For an overmap-only assertion, use `Character::setpos` on the fixture avatar to set the
absolute coordinates. The player override also updates the reality bubble and can load or
generate local maps during a long move or z-level change.

## Writing test cases

You can choose several ways to organize and express your tests, but the basic unit is a `TEST_CASE`.
Each test `.cpp` file should define at least one test case, with a name, and optional (but strongly
encouraged) list of tags:

```cpp
TEST_CASE( "sweet junk food", "[food][junk][sweet]" )
{
    // ...
}
```

Within the `TEST_CASE`, the Catch2 framework allows a number of different macros for logically
grouping related parts of the test together. One approach that encourages a high level of
readability is the [BDD](https://en.wikipedia.org/wiki/Behavior-driven_development)
(behavior-driven-development) style using `GIVEN`, `WHEN`, and `THEN` sections. Here's an outline of
what a test might look like using those:

```cpp
    TEST_CASE( "sweet junk food", "[food][junk][sweet]" )
    {
        GIVEN( "character has a sweet tooth" ) {

            WHEN( "they eat some junk food" ) {

                THEN( "they get a morale bonus from its sweetness" ) {
                }
            }
        }
    }
```

Thinking in these terms may help you understand the logical progression from setting up the test and
initializing the test data (usually expressed by the `GIVEN` part), performing some operation that
generates a result you want to test (often contained in the `WHEN` part), and verifying this result
meets your expectations (the `THEN` part, naturally).

Filling in the above with actual test code might look like this:

```cpp
    TEST_CASE( "sweet junk food", "[food][junk][sweet]" )
    {
        avatar dummy;
        dummy.clear_morale();

        GIVEN( "character has a sweet tooth" ) {
            dummy.toggle_trait( trait_PROJUNK );

            WHEN( "they eat some junk food" ) {
                item necco( "neccowafers" );
                dummy.eat( necco );

                THEN( "they get a morale bonus from its sweetness" ) {
                    CHECK( dummy.has_morale( MORALE_SWEETTOOTH ) >= 5 );
                }
            }
        }
    }
```

Let's look at each part in turn to see what's going on. First, we declare an `avatar`, representing
the character or player. This test is going to check the player's morale, so we clear it to ensure a
clean slate:

```cpp
avatar dummy;
dummy.clear_morale();
```

Inside the `GIVEN`, we want some code that implements what the `GIVEN` is saying - that the
character has a sweet tooth. In the game's code, this is represented with the `PROJUNK` trait, so we
can set that using `toggle_trait`:

```cpp
GIVEN( "character has a sweet tooth" ) {
    dummy.toggle_trait( trait_PROJUNK );
```

Now, notice we are nested inside the `GIVEN` - for the rest of the scope of that `GIVEN`, the
`dummy` will have this trait. For this simple test it will only affect a couple more lines, but when
your tests become larger and more complex (which they will), you will need to be aware of these
nested scopes and how you can use them to avoid cross-pollution between your tests.

Anyway, now that our `dummy` has a sweet tooth, we want them to eat something sweet, so we can spawn
the `neccowafers` item and tell them to eat some:

```cpp
WHEN( "they eat some junk food" ) {
    dummy.eat( item( "neccowafers" ) );
```

The function(s) you invoke at this point are often the focus of your testing; the goal is to
exercise some pathway through those function(s) in such a way that your code will be reached, and
thus covered by the test. The `eat` function is used as an example here, but that is quite a
high-level, complex function itself, with many behaviors and sub-behaviors. Since this test case is
only interested in the morale effect, a better test would invoke a lower-level function that `eat`
invokes, such as `modify_morale`.

Our `dummy` has eaten the `neccowafers`, but did it do anything? Because they have a sweet tooth,
they should get a specific morale bonus known as `MORALE_SWEETTOOTH`, and it should be at least `5`
in magnitude:

```cpp
THEN( "they get a morale bonus from its sweetness" ) {
    CHECK( dummy.has_morale( MORALE_SWEETTOOTH ) >= 5 );
}
```

This `CHECK` macro takes a boolean expression, failing the test if the expression is false.
Likewise, you can use `CHECK_FALSE`, which will fail if the expression is true.

## Requiring or Checking

While the `CHECK` and `CHECK_FALSE` macros make assertions about the truth or falsity of
expressions, they still allow the test to continue, even when they fail. This lets you do several
`CHECK`s, and be informed if one _or more_ of them do not meet your expectations.

Another kind of assertion is the `REQUIRE` (and its counterpart `REQUIRE_FALSE`). Unlike the `CHECK`
assertions, `REQUIRE` will not continue if it fails - this assertion is considered essential for the
test to continue.

A `REQUIRE` is useful when you wish to double-check your assumptions after making some change to the
system state. For example, here are a couple of `REQUIRE`s added to the sweet-tooth test, to ensure
our `dummy` really has the desired trait, and that the `neccowafers` really are junk food:

```cpp
    GIVEN( "character has a sweet tooth" ) {
        dummy.toggle_trait( trait_PROJUNK );
        REQUIRE( dummy.has_trait( trait_PROJUNK ) );

        WHEN( "they eat some junk food" ) {
            item necco( "neccowafers" );
            REQUIRE( necco.has_flag( "ALLERGEN_JUNK" ) );

            dummy.eat( necco );

            THEN( "they get a morale bonus from its sweetness" ) {
                CHECK( dummy.has_morale( MORALE_SWEETTOOTH ) >= 5 );
            }
        }
    }
```

We use `REQUIRE` here, because there is no reason to continue the test if these fail. If our
assumptions are wrong, nothing that follows is valid. Clearly, if `toggle_trait` failed to give the
character the `PROJUNK` trait, or if the `neccowafers` turn out not to be made of sugar after all,
then our test of the morale bonus is meaningless.

You can think of `REQUIRE` as being a prerequisite for the test, while `CHECK` is looking at the
results of the test.
