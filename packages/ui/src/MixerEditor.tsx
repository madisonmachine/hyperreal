import { useEffect, useRef, useState } from 'react'
import { setPadMixer, type PadSnapshot, type Snapshot } from './bridge'
import { useShapingControls } from './useShapingControls'
import GainScale, { faderToGain, formatGainDb, gainToFader } from './GainScale'
import WheelRange from './WheelRange'

type Props = { snapshot: Snapshot; onFlag: (pad: number, flag: 'muted'|'solo') => void; onMasterGain: (value: number) => void }
const thresholds = [1, .85, .7, .5, .35, .22, .13, .07, .03, .01]

function LevelFader({ label, value, peak, clip, onChange }: {
  label: string; value: number; peak: number; clip: boolean; onChange: (value: number) => void
}) {
  return <div className="mixer-level">
    <div className="mixer-level-heading"><span>{label}</span><output>{formatGainDb(value)}</output></div>
    <div className="mixer-fader-assembly">
      <WheelRange className="mixer-level-input" aria-label={label + ' level'} aria-valuetext={formatGainDb(value)}
        min={0} max={1} step={0.001} wheelStep={1/60} value={gainToFader(value)}
        onValueChange={position => onChange(faderToGain(position))} />
      <GainScale />
      <div className="mixer-level-meter" role="meter" aria-label={label + ' output peak'}
        aria-valuemin={0} aria-valuemax={1} aria-valuenow={Math.min(1, peak)}
        aria-valuetext={clip ? 'CLIP' : Math.round(peak * 100) + '% peak'}>
        {thresholds.map((threshold, index) => <span key={threshold}
          className={'mixer-level-led ' + (index < 2 ? 'red' : index < 4 ? 'amber' : 'green')
            + ((peak >= threshold || (index === 0 && clip)) ? ' is-lit' : '')
            + (index === 0 && clip ? ' is-clipping' : '')} />)}
      </div>
    </div>
    <span className={'mixer-level-readout' + (clip ? ' is-clipping' : '')}>
      {clip ? 'CLIP' : 'PK ' + Math.round(peak * 100) + '%'}
    </span>
  </div>
}

function MixerStrip({ snapshot, pad, onFlag }: Pick<Props, 'snapshot'|'onFlag'> & { pad: PadSnapshot }) {
  const { values, error, change } = useShapingControls<{ level: number; pan: number }>(snapshot,
    current => ({ level: current.pads[pad.index].level, pan: current.pads[pad.index].pan }),
    setPadMixer, 'MIXER', pad.index)
  const label = String(pad.index + 1).padStart(2, '0')
  return <div className="mixer-strip" aria-label={'Pad ' + label + ' mixer strip'}>
    <strong>PAD {label}</strong>
    <small title={pad.sampleName}>{pad.sampleName || 'EMPTY'}</small>
    <LevelFader label={'Pad ' + label} value={values.level} peak={pad.meterPeak}
      clip={pad.meterClip} onChange={value => change('level', value)} />
    <label className="mixer-pan">PAN <output>{values.pan < -0.005 ? 'L' + Math.round(-values.pan * 100)
      : values.pan > 0.005 ? 'R' + Math.round(values.pan * 100) : 'C'}</output>
      <WheelRange aria-label={'Pad ' + label + ' pan'} min={-1} max={1} step={0.01}
        wheelStep={0.05} value={values.pan} onValueChange={value => change('pan', value)} />
    </label>
    <div className="mixer-strip-flags">
      <button aria-label={'Mute pad ' + label} aria-pressed={pad.muted}
        className={pad.muted ? 'is-on' : ''} onClick={() => onFlag(pad.index, 'muted')}>M</button>
      <button aria-label={'Solo pad ' + label} aria-pressed={pad.solo}
        className={pad.solo ? 'is-on' : ''} onClick={() => onFlag(pad.index, 'solo')}>S</button>
    </div>
    {!pad.outputActive && <small className="mixer-inactive">INACTIVE → MAIN</small>}
    {error && <small className="operation-error" role="alert">{error}</small>}
  </div>
}

