# Phase 7 portable kits and project recall

Development began 23 November 2026 on `phase7-portable-kits`. The Phase 4–6 hands-on host checks remain deferred to the gate before Phase 9.

## First slice: portable kit format

The native `PortableKit` service saves and loads a versioned `.hrkit` ZIP bundle. It contains `manifest.json` and one `media/pad-NN.hrsa` entry for each loaded pad. An `.hrsa` entry is the exact decoded source audio held by the engine, with its original sample name and source rate, before trim, fades, reverse or other playback processing. The manifest records every current host parameter by stable ID, each pad's slot, relative media path, SHA-256 content identifier and non-destructive edit. Kit schema version 1 is separate from the embedded host-state version 12. Project state continues to embed all sample audio by default, so it does not depend on the original import path.

Saving writes a ZIP to a temporary sibling file, flushes it and replaces the destination only after the archive is complete. Loading validates the archive before handing a reconstructed host state to the processor. It accepts only `manifest.json` and the expected `media/pad-NN.hrsa` paths, rejects duplicates, symbolic links and other paths, checks hashes and sample bounds, and limits decoded audio to 512 MB in total. A missing media entry is reported with its expected path and content identifier. Failed loads leave the active processor state untouched. Disk work stays outside `processBlock`.

The native regression exports an edited kit, deletes the original WAV, reloads it and checks that it is playable with the edit intact. It also checks that missing media and archive traversal fail without replacing the current sample. The JSON Schemas in `schemas` describe this manifest.

## Second slice: kit library and editor actions

The Kits dialog, opened from the header, now exposes Factory Kits and My Kits, name and modification-date sorting in both directions, Load Kit, Save Kit, Save As, Rename and Delete. Factory Kits are read-only. Save Kit overwrites only the active My Kit; Save As always creates a new My Kit, including when the active kit came from Factory Kits. My Kits live under the per-user application-data `HYPERREAL/My Kits` folder; packaged Factory Kits are read from the separate common application-data `HYPERREAL/Factory Kits` folder. The library uses stable safe file IDs independent of display names, so renaming a kit does not change its path. This keeps writable data outside the VST3 installation and lets a future installer preserve user kits.

The processor reports a transient modified flag using current host parameters and sample edit/content revisions. Loading a different kit requires explicit confirmation if the current sound has unsaved changes. Delete also requires confirmation and is restricted to My Kits. A successful DAW project restore clears the library selection and starts with a clean modified flag. Native regressions cover My Kits creation, listing and deletion, the factory write boundary, the dirty guard and host-state clean recall.

The production UI and Release VST3 build and both native CTest suites pass. The current per-user VST3 was installed on 24 November 2026 while Cubase was closed. Its binary SHA-256 matches the Release build (B4738444D20D19D4F44A34D28D70215BE8FEA5283CC0CAE543E0C606D216CC0B), and pluginval strictness 5 passes against the installed path. The previous bundle is backed up under build/host-backup/pre-folder-search-2026-11-24_03-08-05.vst3. Cubase interaction remains deferred to the Phase 9 entry pass.

## Third slice: external kit exchange and concurrent save guard

The Kits dialog now has Import Kit and Export Kit. Import opens a native .hrkit chooser, validates the entire untrusted bundle through PortableKit::load, and saves a fresh copy in My Kits without replacing the current sound. Export writes a selected Factory or My Kit to a chosen .hrkit destination, with validation and refusal to overwrite an existing file silently. Both external file operations run on a background task; their result returns to the editor thread. A cancelled chooser leaves kit state unchanged. A failed library load now reports the expected missing media path and SHA-256 identifier to the UI.

Save Kit records the loaded file's SHA-256 revision. A save from a stale instance is refused if another instance changed the file, preserving the newer copy. Save, rename and delete for the same My Kit use a named interprocess lock. The native processor regression exercises stale-save rejection. This guard covers active My Kit saves; conflict handling for import or explicit delete is still limited to their current validation and confirmation rules.

## Fourth slice: verified missing-media relink

When a library kit is missing a referenced sample entry, the Kits dialog shows the expected media path and offers Relink Sample. The user chooses the original WAV, AIFF or FLAC file, or a raw .hrsa record. The native service decodes audio with the same bounds and record format as the sample engine, then requires its SHA-256 content identifier to match the manifest. It builds and validates a repaired portable bundle before saving it as a new My Kit. The damaged source kit and active sound are untouched. A cancelled file chooser makes no change. The native regression covers successful relink from the original WAV and .hrsa, rejection of mismatched media, and successful recall of the repaired bundle.

