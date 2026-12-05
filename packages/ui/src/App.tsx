import { useEffect, useRef, useState, type CSSProperties } from 'react'
import { audition, cancelLoad, chooseSample, clearPad, copyPad, defaultMixerGain, importDroppedFile, pastePad, readLicenceStatus, readSnapshot, selectPad, setChokeGroup, setMasterGain, setMixerMetering, setPadMode, setPadMute, setPadOutput, setPadSolo, setVelocityCurve, setVoiceLimit, swapPads, type LicenceStatus, type Snapshot } from './bridge'
import WaveformEditor from './WaveformEditor'
import AmplitudeEditor from './AmplitudeEditor'
import FilterEditor from './FilterEditor'
import LfoEditor from './LfoEditor'
import MixerEditor from './MixerEditor'
import PadContextMixer from './PadContextMixer'
import KitsEditor from './KitsEditor'
import HelpEditor from './HelpEditor'
import SettingsEditor from './SettingsEditor'
import { faderToGain, formatGainDb, gainToFader } from './GainScale'
import WheelRange from './WheelRange'
import MasterMeter from './MasterMeter'
import LcdText from './LcdText'

const sameSnapshot = (left: Snapshot, right: Snapshot) => {
  if (Object.keys(left).length !== Object.keys(right).length
      || left.pads.length !== right.pads.length) return false
  for (const key of Object.keys(right) as (keyof Snapshot)[])
    if (key !== 'pads' && !Object.is(left[key], right[key])) return false
  for (let index = 0; index < right.pads.length; ++index) {
    const before = left.pads[index], after = right.pads[index]
    if (Object.keys(before).length !== Object.keys(after).length) return false
    for (const key of Object.keys(after) as (keyof typeof after)[])
      if (!Object.is(before[key], after[key])) return false
  }
  return true
}
const meterValue = (value: number) => value < 0.0005 ? 0 : Math.round(value * 1000) / 1000

const initial: Snapshot = {
  schemaVersion: 2, selectedPad: 0,
  pads: Array.from({ length: 16 }, (_, index) => ({
    index, midiNote: index + 36, midiTriggerCount: 0, midiVelocity: 0, status: 'empty', sampleName: '', muted: false, solo: false, level: defaultMixerGain, pan: 0, output: 0, outputActive: true, meterPeak: 0, meterRms: 0, meterHold: 0, meterClip: false
  })),
  sampleName: '', status: 'empty', message: '', durationSeconds: 0,
  sampleRate: 0, sourceFrames: 0, sampleRevision: 0,
  trimStart: 0, trimEnd: 0, fadeInFrames: 0, fadeOutFrames: 0,
  reverse: false, playbackFrame: -1, playbackSpeed: 0,
  masterGain: defaultMixerGain, masterPeakLeft: 0, masterPeakRight: 0, masterClipLeft: false, masterClipRight: false,
  kitId: '', kitName: '', kitArea: '', kitDirty: false,
  padLevel: defaultMixerGain, padOutput: 0, padPan: 0, padMode: 0, chokeGroup: 0,
  muted: false, solo: false, clipboardReady: false,
  voiceLimit: 4, velocityCurve: 1, coarseTune: 0, fineTune: 0,
  ampAttack: 0, ampDecay: 0, ampSustain: 1, ampRelease: 0,
  filterMode: 0, filterCutoff: 20000, filterResonance: 0.707, filterDepth: 0,
  filterAttack: 0, filterDecay: 0, filterSustain: 1, filterRelease: 0,
  lfoDestination: 0, lfoShape: 0, lfoRate: 1, lfoDepth: 0, lfoPhaseMode: 0
}

