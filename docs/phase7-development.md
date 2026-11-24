# Phase 7 portable kits and project recall

Development began 23 November 2026 on `phase7-portable-kits`. The Phase 4–6 hands-on host checks remain deferred to the gate before Phase 9.

## First slice: portable kit format

The native `PortableKit` service saves and loads a versioned `.hrkit` ZIP bundle. It contains `manifest.json` and one `media/pad-NN.hrsa` entry for each loaded pad. An `.hrsa` entry is the exact decoded source audio held by the engine, with its original sample name and source rate, before trim, fades, reverse or other playback processing. The manifest records every current host parameter by stable ID, each pad's slot, relative media path, SHA-256 content identifier and non-destructive edit. Kit schema version 1 is separate from the embedded host-state version 12. Project state continues to embed all sample audio by default, so it does not depend on the original import path.

Saving writes a ZIP to a temporary sibling file, flushes it and replaces the destination only after the archive is complete. Loading validates the archive before handing a reconstructed host state to the processor. It accepts only `manifest.json` and the expected `media/pad-NN.hrsa` paths, rejects duplicates, symbolic links and other paths, checks hashes and sample bounds, and limits decoded audio to 512 MB in total. A missing media entry is reported with its expected path and content identifier. Failed loads leave the active processor state untouched. Disk work stays outside `processBlock`.

The native regression exports an edited kit, deletes the original WAV, reloads it and checks that it is playable with the edit intact. It also checks that missing media and archive traversal fail without replacing the current sample. The JSON Schemas in `schemas` describe this manifest.

## Second slice: kit library and editor actions

The Kits dialog, opened from the header, now exposes Factory Kits and My Kits, name and modification-date sorting in both directions, Load Kit, Save Kit, Save As, Rename and Delete. Factory Kits are read-only. Save Kit overwrites only the active My Kit; Save As always creates a new My Kit, including when the active kit came from Factory Kits. My Kits live under the per-user application-data `HYPERREAL/My Kits` folder; packaged Factory Kits are read from the separate common application-data `HYPERREAL/Factory Kits` folder. The library uses stable safe file IDs independent of display names, so renaming a kit does not change its path. This keeps writable data outside the VST3 installation and lets a future installer preserve user kits.

The processor reports a transient modified flag using current host parameters and sample edit/content revisions. Loading a different kit requires explicit confirmation if the current sound has unsaved changes. Delete also requires confirmation and is restricted to My Kits. A successful DAW project restore clears the library selection and starts with a clean modified flag. Native regressions cover My Kits creation, listing and deletion, the factory write boundary, the dirty guard and host-state clean recall.

The production UI and Release VST3 build and both native CTest suites pass. The current per-user VST3 was installed on 24 November 2026 while Cubase was closed. Its binary SHA-256 matches the Release build (9658DB791379C8EA8233675F17C34DE24DDD8DFA9B7400638C3AD1F90519B846), and pluginval strictness 5 passes against the installed path. The previous bundle is backed up under build/host-backup/pre-relink-ui-fix-2026-11-24.vst3. Cubase interaction remains deferred to the Phase 9 entry pass.

## Third slice: external kit exchange and concurrent save guard

The Kits dialog now has Import Kit and Export Kit. Import opens a native .hrkit chooser, validates the entire untrusted bundle through PortableKit::load, and saves a fresh copy in My Kits without replacing the current sound. Export writes a selected Factory or My Kit to a chosen .hrkit destination, with validation and refusal to overwrite an existing file silently. Both external file operations run on a background task; their result returns to the editor thread. A cancelled chooser leaves kit state unchanged. A failed library load now reports the expected missing media path and SHA-256 identifier to the UI.

Save Kit records the loaded file's SHA-256 revision. A save from a stale instance is refused if another instance changed the file, preserving the newer copy. Save, rename and delete for the same My Kit use a named interprocess lock. The native processor regression exercises stale-save rejection. This guard covers active My Kit saves; conflict handling for import or explicit delete is still limited to their current validation and confirmation rules.

## Fourth slice: verified missing-media relink

When a library kit is missing a referenced sample entry, the Kits dialog shows the expected media path and offers Relink Sample. The user chooses the original WAV, AIFF or FLAC file, or a raw .hrsa record. The native service decodes audio with the same bounds and record format as the sample engine, then requires its SHA-256 content identifier to match the manifest. It builds and validates a repaired portable bundle before saving it as a new My Kit. The damaged source kit and active sound are untouched. A cancelled file chooser makes no change. The native regression covers successful relink from the original WAV and .hrsa, rejection of mismatched media, and successful recall of the repaired bundle.

This action repairs one missing media entry. A kit with multiple missing entries currently fails without writing a partial repair. Folder search, cancellation during decoding, and a distinct missing-sample pad state are still open.

## Remaining Phase 7 work

Add bounded folder search for missing media, cancellation during long recovery, and a useful recoverable missing-sample pad state. Move the remaining large kit library operations, especially Load, Save, Rename and library enumeration, off the editor thread where safe. Extend validation to full-kit parameter and routing equality, corrupted media, older kit migrations and large-state performance. The DAW restart, moved-media and second-profile checks belong to the agreed Phase 9 entry test pass. Phase 7 is in progress.
