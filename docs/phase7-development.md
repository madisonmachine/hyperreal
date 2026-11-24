# Phase 7 portable kits and project recall

Development began 23 November 2026 on `phase7-portable-kits`. The Phase 4–6 hands-on host checks remain deferred to the gate before Phase 9.

## First slice: portable kit format

The native `PortableKit` service saves and loads a versioned `.hrkit` ZIP bundle. It contains `manifest.json` and one `media/pad-NN.hrsa` entry for each loaded pad. An `.hrsa` entry is the exact decoded source audio held by the engine, with its original sample name and source rate, before trim, fades, reverse or other playback processing. The manifest records every current host parameter by stable ID, each pad's slot, relative media path, SHA-256 content identifier and non-destructive edit. Kit schema version 1 is separate from the embedded host-state version 12. Project state continues to embed all sample audio by default, so it does not depend on the original import path.

Saving writes a ZIP to a temporary sibling file, flushes it and replaces the destination only after the archive is complete. Loading validates the archive before handing a reconstructed host state to the processor. It accepts only `manifest.json` and the expected `media/pad-NN.hrsa` paths, rejects duplicates, symbolic links and other paths, checks hashes and sample bounds, and limits decoded audio to 512 MB in total. A missing media entry is reported with its expected path and content identifier. Failed loads leave the active processor state untouched. Disk work stays outside `processBlock`.

The native regression exports an edited kit, deletes the original WAV, reloads it and checks that it is playable with the edit intact. It also checks that missing media and archive traversal fail without replacing the current sample. The JSON Schemas in `schemas` describe this manifest.

## Second slice: kit library and editor actions

The Kits tab now exposes Factory Kits and My Kits, name and modification-date sorting in both directions, Load Kit, Save Kit, Save As, Rename and Delete. Factory Kits are read-only. Save Kit overwrites only the active My Kit; Save As always creates a new My Kit, including when the active kit came from Factory Kits. My Kits live under the per-user application-data `HYPERREAL/My Kits` folder; packaged Factory Kits are read from the separate common application-data `HYPERREAL/Factory Kits` folder. The library uses stable safe file IDs independent of display names, so renaming a kit does not change its path. This keeps writable data outside the VST3 installation and lets a future installer preserve user kits.

The processor reports a transient modified flag using current host parameters and sample edit/content revisions. Loading a different kit requires explicit confirmation if the current sound has unsaved changes. Delete also requires confirmation and is restricted to My Kits. A successful DAW project restore clears the library selection and starts with a clean modified flag. Native regressions cover My Kits creation, listing and deletion, the factory write boundary, the dirty guard and host-state clean recall.

The Release VST3 build, both native CTest suites, JSON parsing of the two kit schemas and pluginval strictness 5 pass. On 24 November 2026, the built plugin replaced the older per-user VST3 while Cubase was closed. The installed binary SHA-256 matches the Release build (`A92C8AC243BD5E663C86446CEE3638BE91BA9CA9EA0F0E34C5DE2A4418F299E9`), and pluginval strictness 5 passes against the installed path. The previous bundle is backed up under ignored `build/host-backup/pre-phase7-2026-11-24_01-18-11.vst3`. Cubase interaction remains deferred to the Phase 9 entry pass.

## Remaining Phase 7 work

Add external kit import/export UI and missing-file relink/search with cancellation and content verification. Harden concurrent edits to the same My Kit, and move large kit file work off the editor thread. Extend validation to full-kit parameter and routing equality, corrupted media, older kit migrations and large-state performance. The DAW restart, moved-media and second-profile checks belong to the agreed Phase 9 entry test pass. Phase 7 is in progress.
