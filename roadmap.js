;(function () {
  const data = window.longshotRoadmap
  if (!data) return
  // One tag per feature. A finished feature shows Done until a setup is chosen,
  // then it shows what is known for that setup instead.
  const LABELS = {
    done: 'Done', works: 'Works', bugs: 'Bugs', no: 'Not working', untested: 'Untested',
    doing: 'In progress', todo: 'Not started'
  }
  const ORDER = Object.keys(LABELS)
  LABELS.wait = 'Needs a decision' // parts only
  const VERDICTS = {works: 'Works', bugs: 'Works, with bugs', no: 'Does not work', untested: 'Untested'}
  const KEYS = ['os', 'runtime', 'headset']
  const storeKey = 'longshotvr.setup.v1'
  const $ = id => document.getElementById(id)
  // A page without the setup picker (Integration) shows Done as Done.
  const hasPicker = !!data.setup && !!$('os')

  function el(tag, cls, text) {
    const node = document.createElement(tag)
    if (cls) node.className = cls
    if (text != null) node.textContent = text
    return node
  }
  function slug(name) {
    return 'area-' + name.toLowerCase().replace(/[^a-z0-9]+/g, '-')
  }
  function setTag(node, kind) {
    node.className = 'state ' + kind
    node.textContent = LABELS[kind]
  }
  function markTag(mark, label) {
    return el('span', 'mark ' + mark, label)
  }

  // A rule names an os, a runtime, a headset, or any mix. The most exact one wins.
  function judge(rules, pick) {
    const hits = (rules || []).filter(rule => KEYS.every(key => !rule[key] || rule[key] === pick[key]))
    if (!hits.length) return null
    const size = rule => KEYS.filter(key => rule[key]).length
    const top = hits.reduce((best, rule) => size(rule) >= size(best) ? rule : best)
    return {mark: top.mark, notes: [...new Set(hits.map(rule => rule.note).filter(Boolean))]}
  }
  function ruleName(rule) {
    return KEYS.map(key => rule[key]).filter(Boolean).join(' · ')
  }

  $('updated').textContent = 'Updated ' +
    new Date(data.asOf + 'T12:00:00').toLocaleDateString('en-US', {dateStyle: 'long'})

  // Areas and rows
  const rows = []
  const sections = []
  const groups = []
  for (const area of data.areas) {
    // Each area is a drop-down, closed at first
    const section = el('details', 'area')
    section.id = slug(area.name)
    const top = el('summary', 'areahead')
    const bar = el('div', 'bar')
    const count = el('span', 'count')
    bar.append(el('h2', null, area.name), count, el('span', 'caret'))
    top.append(bar)
    const inside = el('div', 'areabody')
    section.append(top, inside)
    const fixed = !hasPicker
    const entry = {section, count, fixed, rows: []}

    // An entry with a group name is a drop-down that holds its own features.
    const list = []
    for (const item of area.items) {
      if (!item.group) { list.push([item, null]); continue }
      const box = el('details', 'row group')
      box.open = !!item.open
      const head = el('summary', 'line')
      const title = el('span', 'name')
      title.append(el('strong', null, item.group))
      const groupCount = el('span', 'count')
      head.append(title, groupCount, el('span', 'caret'))
      const body = el('div', 'subs')
      box.append(head, body)
      const group = {section: box, count: groupCount, body, fixed, rows: []}
      groups.push(group)
      list.push([box, null], ...item.items.map(sub => [sub, group]))
    }

    for (const [item, group] of list) {
      if (item instanceof Element) { inside.append(item); continue }
      const open = item.parts || item.issues || item.setups
      const row = el(open ? 'details' : 'div', group ? 'row sub' : 'row')
      const line = el(open ? 'summary' : 'div', 'line')
      const name = el('span', 'name')
      const title = el('strong', null, item.name)
      if (item.ref) title.append(el('small', 'ref', item.ref))
      name.append(title)
      if (item.text) name.append(el('span', null, item.text))
      const state = el('span')
      line.append(name, state, el('span', open ? 'caret' : 'caret none'))
      row.append(line)

      const fit = el('div', 'fit')
      const parts = []
      if (open) {
        const more = el('div', 'more')
        if (item.parts) {
          const group = el('div')
          group.append(el('h3', null, fixed ? 'Steps' : 'Parts'))
          for (const [text, partState] of item.parts) {
            const part = el('div', 'part')
            const partTag = el('span')
            part.append(el('span', null, text), partTag)
            group.append(part)
            parts.push([partState, partTag])
          }
          more.append(group)
        }
        if (item.issues) {
          const group = el('div')
          group.append(el('h3', null, 'Known issues'))
          for (const text of item.issues) group.append(el('div', 'issue', text))
          more.append(group)
        }
        more.append(fit)
        row.append(more)
      }
      ;(group ? group.body : inside).append(row)
      const record = {item, row, state, parts, fit, fixed, kind: item.state}
      rows.push(record)
      entry.rows.push(record)
      if (group) group.rows.push(record)
    }
    $('areas').append(section)
    sections.push(entry)
  }

  // Setup picker
  let pick = {}
  if (hasPicker) try { pick = JSON.parse(localStorage.getItem(storeKey) || '{}') || {} } catch { pick = {} }
  for (const key of hasPicker ? KEYS : []) {
    const select = $(key)
    for (const name of data.setup[key]) select.append(new Option(name, name))
    if (data.setup[key].includes(pick[key])) select.value = pick[key]
    select.onchange = () => {
      pick = Object.fromEntries(KEYS.map(k => [k, $(k).value]))
      try { localStorage.setItem(storeKey, JSON.stringify(pick)) } catch {}
      paint()
    }
  }
  if (hasPicker) pick = Object.fromEntries(KEYS.map(key => [key, $(key).value]))

  for (const rule of hasPicker ? data.tested : []) {
    const line = el('div', 'known-row')
    const text = el('span')
    text.append(el('strong', null, ruleName(rule)))
    if (rule.note) text.append(el('span', null, rule.note))
    line.append(text, markTag(rule.mark, LABELS[rule.mark]))
    $('known').append(line)
  }

  const tally = list => ORDER.map(kind => [kind, list.filter(row => row.kind === kind).length])

  let shown = ''
  function paint() {
    const full = hasPicker && KEYS.every(key => pick[key])
    const base = full ? judge(data.tested, pick) || {mark: 'untested', notes: ['No report for this setup yet.']} : null
    if (hasPicker) {
      const verdict = $('verdict')
      verdict.replaceChildren()
      if (base) {
        verdict.append(markTag(base.mark, VERDICTS[base.mark]), el('p', null, base.notes.join(' ')))
      } else {
        verdict.append(el('p', null, 'Choose all three to see what works for you.'))
      }
    }

    // What a finished feature, or a finished part, shows for this setup
    for (const row of rows) {
      const own = full && !row.fixed ? judge(row.item.setups, pick) : null
      const finished = full && !row.fixed ? (own || base).mark : 'done'
      row.kind = row.item.state === 'done' ? finished : row.item.state
      setTag(row.state, row.kind)
      for (const [partState, partTag] of row.parts) setTag(partTag, partState === 'done' ? finished : partState)
      row.fit.replaceChildren()
      if (own && own.notes.length) {
        row.fit.append(el('h3', null, 'On your setup'), el('div', 'issue', own.notes.join(' ')))
      }
    }

    // Counts for each area and drop-down
    const counts = tally(rows).filter(([, n]) => n)
    for (const entry of [...sections, ...groups]) {
      const tested = entry.rows.filter(row => ['works', 'bugs', 'no'].includes(row.kind)).length
      const done = entry.rows.filter(row => row.kind === 'done').length
      const bySetup = full && !entry.fixed
      entry.count.textContent = (bySetup ? tested : done) + ' of ' + entry.rows.length + (bySetup ? ' tested' : ' done')
    }

    // Filter chips follow the tags on the page
    if (!counts.some(([kind]) => kind === shown)) shown = ''
    $('show').replaceChildren(...[['', 'All'], ...counts.map(([kind]) => [kind, LABELS[kind]])].map(([kind, label]) => {
      const button = el('button', null, label)
      button.type = 'button'
      button.dataset.kind = kind
      button.onclick = () => { shown = kind; filter() }
      return button
    }))
    filter()
  }

  function filter() {
    for (const button of $('show').children) button.setAttribute('aria-pressed', button.dataset.kind === shown)
    for (const row of rows) row.row.hidden = !!shown && row.kind !== shown
    for (const entry of [...sections, ...groups]) entry.section.hidden = entry.rows.every(row => row.row.hidden)
    // A filter opens a drop-down that holds a match
    if (shown) for (const entry of [...sections, ...groups]) if (!entry.section.hidden) entry.section.open = true
  }

  paint()
})()
