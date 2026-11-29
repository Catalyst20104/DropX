import { useEffect, useState } from 'react'
import { BrowserRouter, Link, NavLink, Route, Routes, useParams } from 'react-router-dom'
import { Activity, ArrowRight, Clock3, Copy, Download, FileText, FolderUp, Home, Image, Link2, MoreHorizontal, Moon, Search, Settings, Sun, UploadCloud, Users, X } from 'lucide-react'
import './App.css'
import './premium.css'
import { SidebarPage } from './SidebarPages'

const API = import.meta.env.VITE_API_URL || ''

type FileItem = { id: string; original_name: string; mime_type: string; size_bytes: number; status: string; expires_at: string; thumbnail?: string; media_metadata?: unknown }

function formatSize(bytes: number) {
  if (bytes < 1024) return `${bytes} B`
  if (bytes < 1024 * 1024) return `${(bytes / 1024).toFixed(1)} KB`
  return `${(bytes / 1024 / 1024).toFixed(1)} MB`
}

function Shell({ children }: { children: React.ReactNode }) {
  const [dark, setDark] = useState(localStorage.getItem('dropx-theme') === 'dark')
  useEffect(() => {
    document.documentElement.dataset.theme = dark ? 'dark' : 'light'
    localStorage.setItem('dropx-theme', dark ? 'dark' : 'light')
  }, [dark])

  return <div className="app-shell">
    <aside className="sidebar">
      <Link className="brand" to="/"><span className="brand-mark">D</span><span>DropX</span></Link>
      <nav>
        <NavLink to="/" end><Home size={18}/><span>Home</span></NavLink>
        <NavLink to="/shares"><Link2 size={18}/><span>My Shares</span></NavLink>
        <NavLink to="/received"><Download size={18}/><span>Received</span></NavLink>
        <NavLink to="/contacts"><Users size={18}/><span>Contacts</span></NavLink>
        <NavLink to="/activity"><Activity size={18}/><span>Activity</span></NavLink>
        <NavLink to="/settings"><Settings size={18}/><span>Settings</span></NavLink>
      </nav>
      <button className="theme-button" onClick={() => setDark(!dark)}>{dark ? <Sun size={17}/> : <Moon size={17}/>}<span>{dark ? 'Light' : 'Dark'} mode</span></button>
    </aside>
    <main className="main-area">{children}</main>
  </div>
}

function Landing() {
  return <div className="landing">
    <header className="landing-nav"><Link className="brand" to="/"><span className="brand-mark">D</span><span>DropX</span></Link><div><Link to="/login" className="text-link">Sign in</Link><Link to="/dashboard" className="primary small">Start sharing</Link></div></header>
    <section className="hero-section">
      <div className="hero-copy"><div className="eyebrow">Temporary. Private. Effortless.</div><h1>Share anything.<br/><span>Keep nothing.</span></h1><p>Send photos, videos, documents and more. No permanent storage clutter. Just effortless sharing, on your terms.</p><div className="hero-actions"><Link to="/dashboard" className="primary">Start sharing <ArrowRight size={18}/></Link><a href="#how" className="secondary-button">Explore how it works</a></div></div>
      <div className="hero-visual"><div className="transfer-card"><div className="transfer-head"><span className="status-dot"/>Ready to share</div><div className="transfer-file"><div className="file-icon"><FileText/></div><div><strong>summer-camp.mov</strong><small>248 MB · Video</small></div></div><div className="progress"><span/></div><div className="transfer-foot"><span>Expires in 24 hours</span><strong>Completed</strong></div></div></div>
    </section>
    <section id="how" className="feature-strip"><article><FolderUp/><h3>Drop it</h3><p>Choose one file or add a whole batch.</p></article><article><Clock3/><h3>Set the timer</h3><p>Choose exactly how long access lasts.</p></article><article><Link2/><h3>Share securely</h3><p>Send a private link or share with a contact.</p></article></section>
  </div>
}