The single-file Relink Sample action repairs one missing entry. Folder search can now recover several missing entries in one transaction.

## Fifth slice: bounded folder search and cancellation

Search Folder scans the selected directory and nested directories without following symbolic links. It accepts WAV, AIFF, FLAC and .hrsa candidates, with limits of 64 directories, 1024 visited entries, 256 candidate files and 512 MB of candidate file bytes. Each candidate must match the expected SHA-256 content identifier. Recovery builds temporary kit bundles one at a time; only after every missing entry is filled and the whole bundle validates does it atomically commit a new My Kit. The source kit and active sound remain untouched. Cancel Search signals the worker; it checks between directory entries, between candidates, during audio decoding and before committing the repaired kit. Some individual ZIP reads are not interruptible.

The native regression covers a kit with two missing media entries found in a nested folder, a folder with only mismatched media, and pre-cancelled recovery. The installed VST3 passed pluginval strictness 5. A distinct missing-sample pad state is still open; a failed kit load currently preserves the active sound and shows the recoverable error in Kits.

## Sixth slice: background kit library operations

The Kits bridge now runs library enumeration, Save, Save As, Rename and Delete on a background task. Load reads and validates the kit on that task, then applies the prepared host state on the editor thread. A state generation and content signature guard stops a load prepared against an older current sound from replacing changes made while the disk read was in progress. The source kit's revision is also checked around the read. The existing busy guard serializes these actions with import, export and recovery.

The portable-kit regression now checks every host parameter, including output routing and pan, plus exact embedded sample-state data after exporting, deleting the source WAV and loading the kit. Numeric parameter comparison allows the small precision difference introduced by the JSON manifest. The Release VST3 build, both native CTest suites and pluginval strictness 5 passed. The per-user VST3 installed on 24 November 2026 matches the Release build by SHA-256 (661F135BDAE8600D6D8F509D313D78704A54DE7C9D263CE0C94F730BDDA49338); the previous bundle is backed up under build/host-backup/pre-async-kit-2026-11-24_03-22-04.vst3. Pluginval also passed against the installed bundle.

## Seventh slice: missing-pad recovery and damaged kit safety

When Load Kit finds a referenced sample missing from the bundle, the native result identifies its zero-based pad slot along with the relative media path and expected SHA-256 identifier. The Kits dialog shows that slot as a distinct missing-sample pad tile, with the file details, relink and folder-search actions, and an explicit reminder that the active sound is unchanged. A repair still creates a new My Kit, leaving the damaged source intact. If several samples are missing, loading reports the first; Search Folder can repair several in one transaction.

The native regression checks the missing-pad number, rejects media whose bytes do not match the manifest content identifier, and refuses a future kit schema without changing the active sample. Existing native fixtures cover migration of older supported host-state envelopes. Portable kits begin at schema 1, so there is no earlier portable-kit schema to migrate. The production UI and Release VST3 built, both CTest suites passed, and pluginval strictness 5 passed against the build and installed bundle. The installed per-user VST3 binary matches the Release build by SHA-256 (F691CCBAEB0462F5FE3F7F7EC45681B08929B93EC34047D4C750CB7FE3F18D9B); the prior bundle is backed up under build/host-backup/pre-missing-pad-2026-11-24_03-30-27.vst3.

## Eighth slice: dense host-state measurement

A reproducible native fixture loads a ten-second, 44.1 kHz mono WAV into pad 1, copies it to the other 15 pads, serializes the full host state, restores it in a new processor and verifies that all 16 pads are ready. On this Windows NT 10.0.26300.0 machine with an AMD Ryzen 7 3700X and 16 GB RAM, the Release fixture produced 28,259,548 bytes; serialization took 119 ms and restore took 76 ms in one run. These are local reference timings, not DAW latency guarantees or release budgets. The fixture runs with the native state suite and does not depend on user sample paths.

## Remaining Phase 7 work

The DAW restart, moved-original-media, second-profile kit, and host acceptance checks remain in the agreed pass before Phase 9. Phase 7 implementation and native validation are complete as far as this environment allows; DAW portability acceptance is pending.