export default function MixerEditor({ snapshot, onFlag, onMasterGain }: Props) {
  const scroller = useRef<HTMLDivElement>(null)
  const editor = useRef<HTMLDivElement>(null)
  const wheelTarget = useRef(0)
  const wheelTimer = useRef<number | null>(null)
  const [canScrollLeft, setCanScrollLeft] = useState(false)
  const [canScrollRight, setCanScrollRight] = useState(false)
  useEffect(() => {
    const element = scroller.current
    if (!element) return
    const update = () => {
      setCanScrollLeft(element.scrollLeft > 1)
      setCanScrollRight(element.scrollLeft + element.clientWidth < element.scrollWidth - 1)
    }
    const observer = new ResizeObserver(update)
    observer.observe(element)
    if (element.firstElementChild) observer.observe(element.firstElementChild)
    element.addEventListener('scroll', update)
    update()
    return () => { observer.disconnect(); element.removeEventListener('scroll', update) }
  }, [])
  useEffect(() => {
    const element = editor.current
    if (!element) return
    const animate = () => {
      const target = scroller.current
      if (!target) { wheelTimer.current = null; return }
      const remaining = wheelTarget.current - target.scrollLeft
      if (Math.abs(remaining) < .5) {
        target.scrollLeft = wheelTarget.current
        wheelTimer.current = null
        return
      }
      target.scrollLeft += remaining * .22
      wheelTimer.current = window.setTimeout(animate, 16)
    }
    const wheel = (event: WheelEvent) => {
      const target = scroller.current
      if (!target || target.scrollWidth <= target.clientWidth) return
      if (event.target instanceof Element && event.target.closest('input[type="range"], .rotary-control')) return
      event.preventDefault()
      const delta = Math.abs(event.deltaX) > Math.abs(event.deltaY) ? event.deltaX : event.deltaY
      const pixels = event.deltaMode === WheelEvent.DOM_DELTA_LINE ? delta * 40
        : event.deltaMode === WheelEvent.DOM_DELTA_PAGE ? delta * target.clientWidth : delta
      const maximum = target.scrollWidth - target.clientWidth
      wheelTarget.current = Math.min(maximum, Math.max(0,
        (wheelTimer.current === null ? target.scrollLeft : wheelTarget.current) + pixels))
      if (window.matchMedia('(prefers-reduced-motion: reduce)').matches) {
        target.scrollLeft = wheelTarget.current
      } else if (wheelTimer.current === null) {
        wheelTimer.current = window.setTimeout(animate, 16)
      }
    }
    element.addEventListener('wheel', wheel, { passive: false })
    return () => {
      element.removeEventListener('wheel', wheel)
      if (wheelTimer.current !== null) window.clearTimeout(wheelTimer.current)
      wheelTimer.current = null
    }
  }, [])
  const move = (direction: number) => scroller.current?.scrollBy({ left: direction * 330, behavior: 'smooth' })
  return <div className="mixer-editor" ref={editor}>
    <div className="mixer-navigation"><span>PAD MIXER</span><div>
      <button type="button" aria-label="Scroll mixer left" disabled={!canScrollLeft} onClick={() => move(-1)}>◀</button>
      <button type="button" aria-label="Scroll mixer right" disabled={!canScrollRight} onClick={() => move(1)}>▶</button>
    </div></div>
    <div className="mixer-scroll" ref={scroller} tabIndex={0} aria-label="Pad mixer strips">
      <div className="mixer-strips">
        {snapshot.pads.map(pad => <MixerStrip key={pad.index} snapshot={snapshot} pad={pad} onFlag={onFlag} />)}
        <div className="mixer-strip mixer-master" aria-label="Main output mixer strip">
          <strong>MAIN</strong><small>MASTER OUTPUT</small>
          <LevelFader label="Main output" value={snapshot.masterGain}
            peak={Math.max(snapshot.masterPeakLeft, snapshot.masterPeakRight)}
            clip={snapshot.masterClipLeft || snapshot.masterClipRight} onChange={onMasterGain} />
          <div className="mixer-master-levels" aria-label="Main output peaks">
            <span>L {Math.round(snapshot.masterPeakLeft * 100)}%</span><span>R {Math.round(snapshot.masterPeakRight * 100)}%</span>
          </div>
        </div>
      </div>
    </div>
  </div>
}