function AuthPage({ mode }: { mode: 'login' | 'register' }) {
  const [username, setUsername] = useState('')
  const [email, setEmail] = useState('')
  const [phone, setPhone] = useState('')
  const [identifier, setIdentifier] = useState('')
  const [password, setPassword] = useState('')
  const [error, setError] = useState('')
  const [busy, setBusy] = useState(false)

  function onSubmit(event: React.FormEvent) {
    event.preventDefault()
    setBusy(true)
    setError('')

    if (mode === 'register' && !email.trim() && !phone.trim()) {
      setError('Enter an email address or phone number.')
      setBusy(false)
      return
    }

    const payload = mode === 'register'
      ? { username: username.trim(), email: email.trim(), phone: phone.trim(), password }
      : { identifier: identifier.trim(), password }

    fetch(`${API}/api/v1/auth/${mode}`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(payload),
    })
      .then(async response => {
        const data = await response.json()
        if (!response.ok) throw new Error(data.error || 'Authentication failed')
        localStorage.setItem('dropx-token', data.token)
        localStorage.setItem('dropx-user', data.username)
        window.location.href = '/dashboard'
      })
      .catch(reason => setError(reason.message))
      .finally(() => setBusy(false))
  }

  return <div className="auth-page">
    <Link className="brand auth-brand" to="/"><span className="brand-mark">D</span><span>DropX</span></Link>
    <form className="auth-card" onSubmit={onSubmit}>
      <div className="eyebrow">Welcome to DropX</div>
      <h1>{mode === 'login' ? 'Sign in' : 'Create your account'}</h1>

      {mode === 'register' ? <>
        <label>Username<input value={username} onChange={event => setUsername(event.target.value)} placeholder="Choose a username" autoComplete="username" minLength={3} required /></label>
        <label>Email address<input value={email} onChange={event => setEmail(event.target.value)} placeholder="name@example.com" autoComplete="email" type="email" /></label>
        <label>Phone number<input value={phone} onChange={event => setPhone(event.target.value)} placeholder="+1 555 000 0000" autoComplete="tel" type="tel" /></label>
        <small className="field-help">Provide at least one: email or phone number.</small>
        <label>Password<input value={password} onChange={event => setPassword(event.target.value)} placeholder="At least 8 characters" autoComplete="new-password" type="password" minLength={8} required /></label>
      </> : <>
        <label>Username, email, or phone<input value={identifier} onChange={event => setIdentifier(event.target.value)} placeholder="Enter your sign-in identifier" autoComplete="username" required /></label>
        <label>Password<input value={password} onChange={event => setPassword(event.target.value)} placeholder="Enter your password" autoComplete="current-password" type="password" required /></label>
      </>}

      {error && <div className="error-message" role="alert">{error}</div>}
      <button className="primary" disabled={busy}>{busy ? 'Please wait…' : mode === 'login' ? 'Sign in' : 'Create account'}</button>
      <p>{mode === 'login' ? 'New here?' : 'Already registered?'} <Link to={mode === 'login' ? '/register' : '/login'}>{mode === 'login' ? 'Create account' : 'Sign in'}</Link></p>
    </form>
  </div>
}

