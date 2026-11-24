import { useEffect, useRef, type InputHTMLAttributes } from 'react'

type Props = Omit<InputHTMLAttributes<HTMLInputElement>, 'type'|'value'|'onChange'|'min'|'max'|'step'> & {
  value: number
  min: number
  max: number
  step: number
  wheelStep: number
  onValueChange: (value: number) => void
}

export default function WheelRange({ value, min, max, step, wheelStep, onValueChange, ...rest }: Props) {
  const input = useRef<HTMLInputElement>(null)
  const current = useRef({ value, min, max, step, wheelStep, onValueChange })
  current.current = { value, min, max, step, wheelStep, onValueChange }

  useEffect(() => {
    const element = input.current
    if (!element) return
    const wheel = (event: WheelEvent) => {
      if (element.disabled || event.deltaY === 0) return
      event.preventDefault()
      event.stopPropagation()
      const { min, max, step, wheelStep, onValueChange } = current.current
      const increment = wheelStep * (event.shiftKey ? .2 : 1)
      const proposed = Math.min(max, Math.max(min,
        current.current.value + (event.deltaY < 0 ? increment : -increment)))
      const next = Math.min(max, Math.max(min,
        Number((min + Math.round((proposed - min) / step) * step).toFixed(6))))
      if (next === current.current.value) return
      current.current.value = next
      onValueChange(next)
    }
    element.addEventListener('wheel', wheel, { passive: false })
    return () => element.removeEventListener('wheel', wheel)
  }, [])

  return <input {...rest} ref={input} type="range" min={min} max={max} step={step}
    value={value} onChange={event => onValueChange(Number(event.target.value))} />
}
