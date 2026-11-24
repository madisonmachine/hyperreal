import { useState } from 'react'

const topics = [
  { id: 'start', label: 'GETTING STARTED', title: 'Getting started', body: <>
    <p>HYPERREAL is a 16-pad sample instrument. Pads respond to MIDI notes 36–51.</p>
    <ol><li>Right-click a pad and choose Load Sample, or drop a WAV, AIFF or FLAC file on it.</li>
      <li>Click a loaded pad to audition it. Select a pad to edit its sound in the display.</li>
      <li>Open Mixer for levels and pan. Open Kits to save or load a complete setup.</li></ol>
    <p>New Master and pad levels begin at −8 dB. Watch the stereo Master meter for peaks and clipping.</p>
  </> },
  { id: 'pads', label: 'PADS & PLAYBACK', title: 'Pads and playback', body: <>
    <p>Click a loaded pad to audition it. Right-click for sample loading, copy, paste, swap and clear actions. Drop a sample directly on a pad to import it.</p>
    <p>M mutes a pad; S solos it. One-Shot plays through the sample, while Gate follows note-off. Choke groups stop earlier voices in the same group. Set one to four voices per pad and choose a velocity curve in the playback strip.</p>
    <p>Use the pad options menu to route a pad to an optional output bus. The host must enable that bus; an inactive route falls back to Main.</p>
  </> },
  { id: 'waveform', label: 'WAVEFORM', title: 'Waveform and tuning', body: <>
    <p>Load a sample to see its waveform. Drag trim and fade markers, or use Start, End, Fade In and Fade Out for precise frame values. Reverse changes playback direction.</p>
    <p>Zoom changes waveform magnification; View moves through a zoomed sample. Coarse and Fine tune pitch, and Semitone Snap rounds the combined tuning to a semitone.</p>
  </> },
  { id: 'amp', label: 'AMP ENVELOPE', title: 'Amplitude envelope', body: <>
    <p>Attack, Decay, Sustain and Release shape pad loudness. The graph shows the current envelope.</p>
    <p>One-Shot release ends at the sample boundary. Gate release starts at note-off.</p>
  </> },
  { id: 'filter', label: 'FILTER', title: 'Filter', body: <>
    <p>Choose a filter mode, then set Cutoff, Resonance Q and Envelope Depth. The separate filter envelope has Attack, Decay, Sustain and Release stages.</p>
    <p>Mode and envelope changes apply to new notes. Cutoff, Q and depth also move active voices.</p>
  </> },
  { id: 'lfo', label: 'LFO', title: 'Low-frequency oscillator', body: <>
    <p>Route the LFO to pitch or cutoff, choose a waveform shape, and set Rate and Depth. Rate is measured in Hz, without tempo sync.</p>
    <p>Reset phase starts each voice from the beginning; free-running phase continues between notes.</p>
  </> },
  { id: 'mixer', label: 'MIXER & OUTPUTS', title: 'Mixer and outputs', body: <>
    <p>Open Mixer from the header. Scroll the mouse wheel across its strips to move horizontally, or use the arrow buttons and scrollbar. Each pad has level, pan, Mute and Solo controls.</p>
    <p>Scroll over a fader to change its level. Gain and graduations are in dB. The Main strip controls Master gain; the stereo meter beside the main window's fader shows left and right peaks, rising through green, amber and red.</p>
  </> },
  { id: 'kits', label: 'KITS & FILES', title: 'Kits and files', body: <>
    <p>Open Kits from the header to browse Factory Kits and My Kits. Load a kit, save the current My Kit or use Save As to make a new one. Import and Export exchange portable kit files.</p>
    <p>If a sample is missing, use Relink Sample or search a folder, then save a repaired copy in My Kits. Loading another kit prompts before discarding unsaved changes.</p>
  </> },
  { id: 'controls', label: 'CONTROLS & VIEW', title: 'Controls and view', body: <>
    <p>Mouse wheel adjusts a hovered rotary or slider; hold Shift for finer movement. Double-click a rotary, or press Delete or Backspace while it has focus, to restore its reset value.</p>
    <p>Use arrow keys to move focus across the pad grid. Enter selects an empty pad or auditions a loaded one. Shift+F10 opens pad options; Escape closes menus and dialogs.</p>
    <p>Lightweight View reduces decorative effects and polling. The system reduced-motion setting removes visual motion and makes Mixer scrolling immediate.</p>
  </> },
] as const

export default function HelpEditor() {
  const [selected, setSelected] = useState<(typeof topics)[number]['id']>('start')
  const topic = topics.find(item => item.id === selected) ?? topics[0]
  return <div className="help-editor">
    <nav className="help-topics" aria-label="Help topics">
      {topics.map(item => <button key={item.id} type="button" aria-current={selected === item.id ? 'page' : undefined}
        onClick={() => setSelected(item.id)}>{item.label}</button>)}
    </nav>
    <article className="help-content" aria-live="polite">
      <h3>{topic.title}</h3>{topic.body}
    </article>
  </div>
}
