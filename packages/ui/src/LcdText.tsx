type Props = { text: string }

export default function LcdText({ text }: Props) {
  return <span className="lcd-text" data-text={text}>{text}</span>
}
