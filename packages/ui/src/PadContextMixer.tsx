import { setPadMixer, type Snapshot } from './bridge'
import { useShapingControls } from './useShapingControls'
import WheelRange from './WheelRange'

export default function PadContextMixer({ snapshot, pad }: { snapshot: Snapshot; pad: number }) {
  const { values, error, change } = useShapingControls<{ level: number; pan: number }>(
    snapshot,
    current => ({ level: current.pads[pad].level, pan: current.pads[pad].pan }),
    setPadMixer, 'MIXER', pad)
  return <>
    <label>LEVEL <output>{Math.round(values.level * 100)}%</output>
      <WheelRange aria-label={`Pad ${pad + 1} level`} min={0} max={1} step={0.01}
        wheelStep={0.05} value={values.level} onValueChange={value => change('level', value)} />
    </label>
    <label>PAN <output>{values.pan < -0.005 ? `L${Math.round(-values.pan * 100)}`
      : values.pan > 0.005 ? `R${Math.round(values.pan * 100)}` : 'C'}</output>
      <WheelRange aria-label={`Pad ${pad + 1} pan`} min={-1} max={1} step={0.01}
        wheelStep={0.05} value={values.pan} onValueChange={value => change('pan', value)} />
    </label>
    {error && <small className="operation-error" role="alert">{error}</small>}
  </>
}
