# Add a character activity

Create an activity when an action spans turns and may need to stop or resume. Follow a shipped
entry in [player activities](../../data/json/player_activities.json) and its
[actor](../../src/activity_actor.cpp). The activity type sets shared policy; the actor holds
state for one run.

## Start, advance, or end

Implement `start`, `do_turn`, and `finish` on the [activity actor](../../src/activity_actor.h).
Use `start` to initialize state; do not rely on it to reconstruct state after loading. Apply
completion effects in `finish`; make cancellation safe before any progress and after partial
progress. Check `canceled` when interrupting must undo or release something. Do not silently
treat a canceled activity as completed.

## Resume an activity after loading a save

Serialize the actor data that is needed after reload, and add its deserializer to the
activity actor registry. The activity must resume from the saved progress, not start over or
grant the result twice. When deciding if two activities can resume into one another, compare
the identity of their work, not only the activity ID.

For a Lua-backed actor, follow the callback registration in shipped content and
the [bundled Lua lifecycle](write-bundled-lua.md). Verify the actor through the caller rather
than calling a callback alone.

Exercise normal completion, interruption, and save/reload mid-progress. Start with the focused
[activity tests](../../tests/player_activities_test.cpp); use a browser save when the change
depends on persistence in the browser.
