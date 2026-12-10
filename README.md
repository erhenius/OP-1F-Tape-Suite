# OP-1 Field Tape Suite · development build 9

**Source branch:** Monkey section launches and direct Shift+encoder shortcuts are documented in [the operator controls](manual.md). The bundled dev09 pack and hardware report below predate these source changes.

Tape Suite gives the OP-1 Field three views of one eight-track reel. Record and label clips in Studio Monkey, arrange them tracker style into a song in Hacker Man, or launch them live in DJ Donkey.

[Operator controls](manual.md) · [Installable pack](out/tape%20suite.pack)

![Studio Monkey recording on track 3](Studio-Monkey.png)

**Hardware status.** The project owner tested dev09 on the OP-1 Field and reported a pass on all counts. The verified configuration is listed below.


Dev09 adds manual tape zoom to Studio Monkey. Click grey to zoom in or Shift + click grey to zoom out. The header shows how many bars are visible.

Dev08 added playback progress inside DJ Donkey cells. Each sounding clip fills from left to right in green over its own length and starts over on each pass. A queued cell stays amber until it sounds. The display also follows clips assigned by Hacker Man while Donkey is open.

Dev07 added the native tape loop to Studio Monkey’s ruler. Number keys **1** and **2** set IN and OUT at the playhead. **3** toggles the loop. The Field handles playback, wraps, encoder adjustments and saving. The green IN and orange OUT markers bracket a yellow line. Holding Shift swaps the filled endpoint. With looping off, the line and OUT dim. During playback with the loop enabled but not yet engaged, only IN appears. Equal endpoints also show IN alone. A loop spanning several pages continues across the ruler and each dot appears only at its actual position.

Dev06 introduced Studio Monkey with full-height neon clip patterns, a bar and quarter-note ruler, and a live recording trail. It retains the eight independent Hacker Man cursors introduced in dev05.

## Install and first listen

Requires OP-1 Field OS 1.7.3, the N2 loader, open-field 0.36 (base 54), and 8 Tracks v14. In TE Builder, replace the previous Tape Suite with `out/tape suite.pack`. If 8 Tracks v14 is missing, install the upstream `companion/8 tracks.pack` first. The ZIP includes the exact companion binary used in the link check. These builds used open-field commit `3ced39e9435a6f980cce0c66501ca63826678a9f` and open-field-packs commit `a07e7c09dc8d69d03858c75ba84fbd75a208d018`. The upstream revision at `0ae35d9` also ships the identical base binary.

Start on a stopped tape with two recognizable clips on different tracks, at different timeline positions. Shift + click blue three times, allowing the pages to switch, to reach DJ Donkey. Blue chooses track, ochre chooses slot. Blue click queues each focused clip. Press Play. Both clips should play together from their individual starts. Green indicates the clip sounding and amber indicates a cue. Stop ends the suite transport. The bottom-right `IO` and `LATE` counters appear on a fault and reset at the next suite start.

## Controls

| View | Action |
| --- | --- |
| Tape | Shift + blue click opens Studio Monkey or cycles Studio Monkey → Hacker Man → DJ Donkey. Shift + red click returns to the ordinary tape screen. Changing views preserves the transport owner. |
| Studio Monkey | The eight-lane overview reads the reel and its playhead. While stock tape owns transport, the ordinary tape controls pass through. The header shows REC T1–T8 and the selected lane number has a cyan outline, including on muted tracks. During a take, RECORDING appears in red and a red trail runs from punch-in to the moving playhead on that lane. The eye strip follows tape direction and bobs during playback. |
| Hacker Man | Blue selects column, ochre selects row. Grey changes the clip or clears the cell. Red sets the memory column. Play starts at the arrow beside the ochre-selected row. The footer shows PLAY FROM followed by its hex row. Stop ends playback from any view. |
| Hacker Man playback | Green cells follow the audio. The live strip below each track shows its hexadecimal row and sounding clip, or `--` for silence. Muted tracks stay grey. The grid follows the selected column across pages. An arrow in a column header points toward its offscreen playhead. Turn ochre to browse, or click blue to resume following. |
| Hacker Man end | END in the header gives the final occupied row even when it is offscreen. A red line marks that row in the grid. A clip reference, M1/M2 value or counted loop makes a row occupied. Interior empty rows last one bar. Clearing the last entry moves END back. Play from beyond END stays stopped. |
| Hacker Man loops | Shift + blue turn sets the current row's loop target. Shift + ochre turn sets 0–15 extra passes. The footer shows the destination and count in hex. A loop ending on End finishes its repeats before stopping. A counted loop can return before the row where playback began. |
| Hacker Man timing | Shift + grey turn selects shortest remaining, repeat to longest, fixed length, or M8 independent timing. Select M8 before starting playback. Shift + red turn sets 1–64 four-beat bars for fixed length. A blank row lasts one bar. |
| DJ Donkey | Turn blue for the track and ochre for the slot. Click blue for immediate launch, ochre for the next bar, or grey for the end of the currently playing clip on that track. Grey on a silent track uses the next bar. Clicking the sounding clip schedules a stop with the same timing. Red launches the whole scene immediately. While stopped, the clicks prepare clips for the first downbeat when you press Play. |
| Hacker Man playing, Donkey visible | Donkey can play an empty arrangement track. A later Hacker Man assignment takes it over. When that assignment ends the displaced launch stays silent. |

