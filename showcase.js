const motion = matchMedia('(prefers-reduced-motion: no-preference)')
const modes = [...document.querySelectorAll('#views article')]
const cue = document.querySelector('.scroll-cue')
let frame = 0

function smooth(start, end, value) {
  const t = Math.max(0, Math.min(1, (value - start) / (end - start)))
  return t * t * (3 - 2 * t)
}

function paint() {
  frame = 0
  const height = window.innerHeight
  const bounds = modes.map(mode => mode.getBoundingClientRect())
  // On shorter screens, wait until the cue has come into view.
  const bottom = cue.getBoundingClientRect().bottom
  cue.classList.toggle('faded', window.scrollY > 8 && bottom < height - 56)

  // Use only the visible edge of each row. Tall rows stay clear while reading.
  bounds.forEach(({top, bottom}, i) => {
    const band = Math.min(height * .3, (bottom - top) * .5)
    const drift = smooth(height - band, height, top) - smooth(band, 0, bottom)
    modes[i].style.setProperty('--edge', Math.abs(drift))
  })
}

function schedule() {
  if (!frame) frame = requestAnimationFrame(paint)
}

function layout() {
  cancelAnimationFrame(frame)
  frame = 0
  document.body.classList.toggle('story', motion.matches)
  for (const event of ['scroll', 'resize', 'pageshow']) {
    if (motion.matches) window.addEventListener(event, schedule, {passive:true})
    else window.removeEventListener(event, schedule)
  }
  if (motion.matches) paint()
  else cue.classList.remove('faded')
}

motion.addEventListener('change', layout)
layout()