function Dashboard() {
  const [files, setFiles] = useState<FileItem[]>([])
  const [uploadProgress, setUploadProgress] = useState<Record<string, number>>({})
  const [message, setMessage] = useState('')
  const [dragging, setDragging] = useState(false)
  const [expiration, setExpiration] = useState('24h')
  const [shareLink, setShareLink] = useState('')
  const [search, setSearch] = useState('')
  const [selectedFile, setSelectedFile] = useState<FileItem | null>(null)

  async function loadFiles() {
    const response = await fetch(`${API}/api/v1/files`)
    if (response.ok) setFiles(await response.json())
  }
  useEffect(() => { loadFiles() }, [])

  function uploadFile(file: File) {
    return new Promise<boolean>((resolve) => {
      const xhr = new XMLHttpRequest()
      const form = new FormData()
      form.append('file', file)
      form.append('expiration', expiration)
      xhr.open('POST', `${API}/api/v1/files/upload`)
      xhr.upload.onprogress = event => {
        if (event.lengthComputable) {
          setUploadProgress(current => ({ ...current, [file.name]: Math.round((event.loaded / event.total) * 100) }))
        }
      }
      xhr.onload = () => resolve(xhr.status >= 200 && xhr.status < 300)
      xhr.onerror = () => resolve(false)
      xhr.send(form)
    })
  }

  async function uploadFiles(selected: FileList | null) {
    if (!selected?.length) return
    let failed = 0
    for (const file of Array.from(selected)) {
      setUploadProgress(current => ({ ...current, [file.name]: 0 }))
      if (!(await uploadFile(file))) failed += 1
    }
    await loadFiles()
    setMessage(failed ? `${failed} upload${failed === 1 ? '' : 's'} failed` : 'Upload complete')
  }

  async function createShare(fileId: string) {
    const response = await fetch(`${API}/api/v1/files/${fileId}/shares`, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ permission: 'download', expiration }) })
    if (!response.ok) { setMessage('Unable to create share'); return }
    const data = await response.json()
    const link = `${window.location.origin}/share/${data.token}`
    setShareLink(link)
    setMessage('Share link ready')
  }

  async function copyShareLink() {
    if (!shareLink) return
    await navigator.clipboard?.writeText(shareLink)
    setMessage('Share link copied')
  }

  const username = localStorage.getItem('dropx-user') || 'there'
  const totalSize = files.reduce((total, file) => total + file.size_bytes, 0)
  const expiringSoon = files.filter(file => {
    const remaining = new Date(file.expires_at).getTime() - Date.now()
    return remaining > 0 && remaining <= 24 * 60 * 60 * 1000
  }).length
  const visibleFiles = files.filter(file => file.original_name.toLowerCase().includes(search.toLowerCase()))

  return <Shell>
    <header className="page-header dashboard-header">
      <div><p className="overline">Temporary workspace</p><h1>Good morning, {username}</h1></div>
      <div className="header-actions">
        <label className="dashboard-search"><Search size={16}/><input value={search} onChange={event => setSearch(event.target.value)} placeholder="Search files" /></label>
        <label className="primary small dashboard-upload-button">Share files<UploadCloud size={17}/><input type="file" multiple onChange={event => uploadFiles(event.target.files)} hidden /></label>
      </div>
    </header>

    <section className="dashboard-summary" aria-label="Workspace summary">
      <article className="summary-card"><span className="summary-icon coral"><FolderUp size={19}/></span><div><small>Active files</small><strong>{files.length}</strong></div></article>
      <article className="summary-card"><span className="summary-icon teal"><Clock3 size={19}/></span><div><small>Expiring soon</small><strong>{expiringSoon}</strong></div></article>
      <article className="summary-card"><span className="summary-icon gold"><Link2 size={19}/></span><div><small>Transfer volume</small><strong>{formatSize(totalSize)}</strong></div></article>
    </section>

    <section className="dashboard-grid">
      <div className={dragging ? 'upload-zone dragging' : 'upload-zone'} onDragOver={event => { event.preventDefault(); setDragging(true) }} onDragLeave={() => setDragging(false)} onDrop={event => { event.preventDefault(); setDragging(false); uploadFiles(event.dataTransfer.files) }}>
        <div className="upload-zone-copy">
          <div className="upload-symbol"><UploadCloud size={23}/></div>
          <div><h2>Drop files to share</h2><p>Images, video, audio, PDFs and documents</p></div>
        </div>
        <div className="upload-zone-controls">
          <label className="expiration-control">Expires<select value={expiration} onChange={event => setExpiration(event.target.value)}><option value="view_once">View once</option><option value="1h">1 hour</option><option value="6h">6 hours</option><option value="24h">24 hours</option><option value="7d">7 days</option></select></label>
          <label className="secondary-button small browse-button">Browse files<input type="file" multiple onChange={event => uploadFiles(event.target.files)} hidden /></label>
        </div>
        {Object.entries(uploadProgress).length > 0 && <div className="upload-progress-list">{Object.entries(uploadProgress).map(([name, progress]) => <div className="upload-progress-row" key={name}><div><span>{name}</span><strong>{progress}%</strong></div><div className="upload-progress"><span style={{ width: `${progress}%` }}/></div></div>)}</div>}
        {message && <div className="dashboard-toast" role="status"><span>{message}</span>{shareLink && <button type="button" onClick={copyShareLink}><Copy size={14}/>Copy link</button>}<button type="button" className="toast-close" onClick={() => { setMessage(''); setShareLink('') }} aria-label="Dismiss"><X size={14}/></button></div>}
      </div>

      <div className="retention-card"><p className="overline">Retention</p><h2>Shared temporarily</h2><p>Every file is removed automatically after its expiry window.</p><div className="retention-orbit"><div><strong>{files.length}</strong><span>active</span></div></div><div className="retention-note"><Clock3 size={15}/><span>Default lifetime: <strong>24 hours</strong></span></div></div>
    </section>

    <section className="recent-section">
      <div className="section-heading"><div><p className="overline">Library</p><h2>Recent files</h2></div><Link to="/shares">View all shares <ArrowRight size={15}/></Link></div>
      {visibleFiles.length === 0 ? <div className="empty-state dashboard-empty"><FolderUp/><h3>{search ? 'No matching files' : 'No files yet'}</h3><p>{search ? 'Try another search term.' : 'Upload a file to create your first temporary share.'}</p></div> : <div className="file-card-grid">{visibleFiles.slice(0,8).map(file => <article className="file-card" key={file.id} onClick={() => setSelectedFile(file)}>
        <div className="file-card-preview">{file.mime_type.startsWith('image/') ? <Image size={26}/> : <FileText size={26}/>}<button type="button" className="file-more" aria-label="More options" onClick={event => { event.stopPropagation(); setSelectedFile(file) }}><MoreHorizontal size={18}/></button></div>
        <div className="file-card-body"><h3 title={file.original_name}>{file.original_name}</h3><div className="file-card-meta"><span>{formatSize(file.size_bytes)}</span><span>{new Date(file.expires_at).toLocaleDateString()}</span></div></div>
        <button type="button" className="file-share-action" onClick={event => { event.stopPropagation(); createShare(file.id) }}><Link2 size={15}/>Share</button>
      </article>)}</div>}
    </section>

    {selectedFile && <div className="file-detail-backdrop" onMouseDown={event => { if(event.target===event.currentTarget)setSelectedFile(null) }}><aside className="file-detail-panel" aria-label="File details"><div className="detail-header"><div><p className="overline">File details</p><h2>{selectedFile.original_name}</h2></div><button type="button" onClick={() => setSelectedFile(null)} aria-label="Close"><X size={18}/></button></div><div className="detail-preview">{selectedFile.mime_type.startsWith('image/') ? <Image size={42}/> : <FileText size={42}/>}</div><dl className="detail-list"><div><dt>Size</dt><dd>{formatSize(selectedFile.size_bytes)}</dd></div><div><dt>Expires</dt><dd>{new Date(selectedFile.expires_at).toLocaleString()}</dd></div><div><dt>Type</dt><dd>{selectedFile.mime_type}</dd></div><div><dt>Status</dt><dd><span className="status-badge">Active</span></dd></div></dl><div className="detail-actions"><button type="button" className="primary" onClick={() => createShare(selectedFile.id)}><Link2 size={16}/>Create share</button><a className="secondary-button" href={`${API}/api/v1/files/${selectedFile.id}/download`}><Download size={16}/>Download</a></div></aside></div>}
  </Shell>
}