export default function App() {
  const [snapshot, setSnapshot] = useState<Snapshot>(initial)
  const [swapTarget, setSwapTarget] = useState(1)
  const [focusedPad, setFocusedPad] = useState(0)
  const [pending, setPending] = useState<{ kind: 'paste'|'swap'|'clear'; pad: number; otherPad?: number } | null>(null)
  const [context, setContext] = useState<{ pad: number; x: number; y: number } | null>(null)
  const contextFirst = useRef<HTMLButtonElement>(null)
  useEffect(() => { if (context) contextFirst.current?.focus() }, [context])
  const [dropProgress, setDropProgress] = useState<{ pad: number; percent: number } | null>(null)
  const [activeTab, setActiveTab] = useState<'waveform'|'amp'|'filter'|'lfo'>('waveform')
  const [editorVisible, setEditorVisible] = useState(() => !document.hidden)
  useEffect(() => {
    const update = () => setEditorVisible(!document.hidden)
    document.addEventListener('visibilitychange', update)
    return () => document.removeEventListener('visibilitychange', update)
  }, [])
  const [kitsOpen, setKitsOpen] = useState(false)
  const [mixerOpen, setMixerOpen] = useState(false)
  const [helpOpen, setHelpOpen] = useState(false)
  const [settingsOpen, setSettingsOpen] = useState(false)
  const [licenceStatus, setLicenceStatus] = useState<LicenceStatus | null>(null)
  const licenceLocked = licenceStatus === null || (licenceStatus.enforced && licenceStatus.state !== 'active')
  const displayedLicenceStatus: LicenceStatus = licenceStatus ?? {
    state: 'unavailable', message: 'Checking the local licence…', enforced: true
  }
  useEffect(() => {
    let alive = true
    void readLicenceStatus().then(status => { if (alive) setLicenceStatus(status) })
      .catch(() => { if (alive) setLicenceStatus({ state: 'unavailable', message: 'The local licence could not be read.', enforced: true }) })
    return () => { alive = false }
  }, [])
  useEffect(() => {
    if (licenceStatus?.enforced && licenceStatus.state !== 'active') {
      setKitsOpen(false); setMixerOpen(false); setHelpOpen(false); setContext(null); setSettingsOpen(true)
    }
  }, [licenceStatus])
  const [lightweight, setLightweight] = useState(() => {
    try { return window.localStorage.getItem('hyperreal.lightweight') === '1' }
    catch { return false }
  })
  useEffect(() => {
    try { window.localStorage.setItem('hyperreal.lightweight', lightweight ? '1' : '0') }
    catch { /* Storage may be disabled in a host WebView. */ }
  }, [lightweight])
  const kitsTrigger = useRef<HTMLButtonElement>(null)
  const kitsClose = useRef<HTMLButtonElement>(null)
  const mixerTrigger = useRef<HTMLButtonElement>(null)
  const mixerClose = useRef<HTMLButtonElement>(null)
  const helpTrigger = useRef<HTMLButtonElement>(null)
  const helpClose = useRef<HTMLButtonElement>(null)
  const settingsTrigger = useRef<HTMLButtonElement>(null)
  const settingsClose = useRef<HTMLButtonElement>(null)
  const settingsDialog = useRef<HTMLElement>(null)
  const closeKits = () => { setKitsOpen(false); window.requestAnimationFrame(() => kitsTrigger.current?.focus()) }
  const closeMixer = () => { setMixerOpen(false); window.requestAnimationFrame(() => mixerTrigger.current?.focus()) }
  const closeHelp = () => { setHelpOpen(false); window.requestAnimationFrame(() => helpTrigger.current?.focus()) }
  const closeSettings = () => { if (licenceLocked) return; setSettingsOpen(false); window.requestAnimationFrame(() => settingsTrigger.current?.focus()) }
  useEffect(() => { if (kitsOpen) kitsClose.current?.focus() }, [kitsOpen])
  useEffect(() => { if (mixerOpen) mixerClose.current?.focus() }, [mixerOpen])
  useEffect(() => { if (helpOpen) helpClose.current?.focus() }, [helpOpen])
  useEffect(() => { if (settingsOpen || licenceLocked) {
    if (licenceLocked) settingsDialog.current?.querySelector<HTMLInputElement>('input')?.focus()
    else settingsClose.current?.focus()
  } }, [settingsOpen, licenceLocked])
  useEffect(() => {
    void setMixerMetering(editorVisible && mixerOpen)
    return () => { void setMixerMetering(false) }
  }, [mixerOpen, editorVisible])
  const [auditionFlash, setAuditionFlash] = useState<number | null>(null)
  const auditionTimer = useRef<number | undefined>(undefined)
  const [operationError, setOperationError] = useState('')
  useEffect(() => {
    if (!editorVisible) return
    let alive = true
    let inFlight = false
    let lastMidiCounts: number[] | null = null
    const midiFlashUntil = Array<number>(16).fill(0)
    const refresh = async () => {
      if (inFlight) return
      inFlight = true
      try {
        const next = await readSnapshot()
        if (alive) {
          const now = Date.now()
          const counts = next.pads.map(pad => pad.midiTriggerCount)
          if (lastMidiCounts)
            counts.forEach((count, index) => {
              if (count !== lastMidiCounts?.[index]) midiFlashUntil[index] = now + 350
            })
          lastMidiCounts = counts
          const updated = { ...next,
            masterPeakLeft: meterValue(next.masterPeakLeft),
            masterPeakRight: meterValue(next.masterPeakRight),
            pads: next.pads.map((pad, index) => ({
              ...pad,
              midiActive: now < midiFlashUntil[index],
              meterPeak: meterValue(pad.meterPeak),
              meterRms: meterValue(pad.meterRms),
              meterHold: meterValue(pad.meterHold)
          })) }
          setSnapshot(current => sameSnapshot(current, updated) ? current : updated)
        }
      } catch {
        if (alive) setSnapshot(current => ({
          ...current, status: 'error', message: 'Native state unavailable.'
        }))
      } finally { inFlight = false }
    }
    void refresh()
    const interval = lightweight
      ? mixerOpen ? 100 : activeTab === 'waveform' ? 120 : 350
      : mixerOpen ? 40 : activeTab === 'waveform' ? 50 : 250
    const timer = window.setInterval(() => void refresh(), interval)
    return () => { alive = false; window.clearInterval(timer); window.clearTimeout(auditionTimer.current) }
  }, [activeTab, mixerOpen, lightweight, editorVisible])

  const selected = snapshot.selectedPad
  const selectedLabel = String(selected + 1).padStart(2, '0')
  const handleDroppedFile = (pad: number, file: File | undefined) => {
    if (!file || licenceLocked) return
    setContext(null)
    setOperationError('')
    setDropProgress({ pad, percent: 0 })
    void importDroppedFile(pad, file, percent => setDropProgress({ pad, percent }))
      .catch(error => setOperationError(error instanceof Error ? error.message : 'SAMPLE DROP FAILED'))
      .finally(() => setDropProgress(null))
  }
  const confirmOperation = async () => {
    if (!pending) return
    const success = pending.kind === 'paste' ? await pastePad(pending.pad)
      : pending.kind === 'swap' ? await swapPads(pending.pad, pending.otherPad ?? pending.pad)
      : await clearPad(pending.pad)
    setOperationError(success ? '' : 'PAD OPERATION FAILED. CHECK THE SAMPLE MEMORY LIMIT.')
    setPending(null)
    setContext(null)
  }
  const togglePadFlag = (pad: number, flag: 'muted'|'solo') => {
    const value = !snapshot.pads[pad][flag]
    setSnapshot(current => ({
      ...current,
      pads: current.pads.map(item => item.index === pad ? { ...item, [flag]: value } : item),
      ...(current.selectedPad === pad ? { [flag]: value } : {})
    }))
    void (flag === 'muted' ? setPadMute(pad, value) : setPadSolo(pad, value))
  }
  const changeOutput = (pad: number, value: number) => {
    setSnapshot(current => ({ ...current,
      pads: current.pads.map(item => item.index === pad ? { ...item, output: value } : item),
      ...(current.selectedPad === pad ? { padOutput: value } : {})
    }))
    void setPadOutput(pad, value).then(success => {
      if (!success) setOperationError('OUTPUT ASSIGNMENT FAILED')
    }).catch(() => setOperationError('OUTPUT ASSIGNMENT FAILED'))
  }
  return <main className={'chassis'+(lightweight ? ' is-lightweight' : '')}
    onDragOver={event => { if (event.dataTransfer.types.includes('Files')) event.preventDefault() }}
    onDrop={event => { event.preventDefault(); if (!licenceLocked) handleDroppedFile(selected, event.dataTransfer.files[0]) }}>
    <header inert={licenceLocked}><strong>HYPERREAL</strong><div className="header-actions"><button ref={helpTrigger} type="button"
      className="help-open" aria-label="Open Help" aria-haspopup="dialog" aria-expanded={helpOpen}
      onClick={() => { setContext(null); setKitsOpen(false); setMixerOpen(false); setSettingsOpen(false); setHelpOpen(true) }}>?</button><button ref={mixerTrigger} type="button"
      className="mixer-open" aria-haspopup="dialog" aria-expanded={mixerOpen}
      onClick={() => { setContext(null); setKitsOpen(false); setHelpOpen(false); setSettingsOpen(false); setMixerOpen(true) }}>MIXER</button><button ref={kitsTrigger} type="button"
      className="kits-open" aria-haspopup="dialog" aria-expanded={kitsOpen}
      onClick={() => { setContext(null); setMixerOpen(false); setHelpOpen(false); setSettingsOpen(false); setKitsOpen(true) }}>KITS</button><button ref={settingsTrigger} type="button"
      className="settings-open" aria-label="Open Settings" aria-haspopup="dialog" aria-expanded={settingsOpen}
      onClick={() => { setContext(null); setMixerOpen(false); setKitsOpen(false); setHelpOpen(false); setSettingsOpen(true) }}><svg aria-hidden="true" viewBox="0 0 24 24"><path d="M10 2h4l.5 2.2 1.8.8 1.9-1.2 2.8 2.8-1.2 1.9.8 1.8L23 10v4l-2.2.5-.8 1.8 1.2 1.9-2.8 2.8-1.9-1.2-1.8.8L14 23h-4l-.5-2.2-1.8-.8-1.9 1.2L3 18.4l1.2-1.9-.8-1.8L1 14v-4l2.2-.5.8-1.8L2.8 5.8 5.6 3l1.9 1.2 1.8-.8L10 2Zm2 7a3 3 0 1 0 0 6 3 3 0 0 0 0-6Z"/></svg></button></div></header>
    <section className="display" inert={licenceLocked}>
      <div className="display-row"><span><LcdText text={`PAD ${selectedLabel} / MIDI ${selected + 36}`} /></span><span><LcdText text={snapshot.status.toUpperCase()} /></span></div>
      <h1 title={snapshot.sampleName || undefined}><LcdText text={snapshot.sampleName || 'NO SAMPLE LOADED'} /></h1>
      {(snapshot.status === 'error' || snapshot.status === 'loading') && snapshot.message &&
        <p className="display-notice" role="status">{snapshot.message}</p>}
      {snapshot.status === 'loading' && <button className="cancel-load" onClick={() => void cancelLoad(selected)}>CANCEL LOAD</button>}
      <div className="display-tabs" role="tablist" aria-label="Selected pad editing">
        {([['waveform', 'WAVEFORM'], ['amp', 'AMP ENVELOPE'], ['filter', 'FILTER'], ['lfo', 'LFO']] as const)
          .map(([tab, label]) => <button key={tab} id={`tab-${tab}`} role="tab"
            aria-selected={activeTab === tab} aria-controls="editing-panel"
            tabIndex={activeTab === tab ? 0 : -1}
            onClick={() => setActiveTab(tab)}
            onKeyDown={event => {
              if (event.key !== 'ArrowLeft' && event.key !== 'ArrowRight') return
              event.preventDefault()
              const order = ['waveform', 'amp', 'filter', 'lfo'] as const
              const next = order[(order.indexOf(activeTab) + (event.key === 'ArrowRight' ? 1 : 3)) % 4]
              setActiveTab(next)
              document.getElementById(`tab-${next}`)?.focus()
            }}>{label}</button>)}
      </div>
      <div className="display-tab-panel" id="editing-panel" role="tabpanel"
        aria-labelledby={`tab-${activeTab}`}>
        {activeTab === 'waveform' && <WaveformEditor key={selected} snapshot={snapshot} visible={editorVisible} />}
        {activeTab === 'amp' && <AmplitudeEditor key={selected} snapshot={snapshot} />}
        {activeTab === 'filter' && <FilterEditor key={selected} snapshot={snapshot} />}
        {activeTab === 'lfo' && <LfoEditor key={selected} snapshot={snapshot} />}
      </div>
    </section>
    <section className="pad-settings" inert={licenceLocked} aria-label={'Pad '+selectedLabel+' playback settings'}>
      <label><LcdText text="MODE" /><select value={snapshot.padMode} onChange={event => { const value = Number(event.target.value); setSnapshot(current => ({ ...current, padMode:value })); void setPadMode(selected, value) }}><option value={0}>ONE-SHOT</option><option value={1}>GATE</option></select></label>
      <label><LcdText text="CHOKE GROUP" /><select value={snapshot.chokeGroup} onChange={event => { const value = Number(event.target.value); setSnapshot(current => ({ ...current, chokeGroup:value })); void setChokeGroup(selected, value) }}>{[0,1,2,3,4].map(group => <option key={group} value={group}>{group === 0 ? 'OFF' : group}</option>)}</select></label>
      <label><LcdText text="VOICES" /><select value={snapshot.voiceLimit} onChange={event => { const value = Number(event.target.value); setSnapshot(current => ({ ...current, voiceLimit:value })); void setVoiceLimit(selected, value) }}>{[1,2,3,4].map(count => <option key={count} value={count}>{count}</option>)}</select></label>
      <label><LcdText text="VELOCITY" /><select value={snapshot.velocityCurve} onChange={event => { const value = Number(event.target.value); setSnapshot(current => ({ ...current, velocityCurve:value })); void setVelocityCurve(selected, value) }}><option value={0}>SOFT</option><option value={1}>LINEAR</option><option value={2}>HARD</option></select></label>
      <span><LcdText text={`PAD LEVEL ${Math.round(snapshot.padLevel * 100)}%`} /></span>
      <span><LcdText text={`OUTPUT ${snapshot.padOutput === 0 ? 'MAIN' : `PAD ${String(snapshot.padOutput).padStart(2, '0')}`}${!snapshot.pads[selected]?.outputActive ? ' (INACTIVE → MAIN)' : ''}`} /></span>
    </section>
    {operationError && <p className="operation-error" role="alert">{operationError}</p>}
    <div className="performance-surface" inert={licenceLocked}><section className="pads" aria-label="Sixteen drum pads. Use arrow keys to move between pads, Enter to select or audition, and Shift F10 for options.">{snapshot.pads.map((pad) =>
      <div key={pad.midiNote} className="pad-cell"
        onDragOver={event => { if (event.dataTransfer.types.includes('Files')) { event.preventDefault(); event.dataTransfer.dropEffect = 'copy' } }}
        onDrop={event => { event.preventDefault(); event.stopPropagation(); handleDroppedFile(pad.index, event.dataTransfer.files[0]) }}>
      <button
        data-pad-index={pad.index}
        tabIndex={focusedPad === pad.index ? 0 : -1}
        onFocus={() => setFocusedPad(pad.index)}
        className={'pad '+pad.status+' '+(pad.index === selected ? 'selected ' : '')+(pad.status === 'ready' ? 'loaded ' : '')+(pad.muted ? 'muted ' : '')+(pad.solo ? 'solo ' : '')+(pad.output > 0 ? 'routed ' : '')+(pad.midiActive ? 'midi-trigger ' : '')+(auditionFlash === pad.index ? 'audition-trigger' : '')}
        style={{ '--strike-strength': Math.max(0, Math.min(1, pad.midiVelocity ?? 1)) } as CSSProperties}
        onClick={() => { setContext(null); setPending(null); setOperationError(''); void selectPad(pad.index); if (pad.status === 'ready') { void audition(pad.index); setAuditionFlash(pad.index); window.clearTimeout(auditionTimer.current); auditionTimer.current = window.setTimeout(() => setAuditionFlash(null), 180) } }}
        onContextMenu={event => { event.preventDefault(); setPending(null); const bounds = event.currentTarget.getBoundingClientRect(); setContext({ pad: pad.index, x: event.clientX || bounds.left + 20, y: event.clientY || bounds.top + 20 }); void selectPad(pad.index) }}
        onKeyDown={event => {
          if ((event.shiftKey && event.key === 'F10') || event.key === 'ContextMenu') {
            event.preventDefault()
            const bounds = event.currentTarget.getBoundingClientRect()
            setPending(null)
            setContext({ pad: pad.index, x: bounds.left + 20, y: bounds.top + 20 })
            void selectPad(pad.index)
            return
          }
          const row = Math.floor(pad.index / 4), column = pad.index % 4
          const next = event.key === 'ArrowLeft' ? row * 4 + (column + 3) % 4
            : event.key === 'ArrowRight' ? row * 4 + (column + 1) % 4
            : event.key === 'ArrowUp' ? ((row + 3) % 4) * 4 + column
            : event.key === 'ArrowDown' ? ((row + 1) % 4) * 4 + column
            : event.key === 'Home' ? event.ctrlKey ? 0 : row * 4
            : event.key === 'End' ? event.ctrlKey ? 15 : row * 4 + 3 : -1
          if (next >= 0) {
            event.preventDefault()
            document.querySelector<HTMLButtonElement>(`[data-pad-index="${next}"]`)?.focus()
          }
        }}
        aria-keyshortcuts="Shift+F10"
        aria-label={'Pad '+(pad.index+1)+', MIDI note '+pad.midiNote+', '+pad.status+(pad.sampleName ? ', sample '+pad.sampleName : '')+(pad.muted ? ', muted' : '')+(pad.solo ? ', solo' : '')+(pad.output > 0 ? ', output pad '+pad.output+(pad.outputActive ? '' : ' inactive') : ', main output')+(pad.status === 'ready' ? '; Enter to audition' : '; Enter to select')+', Shift F10 for options'}
        aria-pressed={pad.index === selected}>
        <span>{String(pad.index+1).padStart(2,'0')} · {dropProgress?.pad === pad.index ? 'IMPORT '+dropProgress.percent+'%' : pad.midiActive ? 'MIDI' : auditionFlash === pad.index ? 'AUDITION' : pad.status.toUpperCase()}</span>
        <b title={pad.sampleName || undefined}>{pad.sampleName || 'UNASSIGNED'}</b>
        <span className="pad-foot"><span>MIDI {pad.midiNote}</span>{pad.output > 0 && <span className={'pad-route'+(!pad.outputActive ? ' is-inactive' : '')}>OUT {String(pad.output).padStart(2, '0')}{!pad.outputActive && ' OFF'}</span>}</span>
      </button>
      <span className="pad-toggles">
        <button type="button" className={'pad-toggle mute'+(pad.muted ? ' is-on' : '')}
          aria-label={'Mute pad '+(pad.index+1)} aria-pressed={pad.muted}
          onClick={() => togglePadFlag(pad.index, 'muted')}>M</button>
        <button type="button" className={'pad-toggle solo'+(pad.solo ? ' is-on' : '')}
          aria-label={'Solo pad '+(pad.index+1)} aria-pressed={pad.solo}
          onClick={() => togglePadFlag(pad.index, 'solo')}>S</button>
      </span></div>)}</section>
      <label className="master-fader"><span>MASTER<br/>GAIN</span>
        <span className="master-fader-body">
          <span className="master-fader-track"><WheelRange aria-label="Master gain" aria-valuetext={formatGainDb(snapshot.masterGain)}
            min={0} max={1} step={0.001} wheelStep={1/60} value={gainToFader(snapshot.masterGain)}
            onValueChange={position => { const value = faderToGain(position); setSnapshot(current => ({ ...current, masterGain:value })); void setMasterGain(value) }} />
            <MasterMeter left={snapshot.masterPeakLeft} right={snapshot.masterPeakRight}
              clipLeft={snapshot.masterClipLeft} clipRight={snapshot.masterClipRight} /></span>
        </span>
        <output>{formatGainDb(snapshot.masterGain)}</output>
      </label></div>
    {!licenceLocked && context && <>
      <div className="context-dismiss" onClick={() => { setContext(null); setPending(null) }} />
      <div className="pad-context" role="dialog" aria-label={'Pad '+(context.pad+1)+' options'}
        onKeyDown={event => { if (event.key === 'Escape') { event.stopPropagation(); setContext(null); setPending(null); document.querySelector<HTMLButtonElement>(`[data-pad-index="${context.pad}"]`)?.focus() } }}
        style={{ left: Math.max(8, Math.min(context.x, window.innerWidth - 210)), top: Math.max(8, Math.min(context.y, window.innerHeight - 520)) }}>
        <strong>PAD {String(context.pad+1).padStart(2,'0')}</strong>
        {pending ? <>
          <p>CONFIRM {pending.kind.toUpperCase()} PAD {String(pending.pad+1).padStart(2,'0')}{pending.otherPad !== undefined ? ' WITH '+String(pending.otherPad+1).padStart(2,'0') : ''}?</p>
          <button ref={contextFirst} onClick={() => void confirmOperation()}>CONFIRM</button>
          <button onClick={() => setPending(null)}>CANCEL</button>
        </> : <>
          <button ref={contextFirst} onClick={() => { void chooseSample(context.pad); setContext(null) }}>LOAD SAMPLE</button>
          <PadContextMixer key={context.pad} snapshot={snapshot} pad={context.pad} />
          <label>OUTPUT <select value={snapshot.pads[context.pad].output}
            onChange={event => changeOutput(context.pad, Number(event.target.value))}>
            <option value={0}>MAIN</option>
            {Array.from({ length: 16 }, (_, index) =>
              <option key={index} value={index + 1}>PAD {String(index + 1).padStart(2, '0')}</option>)}
          </select></label>
          <button onClick={() => { void copyPad(context.pad).then(success => setOperationError(success ? '' : 'COPY FAILED')); setContext(null) }}>COPY PAD</button>
          <button disabled={!snapshot.clipboardReady} onClick={() => setPending({ kind: 'paste', pad: context.pad })}>PASTE TO PAD</button>
          <label>SWAP WITH <select value={swapTarget} onChange={event => setSwapTarget(Number(event.target.value))}>{snapshot.pads.map(pad => <option key={pad.index} value={pad.index}>PAD {String(pad.index+1).padStart(2,'0')}</option>)}</select></label>
          <button disabled={swapTarget === context.pad} onClick={() => setPending({ kind: 'swap', pad: context.pad, otherPad: swapTarget })}>SWAP PADS</button>
          <button onClick={() => setPending({ kind: 'clear', pad: context.pad })}>CLEAR PAD</button>
        </>}
      </div>
    </>}
    {!licenceLocked && kitsOpen && <div className="kits-backdrop" onMouseDown={event => { if (event.target === event.currentTarget) closeKits() }}
      onDragOver={event => event.stopPropagation()} onDrop={event => { event.preventDefault(); event.stopPropagation() }}>
      <section className="kits-dialog" role="dialog" aria-modal="true" aria-labelledby="kits-title"
        onKeyDown={event => {
          if (event.key === 'Escape') { event.stopPropagation(); closeKits() }
          if (event.key !== 'Tab') return
          const buttons = Array.from(event.currentTarget.querySelectorAll<HTMLElement>('button:not(:disabled), input:not(:disabled), select:not(:disabled)'))
          const first = buttons[0], last = buttons[buttons.length - 1]
          if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last?.focus() }
          else if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first?.focus() }
        }}>
        <div className="kits-dialog-header"><h2 id="kits-title">Kits</h2>
          <button ref={kitsClose} type="button" aria-label="Close Kits" onClick={closeKits}>X</button></div>
        <KitsEditor snapshot={snapshot} onChanged={() => { void readSnapshot().then(setSnapshot) }} />
      </section>
    </div>}
    {!licenceLocked && mixerOpen && <div className="kits-backdrop" onMouseDown={event => { if (event.target === event.currentTarget) closeMixer() }}
      onDragOver={event => event.stopPropagation()} onDrop={event => { event.preventDefault(); event.stopPropagation() }}>
      <section className="kits-dialog mixer-dialog" role="dialog" aria-modal="true" aria-labelledby="mixer-title"
        onKeyDown={event => {
          if (event.key === 'Escape') { event.stopPropagation(); closeMixer() }
          if (event.key !== 'Tab') return
          const controls = Array.from(event.currentTarget.querySelectorAll<HTMLElement>('button:not(:disabled), input:not(:disabled), select:not(:disabled), [tabindex="0"]'))
          const first = controls[0], last = controls[controls.length - 1]
          if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last?.focus() }
          else if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first?.focus() }
        }}>
        <div className="kits-dialog-header"><h2 id="mixer-title">Mixer</h2>
          <button ref={mixerClose} type="button" aria-label="Close Mixer" onClick={closeMixer}>X</button></div>
        <MixerEditor snapshot={snapshot} onFlag={togglePadFlag}
          onMasterGain={value => { setSnapshot(current => ({ ...current, masterGain: value })); void setMasterGain(value) }} />
      </section>
    </div>}
    {!licenceLocked && helpOpen && <div className="kits-backdrop" onMouseDown={event => { if (event.target === event.currentTarget) closeHelp() }}
      onDragOver={event => event.stopPropagation()} onDrop={event => { event.preventDefault(); event.stopPropagation() }}>
      <section className="kits-dialog help-dialog" role="dialog" aria-modal="true" aria-labelledby="help-title"
        onKeyDown={event => {
          if (event.key === 'Escape') { event.stopPropagation(); closeHelp() }
          if (event.key !== 'Tab') return
          const buttons = Array.from(event.currentTarget.querySelectorAll<HTMLButtonElement>('button:not(:disabled)'))
          const first = buttons[0], last = buttons[buttons.length - 1]
          if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last?.focus() }
          else if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first?.focus() }
        }}>
        <div className="kits-dialog-header"><h2 id="help-title">Help</h2>
          <button ref={helpClose} type="button" aria-label="Close Help" onClick={closeHelp}>X</button></div>
        <HelpEditor />
      </section>
    </div>}
    {(settingsOpen || licenceLocked) && <div className="kits-backdrop" onMouseDown={event => { if (event.target === event.currentTarget) closeSettings() }}
      onDragOver={event => event.stopPropagation()} onDrop={event => { event.preventDefault(); event.stopPropagation() }}>
      <section ref={settingsDialog} className="kits-dialog settings-dialog" role="dialog" aria-modal="true" aria-labelledby="settings-title"
        onKeyDown={event => {
          if (event.key === 'Escape') { event.preventDefault(); event.stopPropagation(); closeSettings() }
          if (event.key !== 'Tab') return
          const controls = Array.from(event.currentTarget.querySelectorAll<HTMLElement>('button:not(:disabled), input:not(:disabled)'))
          const first = controls[0], last = controls[controls.length - 1]
          if (event.shiftKey && document.activeElement === first) { event.preventDefault(); last?.focus() }
          else if (!event.shiftKey && document.activeElement === last) { event.preventDefault(); first?.focus() }
        }}>
        <div className="kits-dialog-header"><h2 id="settings-title">Settings</h2>
          {!licenceLocked && <button ref={settingsClose} type="button" aria-label="Close Settings" onClick={closeSettings}>X</button>}</div>
        <SettingsEditor status={displayedLicenceStatus} onStatusChange={setLicenceStatus} />
      </section>
    </div>}
    <footer inert={licenceLocked}>
      <button type="button" className="view-mode" aria-pressed={lightweight}
        onClick={() => setLightweight(value => !value)}>{lightweight ? 'FULL VIEW' : 'LIGHTWEIGHT VIEW'}</button></footer>
  </main>
}
