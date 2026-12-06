# Browser development snapshots

A snapshot saves one prepared character and its world, including the world's map and dimension
data. Use one to repeat a gameplay interaction without regenerating a world or rerunning setup.
This is a development tool for the isolated [`./browser` harness](../../build-scripts/README.md),
not a backup tool for ordinary browser saves.

```sh
./browser start
./browser scenario robotics-location --location robotics_showroom
./browser snapshot create showroom-initial --description "Before testing showroom access"
./browser snapshot info showroom-initial

# Interact using normal controls, then restore the checkpoint.
./browser snapshot restore showroom-initial --discard
./browser scenario points
```

Create from idle gameplay, not a title screen, dialogue, or other modal. Creation performs a
normal save, waits for the browser's persistence flush, and copies the committed save from
IndexedDB. It does not copy the Chromium profile or configuration. A failed save or incomplete
copy does not publish a checkpoint. Names are lowercase letters and numbers with optional
`-` or `_` separators and may not replace an existing snapshot.

Restoring reloads without saving the current game. Inspect or save any gameplay you want to
keep first; `--discard` confirms the reload. Each restoration installs a fresh world copy in
the harness' isolated browser profile and loads the exact saved character. It does not replace
another world or modify the stored checkpoint. Restored worlds remain available in that profile
until the harness resets or stops. An artifact version mismatch warns rather than blocking a
compatible save; an unsupported save format fails. Scenario inspection points are reattached
only when the recorded site and dimension still match. The original setup script is not rerun.

`./browser snapshot list`, `./browser snapshot info NAME`, and `./browser snapshot delete NAME`
run without Docker or an active browser (using host Node.js). Checkpoints are stored in ignored
`out/browser/snapshots/` and survive a harness restart. `info` verifies payload checksums;
`delete` permanently removes the checkpoint. A checkpoint can contain up to 4,096 files and
512 MiB of saved world data.