function UploadPage() { return <Shell><DashboardUpload /></Shell> }
function DashboardUpload() { return <Dashboard /> }

function SimplePage({ title, copy }: { title: string; copy: string }) {
  return <SidebarPage title={title} emptyTitle={copy} Shell={Shell} />
}

function PublicShare() {
  const { token } = useParams()
  const [file, setFile] = useState<any>(null)
  const [error, setError] = useState('')
  useEffect(() => { fetch(`${API}/api/v1/public/shares/${token}`).then(async response => { const data = await response.json(); if (!response.ok) throw new Error(data.error || 'Share unavailable'); setFile(data); try { const received=JSON.parse(localStorage.getItem('dropx-received')||'[]'); received.unshift({name:data.original_name,size:data.size_bytes,mime:data.mime_type,expires:data.expires_at,opened:new Date().toISOString()}); localStorage.setItem('dropx-received',JSON.stringify(received.slice(0,50))) } catch {} }).catch(reason => setError(reason.message)) }, [token])
  if (error) return <div className="share-page"><div className="share-card expired"><Clock3/><h1>Share unavailable</h1><p>{error}</p><Link className="primary small" to="/">Back to DropX</Link></div></div>
  if (!file) return <div className="share-page"><div className="share-card"><p>Validating secure link…</p></div></div>

  const streamUrl = `${API}/api/v1/public/shares/${token}/stream`
  const downloadUrl = `${API}/api/v1/public/shares/${token}/download`
  const mime = file.mime_type || ''
  return <div className="share-page"><div className="share-card preview-card">
    <p className="overline">Shared with you</p><h1>{file.original_name}</h1>
    {mime.startsWith('image/') && <img className="media-preview" src={streamUrl} alt={file.original_name}/>} 
    {mime.startsWith('video/') && <video className="media-preview" src={streamUrl} controls preload="metadata"/>}
    {mime.startsWith('audio/') && <audio className="media-preview audio-preview" src={streamUrl} controls preload="metadata"/>}
    {mime==='application/pdf' && <iframe className="pdf-preview" src={streamUrl} title={file.original_name}/>} 
    {!mime.startsWith('image/') && !mime.startsWith('video/') && !mime.startsWith('audio/') && mime!== 'application/pdf' && <div className="file-icon large"><FileText/></div>}
    <p>{formatSize(file.size_bytes)} · Expires {new Date(file.expires_at).toLocaleString()}</p>
    <a className="primary" href={downloadUrl}><Download size={18}/>Download file</a>
  </div></div>
}

function NotFound() { return <div className="auth-page"><div className="auth-card"><h1>404</h1><p>That page could not be found.</p><Link className="primary" to="/">Go home</Link></div></div> }

export default function App() {
  return <BrowserRouter><Routes>
    <Route path="/" element={<Landing />} />
    <Route path="/login" element={<AuthPage mode="login" />} />
    <Route path="/register" element={<AuthPage mode="register" />} />
    <Route path="/dashboard" element={<Dashboard />} />
    <Route path="/upload" element={<UploadPage />} />
    <Route path="/shares" element={<SimplePage title="My Shares" copy="No active shares" />} />
    <Route path="/received" element={<SimplePage title="Received Files" copy="No received files" />} />
    <Route path="/contacts" element={<SimplePage title="Contacts" copy="Your contact list is empty" />} />
    <Route path="/activity" element={<SimplePage title="Activity" copy="No recent activity" />} />
    <Route path="/settings" element={<SimplePage title="Settings" copy="Account settings" />} />
    <Route path="/share/:token" element={<PublicShare />} />
    <Route path="*" element={<NotFound />} />
  </Routes></BrowserRouter>
}
