import type { CSSProperties } from 'react'
import { gainToFader } from './GainScale'

const marks = [0, -6, -12, -24, -36, -48, -60]

export default function MasterMeter({ left, right, clipLeft, clipRight }: {
  left: number; right: number; clipLeft: boolean; clipRight: boolean
}) {
  return <span className="master-meter" aria-label="Stereo master peak meter">
    {([['L', left, clipLeft], ['R', right, clipRight]] as const).map(([label, peak, clip]) =>
      <span key={label} className={'master-meter-channel'+(clip ? ' is-clipping' : '')}
        role="meter" aria-label={`${label === 'L' ? 'Left' : 'Right'} master output peak`}
        aria-valuemin={0} aria-valuemax={1} aria-valuenow={Math.min(1, peak)}
        aria-valuetext={clip ? 'CLIP' : `${Math.round(peak * 100)}% peak`}>
        <span className="master-meter-fill" style={{ '--meter-level': `${gainToFader(peak) * 100}%` } as CSSProperties} />
        <span className="master-meter-letter" aria-hidden="true">{label}</span>
      </span>)}
    <span className="master-meter-marks" aria-hidden="true">
      {marks.map(db => <span key={db} className="master-meter-mark"
        style={{ top: `${-db / 60 * 100}%` }}><i />{db}</span>)}
    </span>
  </span>
}
