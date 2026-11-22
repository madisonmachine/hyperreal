# Phase 6 mixing and output routing

Development began 22 November 2026 on `phase6-mixing-output-routing`. Host interaction and listening acceptance for Phases 4 through 6 are deferred to the entry pass at the start of Phase 9.

## Output-bus contract

The processor advertises Main plus 16 individually named optional stereo buses, Pad 01 through Pad 16. Main is enabled by default; pad buses are disabled by default. A supported layout has no input buses, an enabled stereo Main bus, and each pad bus either disabled or stereo.

Each pad now has a stable `pad.NN.output.v1` host choice with Main as its default and any of the 16 pad buses as alternatives. The engine renders each voice to exactly one channel pair selected at the start of each processing block. An assigned enabled bus receives that pad without a Main copy. If the assigned bus is disabled, the pad falls back to Main; the UI reports that the requested output is inactive. Master gain and its meter read only Main. Pad assignment is available in the pad context menu and survives `HR11` project state. Loading `HR10` or earlier state resets assignments to Main. Copy, paste, swap and clear include or reset output assignment.

## Mixer signal path

For each triggered pad, source samples pass through the voice's trim, fades, tuning, amplitude envelope, filter and LFO processing. Voices of that pad are summed; the same smoothed pad gain and stereo pan factors are applied to every voice, which is mathematically equivalent to applying them after the sum. The pad then contributes to exactly one destination: Main or its assigned enabled stereo bus. All pads assigned to Main sum before the smoothed Main master gain and Main output meter. Separate buses bypass Main gain and meter. There is no master compressor in this phase.

Per-pad level and pan now use host parameters and a 10 ms block-continuous ramp applied equally to every voice of that pad. Pan uses equal-power cosine/sine gains, scaled so centre matches the prior unity level on both channels; hard left or right is about 3 dB louder on its remaining channel. The mixer tab has 16 strips and a master strip, with level, pan, mute, solo and output assignment. Its controls use the same host parameters as the pad context menu and grid toggles. Each pad meter sums its voices before measuring peak and stereo RMS. Scratch memory is allocated in `prepareToPlay`; no meter memory is allocated in the audio callback. Peak, RMS, 0.65-second peak hold and clip are published at about 25 Hz while the mixer tab is open. When a host supplies a block larger than its declared maximum, metering skips that block without affecting audio.

Output activation and the Phase 9 host verification procedure are described in [multi-output routing](multi-output-routing.md). The plugin does not universally create DAW mixer channels. Optional per-pad and master compressors are deferred: basic mixer and routing acceptance has not yet passed the two-host check, and dynamics are outside the required Phase 6 signal path.

## Checks and remaining work

The Release UI and VST3 builds and both native CTest suites pass. The processor regressions verify 17 named buses and disabled defaults, exclusive audio on an enabled assigned bus, Main fallback when that bus is disabled, output and pan recall, older-state migration and pad operations. Engine tests cover level convergence, continuous left-to-right pan movement and exact block peak/RMS for overlapping voices. Pluginval strictness 5 passes with editor and bus checks. Mixer visual inspection and two-DAW validation remain open. Host validation is scheduled for the Phase 9 entry pass by agreement; it is required before Phase 6 acceptance.
