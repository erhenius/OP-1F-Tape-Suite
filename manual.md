# Tape Suite

Eight tape tracks, fifteen clip labels per track, one arrangement per tape. The three views share the same audio on the reel.

## Open the suite

In Tape mode, hold Shift and push K1 (blue) for Studio Monkey, K2 (ochre) for Hacker Man, K3 (grey) for DJ Donkey, or K4 (red) for the configured tape view. Switching pages keeps the transport owner.

In Monkey, select a tape track normally and turn K4 to outline a section. Push K2 to choose one-shot or loop and push K1 to launch. A gold strip marks each sounding section. A single navy press starts or restarts the section immediately. Double-tap navy within about 130 ms to stop just that section. Push K4 to cycle short knob hints. Turn navy to scrub the common tape playhead. The suite admits up to eight stereo streams, including other players. Existing streams keep their place when a new launch or row arrives at capacity. Stock tape playback or recording blocks a launch. Double Stop within half a second ends standalone Monkey playback. When a standalone one-shot finishes, Monkey displays its endpoint.

Press Play to start the current view from stopped. Switching views keeps the current transport going. Press Stop before starting a different transport.

## Studio Monkey

![Recording and the bar ruler](Studio-Monkey.png)

Use T1–T4 for tracks 1–4. Hold Tape with T1–T4 for tracks 5–8. Add Shift to toggle mute. REC T1–T8 shows the recording target. A red trail follows the playhead during a take.

Push grey to cycle 16, 8, 4, 2 and 1 bars. Monkey starts at 16 and remembers your zoom across page changes. Number keys 1 and 2 set tape loop IN and OUT at the playhead. Key 3 toggles the loop. Green marks IN, orange marks OUT and a yellow line connects them.

Labels follow the tape from left to right. The first digit gives the track. The second runs from 0 to E. Label 1B plays the twelfth clip on track 1. Removing or inserting an earlier clip can change what 1B plays. Missing saved labels appear red and yield silence.

## Hacker Man

Turn blue to select a column and ochre to select a row. Turn grey to choose a clip, or turn below the first clip to clear the cell. Press Play to start from the selected row. END follows the last occupied row.

Turn ochre during playback to browse. Click blue to follow the selected track again. Each column shows its audible clip or two dashes for silence.

Hold Shift and turn grey to choose shortest remaining, repeat to longest, fixed length or M8 independent timing. Select M8 before Play. Hold Shift and turn the rightmost encoder to set the fixed length in four-beat bars.

To repeat a passage, move to its final row. Hold Shift and turn blue to choose the destination, then Shift and turn ochre to set extra passes. A count of 2 plays the passage three times. Turn the rightmost encoder without Shift to edit the row’s MEM choice. The arrangement saves M1/M2 choices. Audible tape-effect recall is pending in dev09.

## DJ Donkey

![Queued and playing clips](DJ-Donkey.png)

Turn blue to choose a track and ochre to choose a slot. Click blue to launch immediately, ochre for the next bar, or grey for the current clip’s end. Grey on a silent track waits for the next bar. Clicking the sounding Donkey clip schedules a stop with the same timing.

Click the rightmost encoder to launch the focused scene. While stopped, prepare clips and press Play to launch together. Amber marks a queued clip. Green fill shows each sounding clip’s progress and restarts on every pass.

During Hacker Man playback, Donkey can use a track the arrangement leaves free. A later assignment takes it over. The displaced Donkey clip stays silent until launched again.

## Saving and diagnostics

The Field saves the arrangement with its tape. The Donkey queue clears when a tape loads. IO counts failed reads and LATE counts missed 64-frame audio blocks, about 1.45 ms each. Both counters reset at the next Hacker Man or Donkey start.
