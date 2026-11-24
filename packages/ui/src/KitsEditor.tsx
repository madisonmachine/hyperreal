import { useEffect, useMemo, useState } from 'react'
import { cancelKitSearch, deleteLibraryKit, exportLibraryKit, importExternalKit, listKitLibrary, loadLibraryKit, relinkLibraryKit, renameLibraryKit,
  saveCurrentKit, saveKitAs, searchLibraryKit, type KitEntry, type KitResult, type Snapshot } from './bridge'

type SortOrder = 'name-asc'|'name-desc'|'date-asc'|'date-desc'
type Pending = { kind: 'load'|'delete'; entry: KitEntry }

export default function KitsEditor({ snapshot, onChanged }: { snapshot: Snapshot; onChanged: () => void }) {
  const [entries, setEntries] = useState<KitEntry[]>([])
  const [sort, setSort] = useState<SortOrder>('name-asc')
  const [selected, setSelected] = useState('')
  const [name, setName] = useState('')
  const [pending, setPending] = useState<Pending | null>(null)
  const [busy, setBusy] = useState(false)
  const [searching, setSearching] = useState(false)
  const [message, setMessage] = useState('')
  const [error, setError] = useState('')
  const [missing, setMissing] = useState<{ entry: KitEntry; path: string; contentId: string; pad: number } | null>(null)
  const selectedEntry = entries.find(entry => `${entry.area}:${entry.id}` === selected)

  const refresh = async () => {
    try { setEntries(await listKitLibrary()) }
    catch { setError('Could not read the kit library.') }
  }
  useEffect(() => { void refresh() }, [])
  useEffect(() => {
    if (!selected && snapshot.kitId) setSelected(`${snapshot.kitArea}:${snapshot.kitId}`)
  }, [selected, snapshot.kitArea, snapshot.kitId])

  const sorted = useMemo(() => {
    const compare = (a: KitEntry, b: KitEntry) => sort.startsWith('name')
      ? a.name.localeCompare(b.name, undefined, { sensitivity: 'base' })
      : a.modified - b.modified
    const direction = sort.endsWith('desc') ? -1 : 1
    return (area: KitEntry['area']) => entries.filter(entry => entry.area === area)
      .sort((a, b) => direction * compare(a, b))
  }, [entries, sort])

  const run = async (operation: () => Promise<KitResult | null>, success: string) => {
    setBusy(true); setError(''); setMessage('')
    try {
      const result = await operation()
      if (result === null) return null
      if (!result.ok) {
        if (result.error === 'CANCELLED') { setMessage('Search cancelled.'); return result }
        const missing = result.missingPath ? ' Missing: ' + result.missingPath
          + (result.expectedContentId ? ' (SHA-256 ' + result.expectedContentId + ')' : '') : ''
        setError((result.error || 'Kit operation failed.') + missing)
        return result
      }
      setMessage(success)
      await refresh()
      onChanged()
      return result
    } catch {
      setError('Kit operation failed.')
      return null
    } finally { setBusy(false) }
  }
  const choose = (entry: KitEntry) => {
    setSelected(`${entry.area}:${entry.id}`)
    setName(entry.name)
    setMessage(''); setError(''); setMissing(null); setPending(null)
  }
  const load = async (entry: KitEntry, confirmed = false) => {
    const result = await run(() => loadLibraryKit(entry.area, entry.id, confirmed), `Loaded ${entry.name}.`)
    if (result?.error === 'UNSAVED_CHANGES') { setError(''); setPending({ kind: 'load', entry }) }
    else if (result?.missingPath && result.expectedContentId) {
      setPending(null)
      setMissing({ entry, path: result.missingPath, contentId: result.expectedContentId,
        pad: typeof result.missingPad === 'number' ? result.missingPad : -1 })
    }
    else if (result?.ok) { setPending(null); setMissing(null) }
  }
  const search = async () => {
    if (!missing) return
    setSearching(true)
    try {
      const result = await run(() => searchLibraryKit(missing.entry.area, missing.entry.id),
        'Repaired copy saved in My Kits. Select it and load it.')
      if (result?.ok) { setSelected('user:' + result.id); setMissing(null) }
    } finally { setSearching(false) }
  }
  const saveAs = async () => {
    const trimmed = name.trim()
    if (!trimmed || trimmed.length > 64) { setError('Enter a kit name (1–64 characters).'); return }
    const result = await run(() => saveKitAs(trimmed), `Saved ${trimmed} in My Kits.`)
    if (result?.ok) setSelected(`user:${result.id}`)
  }
  const rename = async () => {
    if (!selectedEntry || selectedEntry.area !== 'user') return
    const trimmed = name.trim()
    if (!trimmed || trimmed.length > 64) { setError('Enter a kit name (1–64 characters).'); return }
    await run(() => renameLibraryKit(selectedEntry.id, trimmed), `Renamed kit to ${trimmed}.`)
  }

  return <div className="kits-editor">
    <div className="kits-topline"><span>{snapshot.kitName || 'UNSAVED KIT'}{snapshot.kitDirty ? ' • MODIFIED' : ''}</span>
      <label>SORT <select aria-label="Sort kits" value={sort} onChange={event => setSort(event.target.value as SortOrder)}>
        <option value="name-asc">NAME A–Z</option><option value="name-desc">NAME Z–A</option>
        <option value="date-desc">NEWEST</option><option value="date-asc">OLDEST</option>
      </select></label>
    </div>
    <div className="kits-lists">
      {(['factory', 'user'] as const).map(area => <section key={area} aria-label={area === 'factory' ? 'Factory Kits' : 'My Kits'}>
        <h2>{area === 'factory' ? 'FACTORY KITS' : 'MY KITS'}</h2>
        <div className="kits-list">
          {sorted(area).length === 0 && <small>{area === 'factory' ? 'No factory kits installed.' : 'Save As to create your first kit.'}</small>}
          {sorted(area).map(entry => <button key={entry.id} type="button"
            aria-pressed={selected === `${entry.area}:${entry.id}`}
            className={selected === `${entry.area}:${entry.id}` ? 'is-selected' : ''}
            onClick={() => choose(entry)} disabled={busy}>
            <span>{entry.name}</span><time>{new Date(entry.modified).toLocaleDateString()}</time>
          </button>)}
        </div>
      </section>)}
    </div>
    <div className="kits-actions">
      <button disabled={busy || !selectedEntry} onClick={() => selectedEntry && void load(selectedEntry)}>LOAD KIT</button>
      <button disabled={busy} onClick={() => void run(importExternalKit, 'Imported kit to My Kits.').then(result => {
        if (result?.ok) setSelected('user:' + result.id)
      })}>IMPORT KIT</button>
      <button disabled={busy || !selectedEntry} onClick={() => selectedEntry &&
        void run(() => exportLibraryKit(selectedEntry.area, selectedEntry.id), 'Exported portable kit.')}>EXPORT KIT</button>
      <button disabled={busy || snapshot.kitArea !== 'user' || !snapshot.kitId}
        onClick={() => void run(saveCurrentKit, 'Saved current My Kit.')}>SAVE KIT</button>
      <label>NAME <input aria-label="Kit name" value={name} maxLength={64}
        onChange={event => setName(event.target.value)} /></label>
      <button disabled={busy || !name.trim()} onClick={() => void saveAs()}>SAVE AS</button>
      <button disabled={busy || selectedEntry?.area !== 'user'} onClick={() => void rename()}>RENAME</button>
      <button disabled={busy || selectedEntry?.area !== 'user'}
        onClick={() => selectedEntry && setPending({ kind: 'delete', entry: selectedEntry })}>DELETE</button>
    </div>
    {missing && <div className="kits-missing" role="group" aria-label="Missing kit sample">
      <div className="kits-missing-pad" role="status" aria-label={missing.pad >= 0 ? `Kit pad ${missing.pad + 1} missing sample` : 'Kit sample missing'}>
        <strong>{missing.pad >= 0 ? `PAD ${String(missing.pad + 1).padStart(2, '0')}` : 'KIT'}</strong>
        <span>MISSING SAMPLE</span>
      </div>
      <div className="kits-missing-detail">
        <strong>{missing.entry.name} needs its original sample.</strong>
        <span>{missing.path}</span>
        <small>SHA-256 {missing.contentId}</small>
        <span>The current sound is unchanged. Relink a verified file or search a folder to save a repaired copy in My Kits.</span>
      </div>
      <div className="kits-missing-actions">
        <button disabled={busy} onClick={() => void run(
          () => relinkLibraryKit(missing.entry.area, missing.entry.id),
          'Repaired copy saved in My Kits. Select it and load it.').then(result => {
            if (result?.ok) { setSelected('user:' + result.id); setMissing(null) }
          })}>RELINK SAMPLE</button>
        <button disabled={busy} onClick={() => void search()}>SEARCH FOLDER</button>
        {searching && <button onClick={() => void cancelKitSearch()}>CANCEL SEARCH</button>}
        <button disabled={busy} onClick={() => setMissing(null)}>DISMISS</button>
      </div>
    </div>}
    {pending && <div className="kits-confirm" role="alertdialog" aria-label="Confirm kit operation">
      <span>{pending.kind === 'load' ? 'Discard unsaved changes and load this kit?' : `Delete ${pending.entry.name} from My Kits?`}</span>
      <button disabled={busy} onClick={() => {
        if (pending.kind === 'load') void load(pending.entry, true)
        else void run(() => deleteLibraryKit(pending.entry.id, true), 'Deleted My Kit.').then(result => {
          if (result?.ok) { setPending(null); setSelected('') }
        })
      }}>CONFIRM</button>
      <button disabled={busy} onClick={() => setPending(null)}>CANCEL</button>
    </div>}
    {error && <p className="operation-error" role="alert">{error}</p>}
    {message && <p className="kits-message" role="status">{message}</p>}
  </div>
}
