const minimumDb = -60
const ticks = [0, -6, -12, -24, -36, -48, -60]

export function gainToFader(gain: number): number {
  if (gain <= 0) return 0
  return Math.max(0, Math.min(1, (20 * Math.log10(gain) - minimumDb) / -minimumDb))
}

export function faderToGain(position: number): number {
  if (position <= 0) return 0
  return Math.min(1, Math.pow(10, (minimumDb + position * -minimumDb) / 20))
}

export function formatGainDb(gain: number): string {
  return gain <= 0 ? '−∞ dB' : `${(20 * Math.log10(gain)).toFixed(1)} dB`
}

export default function GainScale() {
  return <span className="gain-scale" aria-hidden="true">
    {ticks.map(db => <span key={db} className="gain-tick"
      style={{ top: `${(0 - db) / -minimumDb * 100}%` }}>
      <i />{db === 0 ? '0' : String(db)}
    </span>)}
    <span className="gain-tick gain-tick-zero"><i />−∞</span>
  </span>
}
