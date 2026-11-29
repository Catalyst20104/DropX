import { useEffect, useState, type ReactNode } from 'react'
import { Link } from 'react-router-dom'
import { Activity, FileText, FolderUp, UploadCloud } from 'lucide-react'

const API = import.meta.env.VITE_API_URL || ''

function formatSize(bytes:number){if(bytes<1024)return `${bytes} B`;if(bytes<1024*1024)return `${(bytes/1024).toFixed(1)} KB`;return `${(bytes/1024/1024).toFixed(1)} MB`}

export function SidebarPage({title,emptyTitle,Shell}:{title:string;emptyTitle:string;Shell:({children}:{children:ReactNode})=>ReactNode}){
  const [items,setItems]=useState<any[]>([])
  const [loading,setLoading]=useState(true)

  useEffect(()=>{
    if(title==='Received Files'){
      try{setItems(JSON.parse(localStorage.getItem('dropx-received')||'[]'))}catch{setItems([])}
      setLoading(false);return
    }
    if(title==='Settings'){setLoading(false);return}
    const endpoint=title==='My Shares'?'/api/v1/shares':title==='Contacts'?'/api/v1/contacts':title==='Activity'?'/api/v1/activity':''
    if(!endpoint){setLoading(false);return}
    fetch(`${API}${endpoint}`).then(response=>response.ok?response.json():[]).then(data=>setItems(Array.isArray(data)?data:[])).finally(()=>setLoading(false))
  },[title])

  async function revoke(id:string){await fetch(`${API}/api/v1/shares/${id}`,{method:'DELETE'});setItems(current=>current.map(item=>item.id===id?{...item,revoked_at:new Date().toISOString()}:item))}

  async function addContact(event:React.FormEvent<HTMLFormElement>){
    event.preventDefault();const form=new FormData(event.currentTarget)
    const response=await fetch(`${API}/api/v1/contacts`,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({name:form.get('name'),identifier:form.get('identifier')})})
    if(response.ok){const contact=await response.json();setItems(current=>[contact,...current]);event.currentTarget.reset()}
  }

  if(title==='Settings'){
    const theme=localStorage.getItem('dropx-theme')||'light'
    return <Shell><header className="page-header"><div><p className="overline">DropX workspace</p><h1>Settings</h1></div></header><section className="settings-grid"><div className="settings-card"><h2>Appearance</h2><p>Choose the interface theme.</p><div className="theme-options"><button className={theme==='light'?'selected':''} onClick={()=>{document.documentElement.dataset.theme='light';localStorage.setItem('dropx-theme','light');window.location.reload()}}>Light</button><button className={theme==='dark'?'selected':''} onClick={()=>{document.documentElement.dataset.theme='dark';localStorage.setItem('dropx-theme','dark');window.location.reload()}}>Dark</button></div></div><div className="settings-card"><h2>Session</h2><p>Signed in as <strong>{localStorage.getItem('dropx-user')||'Guest'}</strong></p><button className="secondary-button" onClick={()=>{localStorage.clear();window.location.href='/login'}}>Sign out</button></div></section></Shell>
  }

  return <Shell>
    <header className="page-header"><div><p className="overline">DropX workspace</p><h1>{title}</h1></div>{title==='My Shares'&&<Link className="primary small" to="/dashboard"><UploadCloud size={16}/>New share</Link>}</header>
    <section className="content-section">
      {loading?<div className="empty-state"><p>Loading…</p></div>:items.length===0?<div className="empty-state large"><FolderUp/><h3>{emptyTitle}</h3><p>{title==='Received Files'?'Open a share link and it will appear here.':'Use DropX to create activity and data.'}</p></div>:title==='My Shares'?<div className="file-table">{items.map((item:any)=><div className="file-row" key={item.id}><div className="file-icon"><FileText/></div><div className="file-name"><strong>{item.original_name}</strong><span>{formatSize(item.size_bytes)} · expires {new Date(item.expires_at).toLocaleString()}</span></div><div className="share-row-actions"><span className={item.revoked_at?'status-badge revoked':'status-badge'}>{item.revoked_at?'Revoked':'Active'}</span><button className="secondary-button small" disabled={Boolean(item.revoked_at)} onClick={()=>revoke(item.id)}>Revoke</button></div></div>)}</div>:title==='Contacts'?<div className="contact-layout"><form className="contact-form" onSubmit={addContact}><h2>Add contact</h2><label>Name<input id="contact-name" name="name" placeholder="Alex Morgan" required/></label><label>Email or phone<input name="identifier" placeholder="alex@example.com" required/></label><button className="primary small" type="submit">Add contact</button></form><div className="contact-list">{items.map((item:any)=><div className="contact-row" key={item.id}><div className="avatar">{item.name.slice(0,1).toUpperCase()}</div><div><strong>{item.name}</strong><span>{item.identifier}</span></div></div>)}</div></div>:title==='Activity'?<div className="activity-list">{items.map((item:any,index:number)=><div className="activity-row" key={index}><div className="activity-icon"><Activity/></div><div><strong>{item.title}</strong><span>{new Date(item.created_at).toLocaleString()}</span></div></div>)}</div>:<div className="file-table">{items.map((item:any,index:number)=><div className="file-row" key={index}><div className="file-icon"><FileText/></div><div className="file-name"><strong>{item.name||item.original_name}</strong><span>{item.identifier||formatSize(item.size||0)}</span></div></div>)}</div>}
    </section>
  </Shell>
}
