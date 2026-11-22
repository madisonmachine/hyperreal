# Phase 6 mixing and output routing

Development began 22 November 2026 on `phase6-mixing-output-routing`. Host interaction and listening acceptance for Phases 4 and 5 are deferred to the entry pass at the start of Phase 9.

## Output-bus contract

The processor now advertises Main plus 16 individually named optional stereo buses, Pad 01 through Pad 16. Main is enabled by default; pad buses are disabled by default. A supported layout has no input buses, an enabled stereo Main bus, and each pad bus either disabled or stereo. The existing engine still renders to Main; the auxiliary buses are currently silent. This slice establishes host bus negotiation, not pad routing.

## Signal-path decisions for the next slices

Each pad will have exactly one destination: Main or its selected enabled stereo pad bus. There will be no default double feed. If an assigned bus is unavailable, the pad will fall back to Main and the editor will show that the requested output is inactive. Master gain and the existing master meter will apply only to Main. Per-pad level and pan will be smoothed after voice summing, with a documented stereo pan law. Pad meter summaries will be published at a bounded UI rate. Output assignment will use stable host parameter IDs and be included in pad copy, paste, swap, clear, and project state.

## Checks and remaining work

The Release VST3 build and both native CTest suites pass. The processor test verifies 17 named buses and disabled defaults. Pluginval strictness 5 passes with editor checks and reports 17 stereo output layouts, including successful enable/disable bus tests. Actual pad routing, mixer controls, pad meters, project-state persistence, host setup guidance and two-DAW validation remain open. The host validation is scheduled for the Phase 9 entry pass by agreement; it is required before Phase 6 acceptance.
