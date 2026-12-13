function renderNotes(container,notes){
  container.replaceChildren()
  for(const note of [...notes].sort((a,b)=>b.date.localeCompare(a.date))){
    const entry=document.createElement('div')
    entry.className='entry'
    entry.innerHTML='<div class="date"><time></time><span></span></div><h2></h2><p></p>'
    const time=entry.querySelector('time')
    time.dateTime=note.date
    time.textContent=new Date(note.date+'T12:00:00').toLocaleDateString('en-US',{dateStyle:'long'})
    entry.querySelector('span').textContent=note.tag||''
    entry.querySelector('h2').textContent=note.title
    entry.querySelector('p').textContent=note.text
    for(const file of note.media||[]){
      const figure=document.createElement('figure')
      const video=/\.(mp4|webm)$/i.test(file.name)
      const el=document.createElement(video?'video':'img')
      if(video){
        el.controls=true
        el.playsInline=true
        el.preload='metadata'
        el.setAttribute('aria-label',file.caption||note.title)
      }else{
        el.loading='lazy'
        el.alt=file.caption||note.title
      }
      const caption=document.createElement('figcaption')
      caption.textContent=file.caption||''
      el.onerror=()=>{el.hidden=true;el.style.display='none';caption.textContent='Media unavailable · '+file.name}
      el.src=file.preview||'media/'+encodeURIComponent(file.name)
      figure.append(el,caption)
      entry.append(figure)
    }
    container.append(entry)
  }
}
const timeline=document.querySelector('#timeline')
if(timeline)renderNotes(timeline,window.longshotUpdates.notes)
