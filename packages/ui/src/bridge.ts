import { getNativeFunction } from '@juce-framework/webview'

export type PadSnapshot = { index: number; midiNote: number; midiTriggerCount: number; midiVelocity?: number; midiActive?: boolean; status: 'empty'|'loading'|'ready'|'error'; sampleName: string; muted: boolean; solo: boolean; level: number; pan: number; output: number; outputActive: boolean; meterPeak: number; meterRms: number; meterHold: number; meterClip: boolean }
export type Snapshot = {
  schemaVersion: number
  selectedPad: number
  pads: PadSnapshot[]
  sampleName: string
  status: 'empty'|'loading'|'ready'|'error'
  message: string
  durationSeconds: number
  sampleRate: number
  sourceFrames: number
  sampleRevision: number
  trimStart: number
  trimEnd: number
  fadeInFrames: number
  fadeOutFrames: number
  reverse: boolean
  playbackFrame: number
  playbackSpeed: number
  masterGain: number
  masterPeakLeft: number
  masterPeakRight: number
  masterClipLeft: boolean
  masterClipRight: boolean
  kitId: string
  kitName: string
  kitArea: ''|'factory'|'user'
  kitDirty: boolean
  padLevel: number
  padOutput: number
  padPan: number
  padMode: number
  chokeGroup: number
  muted: boolean
  solo: boolean
  clipboardReady: boolean
  voiceLimit: number
  velocityCurve: number
  coarseTune: number
  fineTune: number
  ampAttack: number
  ampDecay: number
  ampSustain: number
  ampRelease: number
  filterMode: number
  filterCutoff: number
  filterResonance: number
  filterDepth: number
  filterAttack: number
  filterDecay: number
  filterSustain: number
  filterRelease: number
  lfoDestination: number
  lfoShape: number
  lfoRate: number
  lfoDepth: number
  lfoPhaseMode: number
}
export type Waveform = { schemaVersion: number; pad: number; level: number; sampleRevision: number; minimum: number[]; maximum: number[] }
export const defaultMixerGain = 0.398
const demo: Snapshot = {
  schemaVersion: 2, selectedPad: 0,
  pads: Array.from({ length: 16 }, (_, index) => ({
    index, midiNote: index + 36, midiTriggerCount: 0, midiVelocity: 0, status: 'empty', sampleName: '', muted: false, solo: false, level: defaultMixerGain, pan: 0, output: 0, outputActive: true, meterPeak: 0, meterRms: 0, meterHold: 0, meterClip: false
  })),
  sampleName: '', status: 'empty', message: 'Open the plugin to load a sample.',
  durationSeconds: 0, sampleRate: 0, sourceFrames: 0, sampleRevision: 0,
  trimStart: 0, trimEnd: 0, fadeInFrames: 0, fadeOutFrames: 0,
  reverse: false, playbackFrame: -1, playbackSpeed: 0, masterGain: defaultMixerGain,
  masterPeakLeft: 0, masterPeakRight: 0, masterClipLeft: false, masterClipRight: false,
  kitId: '', kitName: '', kitArea: '', kitDirty: false,
  padLevel: defaultMixerGain, padOutput: 0, padPan: 0, padMode: 0, chokeGroup: 0, muted: false, solo: false,
  clipboardReady: false, voiceLimit: 4, velocityCurve: 1, coarseTune: 0, fineTune: 0,
  ampAttack: 0, ampDecay: 0, ampSustain: 1, ampRelease: 0,
  filterMode: 0, filterCutoff: 20000, filterResonance: 0.707, filterDepth: 0,
  filterAttack: 0, filterDecay: 0, filterSustain: 1, filterRelease: 0,
  lfoDestination: 0, lfoShape: 0, lfoRate: 1, lfoDepth: 0, lfoPhaseMode: 0
}
const nativeAvailable = () => Boolean((window as Window & { __JUCE__?: unknown }).__JUCE__)
export type LicenceStatus = { state: 'active'|'unactivated'|'invalid'|'unavailable'; message: string; enforced: boolean; product?: string; installation?: string; issuedAt?: string }
export async function readLicenceStatus(): Promise<LicenceStatus> {
  return nativeAvailable() ? await getNativeFunction('getLicenceStatus')() as LicenceStatus
    : { state: 'unavailable', message: 'Licensing is available in the installed HYPERREAL plug-in.', enforced: false }
}
export async function activateLicence(serial: string): Promise<LicenceStatus> {
  return nativeAvailable() ? await getNativeFunction('activateLicence')({ schemaVersion: 1, serial }) as LicenceStatus
    : { state: 'unavailable', message: 'Open the installed plug-in to activate.', enforced: false }
}
export async function openLicencePortal(): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('openLicencePortal')()
}
export async function readSnapshot(): Promise<Snapshot> {
  return nativeAvailable() ? await getNativeFunction('getSnapshot')() as Snapshot : demo
}
export type KitEntry = { area: 'factory'|'user'; id: string; name: string; modified: number }
export type KitResult = { ok: boolean; error: string; id: string; missingPath?: string; expectedContentId?: string; missingPad?: number }
const unavailableKitResult: KitResult = { ok: false, error: 'Kit library is unavailable.', id: '' }
export async function listKitLibrary(): Promise<KitEntry[]> {
  return nativeAvailable() ? await getNativeFunction('listKitLibrary')() as KitEntry[] : []
}
export async function saveKitAs(name: string): Promise<KitResult> {
  return nativeAvailable() ? await getNativeFunction('saveKitAs')({ schemaVersion: 13, name }) as KitResult : unavailableKitResult
}
export async function saveCurrentKit(): Promise<KitResult> {
  return nativeAvailable() ? await getNativeFunction('saveCurrentKit')() as KitResult : unavailableKitResult
}
export async function loadLibraryKit(area: KitEntry['area'], id: string, confirmed = false): Promise<KitResult> {
  return nativeAvailable() ? await getNativeFunction('loadLibraryKit')({ schemaVersion: 13, area, id, confirmed }) as KitResult : unavailableKitResult
}
export async function renameLibraryKit(id: string, name: string): Promise<KitResult> {
  return nativeAvailable() ? await getNativeFunction('renameLibraryKit')({ schemaVersion: 13, id, name }) as KitResult : unavailableKitResult
}
export async function deleteLibraryKit(id: string, confirmed: boolean): Promise<KitResult> {
  return nativeAvailable() ? await getNativeFunction('deleteLibraryKit')({ schemaVersion: 13, id, confirmed }) as KitResult : unavailableKitResult
}
export async function importExternalKit(): Promise<KitResult | null> {
  return nativeAvailable() ? await getNativeFunction('importExternalKit')() as KitResult | null : unavailableKitResult
}
export async function exportLibraryKit(area: KitEntry['area'], id: string): Promise<KitResult | null> {
  return nativeAvailable() ? await getNativeFunction('exportLibraryKit')({ schemaVersion: 13, area, id }) as KitResult | null : unavailableKitResult
}
export async function relinkLibraryKit(area: KitEntry['area'], id: string): Promise<KitResult | null> {
  return nativeAvailable() ? await getNativeFunction('relinkLibraryKit')({ schemaVersion: 13, area, id }) as KitResult | null : unavailableKitResult
}
export async function searchLibraryKit(area: KitEntry['area'], id: string): Promise<KitResult | null> {
  return nativeAvailable() ? await getNativeFunction('searchLibraryKit')({ schemaVersion: 13, area, id }) as KitResult | null : unavailableKitResult
}
export async function cancelKitSearch(): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('cancelKitSearch')()
}
export async function setMixerMetering(enabled: boolean): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setMixerMetering')({ schemaVersion: 1, enabled })) : false
}
export async function readWaveform(pad: number, level: number): Promise<Waveform | null> {
  return nativeAvailable() ? await getNativeFunction('getWaveform')({ schemaVersion: 6, pad, level }) as Waveform | null : null
}
export async function setPadEdit(pad: number, sampleRevision: number, edit: { startFrame: number; endFrame: number; fadeInFrames: number; fadeOutFrames: number; reversed: boolean }): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setPadEdit')({ schemaVersion: 6, pad, sampleRevision, ...edit })) : false
}
export async function setCoarseTune(pad: number, value: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setCoarseTune')({ schemaVersion: 3, pad, value })) : false
}
export async function setFineTune(pad: number, value: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setFineTune')({ schemaVersion: 6, pad, value })) : false
}
export async function setPadAmplitude(pad: number, field: 'attack'|'decay'|'sustain'|'release', value: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setPadAmplitude')({ schemaVersion: 8, pad, field, value })) : false
}
export async function setPadFilter(pad: number, field: 'mode'|'cutoff'|'resonance'|'depth'|'attack'|'decay'|'sustain'|'release', value: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setPadFilter')({ schemaVersion: 9, pad, field, value })) : false
}
export async function setPadLfo(pad: number, field: 'destination'|'shape'|'rate'|'depth'|'phase', value: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setPadLfo')({ schemaVersion: 10, pad, field, value })) : false
}
export async function chooseSample(pad: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('chooseSample')({ schemaVersion: 2, pad })
}
export async function importDroppedFile(pad: number, file: File, onProgress: (percent: number) => void): Promise<void> {
  if (!nativeAvailable()) throw new Error('Native sample import is unavailable.')
  const token = Number(await getNativeFunction('beginDrop')({ schemaVersion: 5, pad, name: file.name, size: file.size }))
  if (!Number.isInteger(token) || token < 1) throw new Error('Choose a WAV, AIFF or FLAC file under 128 MB.')
  try {
    const chunkSize = 65536
    for (let offset = 0; offset < file.size; offset += chunkSize) {
      const bytes = new Uint8Array(await file.slice(offset, Math.min(offset + chunkSize, file.size)).arrayBuffer())
      let binary = ''
      for (const byte of bytes) binary += String.fromCharCode(byte)
      const accepted = await getNativeFunction('appendDrop')({ schemaVersion: 5, token, chunk: btoa(binary) })
      if (!accepted) throw new Error('The dropped file transfer was interrupted.')
      onProgress(Math.round(100 * Math.min(offset + bytes.length, file.size) / file.size))
    }
    const finished = await getNativeFunction('finishDrop')({ schemaVersion: 5, token })
    if (!finished) throw new Error('The dropped file transfer was incomplete.')
  } catch (error) {
    await getNativeFunction('cancelDrop')({ schemaVersion: 5, token }).catch(() => {})
    throw error
  }
}
export async function selectPad(pad: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('selectPad')({ schemaVersion: 2, pad })
}
export async function cancelLoad(pad: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('cancelLoad')({ schemaVersion: 2, pad })
}
export async function audition(pad: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('audition')({ schemaVersion: 2, pad })
}
export async function setMasterGain(value: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('setMasterGain')({ schemaVersion: 1, value })
}
export async function setPadMode(pad: number, value: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('setPadMode')({ schemaVersion: 3, pad, value })
}
export async function setChokeGroup(pad: number, value: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('setChokeGroup')({ schemaVersion: 3, pad, value })
}
export async function setPadMute(pad: number, value: boolean): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('setPadMute')({ schemaVersion: 3, pad, value: Number(value) })
}
export async function setPadSolo(pad: number, value: boolean): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('setPadSolo')({ schemaVersion: 3, pad, value: Number(value) })
}
export async function setVoiceLimit(pad: number, value: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('setVoiceLimit')({ schemaVersion: 3, pad, value })
}
export async function setVelocityCurve(pad: number, value: number): Promise<void> {
  if (nativeAvailable()) await getNativeFunction('setVelocityCurve')({ schemaVersion: 3, pad, value })
}
export async function setPadOutput(pad: number, value: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setPadOutput')({ schemaVersion: 11, pad, value })) : false
}
export async function setPadMixer(pad: number, field: 'level'|'pan', value: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('setPadMixer')({ schemaVersion: 12, pad, field, value })) : false
}
export async function copyPad(pad: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('copyPad')({ schemaVersion: 4, pad })) : false
}
export async function pastePad(pad: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('pastePad')({ schemaVersion: 4, pad, confirmed: true })) : false
}
export async function swapPads(pad: number, otherPad: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('swapPads')({ schemaVersion: 4, pad, otherPad, confirmed: true })) : false
}
export async function clearPad(pad: number): Promise<boolean> {
  return nativeAvailable() ? Boolean(await getNativeFunction('clearPad')({ schemaVersion: 4, pad, confirmed: true })) : false
}