Labels follow chronological clip order. 1B refers to the twelfth segment on track 1. Missing saved references appear red and yield silence. Track mute dims lanes and columns. One arrangement per tape persists via the base API with 128 rows, eight tracks and a memory column. Dev01–03 arrangements load with their clip references and compatible timing and loop settings. Dev04 derives END from the contents and ignores the earlier manual start/stop range. The Field flushes the arrangement on its ordinary tape-save schedule. Unrecognized or corrupt data opens read-only.

## Display and cue timing

In M8 timing, each participating track advances when its own clip finishes. An empty or unassigned cell lasts one bar. Counted loops run separately on each track. A track that reaches END falls silent while the others finish. Entirely empty columns follow the leading row and remain available for Donkey. The MEM cursor follows the active track that has advanced the most rows, including loop passes. Switching into or out of M8 timing takes effect on the next Play.

The audio callback publishes the display state of the packet it delivers. Each active cell and column readout shows the source heard at the end of that packet. A mute, failed read or empty lane gives `--`. A Donkey clip sounding on an available track shows its actual label. Moving the view to another track or browsing a different page preserves the live readouts for all eight tracks.

Hacker Man’s green lens reflection runs during arrangement playback and his hands type on navigation. DJ Donkey’s deck steps through six positions during suite playback, his pad hand moves on navigation and cue presses, and the carrot leaves flick between poses. The renderer reuses the settled image and copies only a changed pose region during performance.

Studio Monkey starts at four numbered bars. The available widths are 1, 2, 4, 8 and 16 bars at the Field’s current tempo. Each step shows the page containing the current playhead and the scale stays selected when you switch modes during the session. The small ticks divide each bar into four beats. Crossing a page boundary in either direction brings the adjacent page into view. The first 15 chronological clips on each track have a neon body, a subtle same-hue pattern and a two-character label where space permits. The pattern depends on the track and starting position. Switching views or reopening the tape produces the same pattern. Editing a boundary, changing tempo or mute, or crossing a page refreshes the affected display cache. The renderer reads clip positions only and does not sample audio.

During recording, the selected lane shows a red patterned trail with a bright tip at the playhead. The trail follows forward or reverse travel. A seek or turn-around starts a fresh stroke. On punch-out the display refreshes from the native clip list and the committed take adopts its lane colour. Muted lanes stay grey outside the live recording indicator.

Donkey measures bar boundaries from suite transport start and grey cues from the current clip’s own offset. A cue can revise already prepared packets. A press that reaches the display thread after its deadline takes effect at the first audio still available. Storage and display scheduling on the Field determine actual control latency.

## Audio implementation

The frame thread prepares 32-bit stereo from each live track. Tracks 1–4 use a valid native cache slot when available. Tracks 5–8 fill their private windows through the range reader installed by 8 Tracks, which resolves the extension map internally and checks cache capacity. If an extended track is awaiting writeback, the suite retries on a later pass. All ten imported symbols are supplied by the released base. A changed tape, invalidated slot, or short read invalidates the requested private window. Each track keeps two 2,048-frame windows so a short loop across a window boundary can reuse both sides. A failed window contributes silence while other tracks continue. No audio files are created or rewritten by playback.

The producer prepares 19 blocks of 64 stereo frames. At 44.1 kHz, the proposed 446 frames cover 10.1 ms. A nominal 60 Hz display callback is 735 frames apart, so a display-driven producer needs more than 446 frames between refills. This build rounds 735 + 446 up to the next whole block (1,216 frames or 27.6 ms). This is a target, not a measured storage deadline. A device cold read can exceed it. When a block misses its deadline the callback passes the underlying master through and advances time. A producer delayed by more than 128 missed blocks stops suite transport. A normal stop or native transport takeover bypasses prepared suite audio on the next callback.

The master-input stage adds the ready-made stereo packet with saturating Blackfin instructions. Native master processing follows. Independent clip playback respects track mutes. The native per-track level/pan, tape tricks and M1/M2 recall are pending for this signal path. Clip boundaries currently use the stored audio and wrap at the exact recorded frame. Matching the native loop crossfade remains pending. Complete silent browsing in non-owning Studio remains open. No firmware sites or shared packs are modified.

## Rebuild and verify

Use the pinned open-field tree with open-xy tooling and its Linux Blackfin GCC toolchain at `open-xy/local/toolchain/bin`. The development build used ADI 2014R1 RC2 GCC 4.3.5. Run from this directory:

```sh
python3 -I build.py --open-field ../open-field --eight "../open-field-packs/8 tracks.pack" --out "out/tape suite.pack"
python3 -I tests/run.py --open-field ../open-field
```

The build pins the shipping binary hashes, generates the card, validates the pack, checks required imports and compares the relocated N2 image with a fresh link at its load address. Tests exercise the actual page, reader and audio code with simulated device interfaces. They compare stereo sample values across eight unrelated tape positions, exact row and loop boundaries, saturating sums, foreground/background ownership, short reads, a producer interrupt, missed deadlines, and a two-frame loop straddling a cache boundary. Simulator cycle measurements cover the master callback only. The GUI, live storage calls, DMA/cache behaviour and the complete OS have not been timed on a Field.
