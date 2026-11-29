# Testing Cataclysm

The test cases in `tests/` use the [Catch2 framework](https://github.com/catchorg/Catch2). Run the
Linux test-only route and browser route through the repository's Docker environment:

```sh
./test              # Isolated Linux unit tests (also: ./test unit)
./test integration  # Linux tests that use the game harness
./test linux        # Both Linux suites
./test wasm         # Browser tests
./test all          # Linux and browser suites, sequentially
```

Use `./test integration` for non-graphical gameplay checks and `./test wasm` for changes that
need the browser, video, or GPU. `./test all` already runs all routes; don't repeat them afterward.
For visible changes such as a main-menu edit, check the running browser game as well: the
automated suites do not verify every screen. See the [build guide](building/cmake.md#testing-and-reusing-a-browser-build)
to serve the Wasm test build without rebuilding it.

Both Linux suites use the same test executable but run in separate processes. The unit suite
selects `[unit]` cases and does not load game data, initialize a world, or build a map. Mark cases
`[unit]` only if they can run without that setup. The integration suite runs the remaining
eligible Linux cases, including unclassified legacy cases. Both exclude `[slow]`, `[wasm]`,
and hidden cases, as before. CI runs only the unit suite. Run integration and browser
tests explicitly when a change needs them. Tests that require video or GPU initialization
must have the `[wasm]` tag and run through the browser route. The browser route builds the Wasm game
and test runner, then runs the tests in headless Chromium.

The test launcher streams output locally and in CI. The Catch2 runner prints each completed
case's duration by default, followed by case totals, assertion totals, and elapsed time.
Use `--durations no` when invoking the Catch2 binary directly to suppress the per-case timings.

The browser runner uses a fixed random seed and CPU compute. It also checks the canvas, viewport
resizing, default tileset, and saved settings. Both runners use fixtures from `tests/data/TEST_DATA`
in temporary user directories; the player-facing browser archive excludes those fixtures. The Wasm
test runner embeds the ASCII and isometric tilesets used by tile-context tests.

After building a suite, list the registered CTest checks or rerun a named check without rebuilding:

```sh
bash build-scripts/run-docker.sh ctest --test-dir out/build/wasm-tests --show-only
bash build-scripts/run-docker.sh ctest --test-dir out/build/wasm-tests \
    --verbose --no-tests=error -R '<CTest test name regex>'
```

Use `out/build/linux-tests` with `-R '^unit$'` or `-R '^integration$'` to run a Linux suite
without rebuilding. `-R` selects CTest checks, not Catch2 case names or tags.

## Guidelines

Write isolated `[unit]` tests by default. Test the smallest behavior that proves the contract
without booting game systems. Add an integration test only when the interaction itself is the
contract, such as a save failure rolling back a dimension transition. Give each new test a short
`///` comment explaining what it checks, why it matters, and how it exercises the behavior.

### Browser and UI changes

- Exercise the production refresh path in UI regression tests. Do not prepare layout or paging
  manually.
- For canvas changes, verify the running game's CSS size, backing pixel size, and terminal size
  on resize and high-DPI displays. SDL may overwrite canvas styles during startup.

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
