# Phase 7 portable kits and project recall

Development began 23 November 2026 on `phase7-portable-kits`. The Phase 4–6 hands-on host checks remain deferred to the gate before Phase 9.

## First slice: portable kit format

The native `PortableKit` service saves and loads a versioned `.hrkit` ZIP bundle. It contains `manifest.json` and one `media/pad-NN.hrsa` entry for each loaded pad. An `.hrsa` entry is the exact decoded source audio held by the engine, with its original sample name and source rate, before trim, fades, reverse or other playback processing. The manifest records every current host parameter by stable ID, each pad's slot, relative media path, SHA-256 content identifier and non-destructive edit. Kit schema version 1 is separate from the embedded host-state version 12. Project state continues to embed all sample audio by default, so it does not depend on the original import path.

Saving writes a ZIP to a temporary sibling file, flushes it and replaces the destination only after the archive is complete. Loading validates the archive before handing a reconstructed host state to the processor. It accepts only `manifest.json` and the expected `media/pad-NN.hrsa` paths, rejects duplicates, symbolic links and other paths, checks hashes and sample bounds, and limits decoded audio to 512 MB in total. A missing media entry is reported with its expected path and content identifier. Failed loads leave the active processor state untouched. Disk work stays outside `processBlock`.

The current native regression exports an edited kit, deletes the original WAV, reloads it and checks that it is playable with the edit intact. It also checks that missing media and archive traversal fail without replacing the current sample. The JSON Schemas in `schemas` now describe this manifest. The `PortableKit` API is connected to the processor; editor actions and the library UI are next.

The Release VST3 build, both native CTest suites, JSON parsing of the two kit schemas and pluginval strictness 5 pass. The built plugin has not replaced the installed per-user VST3.

## Remaining Phase 7 work

Add visible Load and Save Kit actions, read-only Factory Kits and writable My Kits, Save As, rename/delete, sorting, dirty prompts, and per-user storage. Add missing-file relink/search and cancellation, with content verification. Extend validation to full-kit parameter and routing equality, corrupted media, older kit migrations and large-state performance. The DAW restart, moved-media and second-profile checks belong to the agreed Phase 9 entry test pass. Phase 7 is in progress.
