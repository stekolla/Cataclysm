# Browser content and image preparation benchmark

The opt-in runner compares preparation strategies in Chromium using the Emscripten packages for
Cataclysm: Fault Lines. It serves a standalone page on loopback and uses a fresh Chromium process
for each workload and mode. It reads existing assets and writes temporary benchmark artifacts
outside the game and browser save directories.

Run from the repository root with existing `cataclysm-data` and `cataclysm-graphics` packages. The
[asset refresh target](../../build-scripts/README.md#refresh-browser-assets) can regenerate the
packages independently of the executable.

```sh
mkdir -p out
bash build-scripts/run-docker.sh node scripts/benchmark-preparation.mjs >out/preparation.jsonl
```

The default is three rounds with two and four workers. Use `--repeats=1 --workers=2` for a smoke
run and `--packages=PATH` to read a different build's packages. The runner reverses the order of
modes in alternating rounds. Run it without live gameplay, builds, or other benchmarks competing
for CPU and memory.

## Workloads and measurements

- **Content.** Read the actual data package, decode and parse every file under `/data/json/`,
  and emit an ordered index of declared types, IDs, abstracts, and `copy-from` references. The
  original serial path copies each file's byte range and creates a decoder per file. The
  optimized serial path uses views and reuses a decoder. The remaining source-based modes use
  the optimized preparation routine.
- **Images.** Read the actual graphics package, decode all bundled PNGs using Chromium, and
  produce dimensions and RGBA pixels in package order. The original serial path copies each PNG
  range and creates a canvas per sheet. The optimized serial path uses views and reuses a canvas.
  The remaining source-based modes use the optimized preparation routine. These operations
  represent file preparation and decode. The live game performs C++ JSON loading and finalization,
  SDL image decoding, and renderer texture upload through its own paths.

| Mode               | Measured behavior                                                                                             |
| ------------------ | ------------------------------------------------------------------------------------------------------------- |
| Original serial    | Copy each input and prepare on the main thread.                                                               |
| Optimized serial   | Prepare on the main thread with views and reusable scratch state.                                             |
| Prebuilt           | Read a separately staged binary output from the loopback server.                                              |
| Persistent cache   | Prepare and commit on a cold IndexedDB miss. Read, validate, and use the saved archive after reload on a hit. |
| On-demand workers  | Start a fresh worker set for each request and terminate it on completion.                                     |
| Persistent workers | Start workers for the first request and reuse all of them for the next request in the same page.              |
| Hybrid workers     | Reuse one resident worker and start and terminate additional workers per request.                             |

Worker timings include pool readiness, copying inputs into transferable slices, execution,
transfer back to the main thread, and deterministic archive assembly. The cache records are keyed
by package fingerprint, browser identity, and format version. Cache writes complete in an IndexedDB
transaction and reads validate recorded checksums. A separate stage uses Chromium to prepare each
output once and writes a temporary uncompressed binary archive. Its preparation timing and the
prebuilt archive size indicate the cost of preparing these products ahead of deployment.

Each JSON line records individual timings. End-to-end time includes the loopback read of the
package or prebuilt archive and the phases needed to produce that mode's usable archive. The HTTP
server disables HTTP caching. The warm sample refers to a repeated request in the same browser,
with a page reload between IndexedDB samples. The largest observed gap between 8 ms timer
callbacks is an indicator of main-thread responsiveness during preparation. On Linux, memory is the
largest renderer process high-water mark across the first and warm samples, including verification.
The runner reports the largest renderer resident size immediately before the samples for context.
These process metrics include browser overhead and can include asynchronous reclamation.

The runner verifies every complete archive against the original serial SHA-256 digest. It separately
injects a worker error, an incorrect worker response generation, and a corrupt cache checksum. The
worker faults must discard the attempted output and produce the matching serial result. The cache
fault must rebuild the product and allow the next request to load the repaired record.

## Observed results

Chromium 156.0.8078.4 processed packages from the local build volume at checkout `06f0fcf0`.
The content selection was 2,047 files and 28.1 MiB inside a 43.4 MiB package. The image selection
was 55 PNGs and 4.0 MiB inside a 5.8 MiB package. The resulting index was 1.4 MiB and the decoded
image archive was 110.6 MiB. The staging pass took 240 ms for content, including 125 ms to prepare
the index, and 721 ms for images, including 693 ms to prepare the decoded archive. The times end
before the temporary archive is exported.

Values are medians over three rounds. Paired values are first / warm. Times and timer gaps are in
milliseconds, and peak renderer memory is in MiB.

| Mode             | Content time | Content timer gap | Content peak | Image time | Image timer gap | Image peak |
| ---------------- | -----------: | ----------------: | -----------: | ---------: | --------------: | ---------: |
| Original serial  |    213 / 234 |         146 / 168 |          265 |  439 / 333 |         44 / 37 |        533 |
| Optimized serial |    232 / 283 |         131 / 178 |          274 |  392 / 314 |         49 / 36 |        520 |
| Prebuilt         |        7 / 5 |             7 / 5 |          139 |  304 / 206 |         44 / 37 |        444 |
| Persistent cache |      243 / 4 |           143 / 4 |          202 |  521 / 113 |        137 / 87 |        494 |
| On-demand, 2     |    221 / 184 |           25 / 21 |          280 |  310 / 255 |         31 / 34 |        529 |
| Persistent, 2    |    188 / 137 |           19 / 24 |          352 |  300 / 298 |         46 / 44 |        531 |
| Hybrid, 2        |    224 / 208 |           19 / 20 |          325 |  376 / 282 |         34 / 32 |        530 |
| On-demand, 4     |    280 / 280 |           33 / 26 |          287 |  407 / 311 |         40 / 42 |        603 |
| Persistent, 4    |    236 / 125 |           27 / 23 |          366 |  255 / 290 |         30 / 58 |        651 |
| Hybrid, 4        |    229 / 186 |           24 / 21 |          316 |  251 / 259 |         36 / 46 |        612 |

The prebuilt content index had the lowest first-run time and peak memory. Cached reads after
reload were similarly fast. The index covers the measured declaration lookup and the game still
needs the complete data for object loading and finalization. All worker modes substantially
reduced the content timer gap. Two persistent workers reached 137 ms warm with a 352 MiB peak,
compared with 125 ms and 366 MiB for four persistent workers. Optimizing serial copies alone showed
no repeatable content speedup in these rounds.

Image results varied across rounds. Two on-demand workers measured 310 / 255 ms with a 529 MiB
peak, compared with 392 / 314 ms and 520 MiB for optimized serial. Four persistent workers improved
the median first request to 255 ms with a 651 MiB peak. A cache hit paid for local IO and validation
and took 113 ms, following a 521 ms cold write. The raw image archive is roughly 27 times the size
of the PNG inputs, making the loopback prebuilt timing sensitive to deployment bandwidth. The image
benchmark also excludes texture creation, conversion to the renderer's format, and upload.

The run produced matching SHA-256 digests across all 120 timed samples and verified worker
fallback and IndexedDB repair for both workloads. Mobile browsers, constrained devices, and
production integration remain unmeasured here.
