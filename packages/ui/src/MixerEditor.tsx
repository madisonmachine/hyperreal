import { setPadMixer, type PadSnapshot, type Snapshot } from './bridge'
import { useShapingControls } from './useShapingControls'

type Props = {
  snapshot: Snapshot
  onFlag: (pad: number, flag: 'muted'|'solo') => void
  onOutput: (pad: number, value: number) => void
  onMasterGain: (value: number) => void
}

function MixerStrip({ snapshot, pad, onFlag, onOutput }: Omit<Props, 'onMasterGain'> & { pad: PadSnapshot }) {
  const { values, error, change } = useShapingControls<{ level: number; pan: number }>(
    snapshot,
    current => ({ level: current.pads[pad.index].level, pan: current.pads[pad.index].pan }),
    setPadMixer, 'MIXER', pad.index)
  const label = String(pad.index + 1).padStart(2, '0')
  const meterWidth = (value: number) => `${Math.min(100, Math.max(0, value * 100))}%`
  return <div className="mixer-strip" aria-label={`Pad ${label} mixer strip`}>
    <strong>PAD {label}</strong>
    <small title={pad.sampleName}>{pad.sampleName || 'EMPTY'}</small>
    <div className={'mixer-meter' + (pad.meterClip ? ' is-clipping' : '')}
      role="meter" aria-label={`Pad ${label} output level`} aria-valuemin={0} aria-valuemax={1}
      aria-valuenow={Math.min(1, pad.meterPeak)}
      aria-valuetext={`${Math.round(pad.meterRms * 100)}% RMS, ${Math.round(pad.meterPeak * 100)}% peak${pad.meterClip ? ', clip' : ''}`}>
      <span className="mixer-meter-rms" style={{ width: meterWidth(pad.meterRms) }} />
      <span className="mixer-meter-peak" style={{ left: meterWidth(pad.meterPeak) }} />
      <span className="mixer-meter-hold" style={{ left: meterWidth(pad.meterHold) }} />
    </div>
    <small className={pad.meterClip ? 'mixer-meter-readout is-clipping' : 'mixer-meter-readout'}>
      {pad.meterClip ? 'CLIP' : `RMS ${Math.round(pad.meterRms * 100)} · PK ${Math.round(pad.meterPeak * 100)}`}
    </small>
    <label>LEVEL <output>{Math.round(values.level * 100)}%</output>
      <input aria-label={`Pad ${label} level`} type="range" min="0" max="1" step="0.01"
        value={values.level} onChange={event => change('level', Number(event.target.value))} />
    </label>
    <label>PAN <output>{values.pan < -0.005 ? `L${Math.round(-values.pan * 100)}`
      : values.pan > 0.005 ? `R${Math.round(values.pan * 100)}` : 'C'}</output>
      <input aria-label={`Pad ${label} pan`} type="range" min="-1" max="1" step="0.01"
        value={values.pan} onChange={event => change('pan', Number(event.target.value))} />
    </label>
    <div className="mixer-strip-flags">
      <button aria-label={`Mute pad ${label}`} aria-pressed={pad.muted}
        className={pad.muted ? 'is-on' : ''} onClick={() => onFlag(pad.index, 'muted')}>M</button>
      <button aria-label={`Solo pad ${label}`} aria-pressed={pad.solo}
        className={pad.solo ? 'is-on' : ''} onClick={() => onFlag(pad.index, 'solo')}>S</button>
    </div>
    <label>OUTPUT
      <select aria-label={`Pad ${label} output`} value={pad.output}
        onChange={event => onOutput(pad.index, Number(event.target.value))}>
        <option value={0}>MAIN</option>
        {Array.from({ length: 16 }, (_, index) =>
          <option key={index} value={index + 1}>PAD {String(index + 1).padStart(2, '0')}</option>)}
      </select>
    </label>
    {!pad.outputActive && <small className="mixer-inactive">INACTIVE → MAIN</small>}
    {error && <small className="operation-error" role="alert">{error}</small>}
  </div>
}

export default function MixerEditor({ snapshot, onFlag, onOutput, onMasterGain }: Props) {
  return <div className="mixer-editor">
    <div className="mixer-strips">
      {snapshot.pads.map(pad => <MixerStrip key={pad.index} snapshot={snapshot} pad={pad}
        onFlag={onFlag} onOutput={onOutput} />)}
      <div className="mixer-strip mixer-master" aria-label="Main output mixer strip">
        <strong>MAIN</strong>
        <small>MASTER OUTPUT</small>
        <label>GAIN <output>{Math.round(snapshot.masterGain * 100)}%</output>
          <input aria-label="Main output gain" type="range" min="0" max="1" step="0.01"
            value={snapshot.masterGain} onChange={event => onMasterGain(Number(event.target.value))} />
        </label>
        <div className="mixer-master-levels" aria-label="Main output peaks">
          <span>L {Math.round(snapshot.masterPeakLeft * 100)}%</span>
          <span>R {Math.round(snapshot.masterPeakRight * 100)}%</span>
        </div>
      </div>
    </div>
  </div>
}
