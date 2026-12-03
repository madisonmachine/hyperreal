import { useEffect, useState } from 'react'
import { activateLicence, openLicencePortal, readLicenceStatus, type LicenceStatus } from './bridge'

export default function SettingsEditor() {
  const [status, setStatus] = useState<LicenceStatus>({ state: 'unavailable', message: 'Reading local licence…' })
  const [serial, setSerial] = useState('')
  const [busy, setBusy] = useState(false)
  useEffect(() => { let alive = true; void readLicenceStatus().then(value => { if (alive) setStatus(value) })
    return () => { alive = false } }, [])
  async function activate() {
    setBusy(true)
    try {
      const next = await activateLicence(serial)
      setStatus(next)
      if (next.state === 'active') setSerial('')
    } catch { setStatus({ state: 'unavailable', message: 'Activation could not reach Madison Machine. Check your connection and retry.' }) }
    finally { setBusy(false) }
  }
  return <div className="settings-editor">
    <p className="settings-kicker">HYPERREAL / INSTALLATION</p>
    <h3>Licence</h3>
    <div className={'licence-indicator '+status.state} role="status"><span aria-hidden="true" />{status.state.toUpperCase()}</div>
    <p>{status.message}</p>
    {status.state === 'active' && <dl><div><dt>Product</dt><dd>{status.product}</dd></div><div><dt>Installation</dt><dd>{status.installation?.slice(0, 8)}</dd></div><div><dt>Issued</dt><dd>{status.issuedAt}</dd></div></dl>}
    <label>Serial from your Madison Machine account
      <input type="text" value={serial} onChange={event => setSerial(event.target.value)}
        autoComplete="off" spellCheck={false} maxLength={80} placeholder="MMH1-…" />
    </label>
    <div className="settings-actions"><button type="button" disabled={busy || !serial.trim()} onClick={() => void activate()}>{busy ? 'ACTIVATING…' : 'ACTIVATE THIS INSTALLATION'}</button>
      <button type="button" onClick={() => void openLicencePortal()}>OPEN ACCOUNT / RECOVERY</button></div>
    <p className="settings-footnote">Activation contacts Madison Machine only when requested. Once a signed licence is saved, HYPERREAL checks it locally and works offline. Deactivate or recover an installation in your account.</p>
  </div>
}
