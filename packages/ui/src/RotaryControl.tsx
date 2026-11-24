import { useEffect, useRef, type CSSProperties, type KeyboardEvent, type PointerEvent } from 'react'

type Props = {
  label: string
  value: number
  min: number
  max: number
  step: number
  onChange: (value: number) => void
  format?: (value: number) => string
  scale?: 'linear' | 'log'
  accent?: string
  disabled?: boolean
  resetValue?: number
}

const clamp = (value: number, low: number, high: number) => Math.min(high, Math.max(low, value))

export default function RotaryControl({ label, value, min, max, step, onChange,
  format = String, scale = 'linear', accent = '#edbd79', disabled = false,
  resetValue }: Props) {
  const drag = useRef<{ pointer: number; y: number; position: number } | null>(null)
  const control = useRef<HTMLDivElement>(null)
  const wheelAction = useRef<(event: WheelEvent) => void>(() => {})
  const safeMin = Number.isFinite(min) ? min : 0
  const safeMax = Number.isFinite(max) ? Math.max(safeMin, max) : safeMin
  const logarithmic = scale === 'log' && safeMin > 0 && safeMax > safeMin
  const toPosition = (number: number) => logarithmic
    ? Math.log(clamp(number, safeMin, safeMax) / safeMin) / Math.log(safeMax / safeMin)
    : safeMax > safeMin ? (clamp(number, safeMin, safeMax) - safeMin) / (safeMax - safeMin) : 0
  const fromPosition = (position: number) => logarithmic
    ? safeMin * Math.pow(safeMax / safeMin, clamp(position, 0, 1))
    : safeMin + (safeMax - safeMin) * clamp(position, 0, 1)
  const commit = (number: number) => {
    const bounded = clamp(number, safeMin, safeMax)
    const rounded = step > 0 ? safeMin + Math.round((bounded - safeMin) / step) * step : bounded
    const next = clamp(Number(rounded.toFixed(6)), safeMin, safeMax)
    if (next !== value) onChange(next)
  }
  wheelAction.current = event => {
    if (disabled || event.deltaY === 0) return
    event.preventDefault()
    event.stopPropagation()
    const direction = event.deltaY < 0 ? 1 : -1
    const discrete = step >= 1 && safeMax - safeMin <= 4
    const increment = event.shiftKey ? .001 : .01
    const proposed = discrete ? value + direction * step
      : fromPosition(toPosition(value) + direction * increment)
    commit(Math.abs(proposed - value) < step * .5 ? value + direction * step : proposed)
  }
  useEffect(() => {
    const element = control.current
    if (!element) return
    const wheel = (event: WheelEvent) => wheelAction.current(event)
    element.addEventListener('wheel', wheel, { passive: false })
    return () => element.removeEventListener('wheel', wheel)
  }, [])
  const pointerDown = (event: PointerEvent<HTMLDivElement>) => {
    if (disabled) return
    event.preventDefault()
    event.currentTarget.focus()
    event.currentTarget.setPointerCapture(event.pointerId)
    drag.current = { pointer: event.pointerId, y: event.clientY, position: toPosition(value) }
  }
  const pointerMove = (event: PointerEvent<HTMLDivElement>) => {
    if (!drag.current || drag.current.pointer !== event.pointerId) return
    const sensitivity = event.shiftKey ? 0.00012 : 0.005
    const position = clamp(drag.current.position + (drag.current.y - event.clientY) * sensitivity, 0, 1)
    drag.current = { ...drag.current, y: event.clientY, position }
    commit(fromPosition(position))
  }
  const pointerEnd = (event: PointerEvent<HTMLDivElement>) => {
    if (drag.current?.pointer !== event.pointerId) return
    drag.current = null
    if (event.currentTarget.hasPointerCapture(event.pointerId))
      event.currentTarget.releasePointerCapture(event.pointerId)
  }
  const keyboard = (event: KeyboardEvent<HTMLDivElement>) => {
    if (disabled) return
    const discrete = step >= 1 && safeMax - safeMin <= 4
    const increment = discrete ? step : event.shiftKey ? 0.001 : 0.01
    const move = (direction: number) => {
      if (discrete) return value + direction * step
      const proposed = fromPosition(toPosition(value) + direction * increment)
      return Math.abs(proposed - value) < step * 0.5 ? value + direction * step : proposed
    }
    let next: number | null = null
    if (event.key === 'ArrowUp' || event.key === 'ArrowRight')
      next = move(1)
    if (event.key === 'ArrowDown' || event.key === 'ArrowLeft')
      next = move(-1)
    if (event.key === 'PageUp') next = discrete ? value + step : fromPosition(toPosition(value) + 0.1)
    if (event.key === 'PageDown') next = discrete ? value - step : fromPosition(toPosition(value) - 0.1)
    if (event.key === 'Home') next = safeMin
    if (event.key === 'End') next = safeMax
    if (resetValue !== undefined && (event.key === 'Delete' || event.key === 'Backspace'))
      next = resetValue
    if (next !== null) { event.preventDefault(); commit(next) }
  }
  const position = toPosition(value)
  const angle = (-135 + position * 270) * Math.PI / 180
  const markerX = 32 + Math.sin(angle) * 18
  const markerY = 32 - Math.cos(angle) * 18
  return <div ref={control} className={'rotary-control'+(disabled ? ' is-disabled' : '')}
    role="slider" tabIndex={disabled ? -1 : 0} aria-label={label}
    aria-valuemin={safeMin} aria-valuemax={safeMax} aria-valuenow={value}
    aria-valuetext={format(value)} aria-disabled={disabled}
    aria-description={resetValue === undefined ? undefined : `Double-click or press Delete to reset to ${format(resetValue)}`}
    title={resetValue === undefined ? undefined : `Double-click to reset to ${format(resetValue)}`}
    style={{ '--knob-accent': accent } as CSSProperties}
    onPointerDown={pointerDown} onPointerMove={pointerMove}
    onPointerUp={pointerEnd} onPointerCancel={pointerEnd} onKeyDown={keyboard}
    onDoubleClick={() => { if (!disabled && resetValue !== undefined) commit(resetValue) }}>
    <span className="rotary-label">{label}</span>
    <svg viewBox="0 0 64 64" aria-hidden="true">
      <circle className="rotary-track" cx="32" cy="32" r="25" />
      <circle className="rotary-progress" cx="32" cy="32" r="25"
        pathLength="100" style={{ strokeDasharray: `${position * 75} 100`, opacity: position > 0 ? 1 : 0 }} />
      <circle className="rotary-cap" cx="32" cy="32" r="20" />
      <line className="rotary-indicator" x1="32" y1="32" x2={markerX} y2={markerY} />
      <circle className="rotary-center" cx="32" cy="32" r="3" />
    </svg>
    <output className="rotary-value">{format(value)}</output>
  </div>
}
