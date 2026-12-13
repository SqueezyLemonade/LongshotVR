// Build a double-sided copper relief from the supplied transparent emblem.
;(async function () {
  const root = document.querySelector('.seal')
  const original = root.querySelector('img')
  const canvas = root.querySelector('canvas')
  const gl = canvas.getContext('webgl2', {alpha:true, antialias:true})
  if (!gl) return

  // Browsers may block GPU texture uploads from local file origins.
  const image = new Image()
  if (location.protocol === 'file:') {
    const script = document.createElement('script')
    script.src = 'assets/local-texture.js'
    await new Promise((resolve,reject) => {
      script.onload = resolve
      script.onerror = reject
      document.head.append(script)
    })
    image.src = script.texture
    script.remove()
  } else image.src = original.src
  await image.decode()

  const vertex = `#version 300 es
  in vec3 point;
  in vec3 normal;
  uniform vec2 angle;
  out vec3 n;
  out vec3 world;
  out float faceWeight;
  out vec2 trimUV;
  out vec2 uv;
  void main(){
    vec2 c = cos(angle), s = sin(angle);
    mat3 yaw = mat3(c.x,0.,-s.x, 0.,1.,0., s.x,0.,c.x);
    mat3 pitch = mat3(1.,0.,0., 0.,c.y,s.y, 0.,-s.y,c.y);
    mat3 rotation = pitch*yaw;
    // Center the tip and handle around the spin axis, leaving texture coordinates intact.
    world = rotation*(point - vec3(.07852,.07852,0.));
    // Blend the bevel into the wall with a common normal and material.
    float slope = length(normal.xy);
    faceWeight = abs(normal.z);
    vec2 outward = normal.xy/max(slope,.0001);
    n = rotation*normal;
    uv = point.xy*vec2(.5,-.5)+.5;
    // Extend a strip just inside the opaque artwork around each contour.
    trimUV = uv - outward*vec2(.005,-.005);
    gl_Position = vec4(world.xy*.79,-world.z*.45,1.-world.z/6.);
  }`
  const fragment = `#version 300 es
  precision highp float;
  in vec3 n;
  in vec3 world;
  in float faceWeight;
  in vec2 trimUV;
  in vec2 uv;
  uniform sampler2D copper;
  out vec4 pixel;
  void main(){
    vec3 N = normalize(n);
    vec3 eye = normalize(vec3(0.,0.,6.)-world);
    vec3 light = normalize(vec3(-.48,.75,.8));
    vec3 refl = reflect(-eye,N);
    vec4 tex = texture(copper,uv);
    vec2 tangent = normalize(vec2(uv.y-trimUV.y,trimUV.x-uv.x)+vec2(.00001))*0.009;
    vec4 edge = .5*textureLod(copper,trimUV,3.6)
              + .25*textureLod(copper,trimUV+tangent,3.6)
              + .25*textureLod(copper,trimUV-tangent,3.6);
    vec3 trim = mix(vec3(.14,.064,.024),clamp(edge.rgb,vec3(.08,.035,.01),vec3(.235,.11,.05)),.6);
    vec3 base = mix(trim,tex.rgb,faceWeight*smoothstep(.6,.98,tex.a));
    float key = max(0.,dot(N,light));
    float rim = pow(1.-clamp(abs(dot(N,eye)),0.,1.),3.);
    float strip = pow(max(0.,dot(refl,normalize(vec3(.65,.32,.8)))),18.);
    float glint = pow(max(0.,dot(refl,light)),28.);
    float shine = (.31*rim+.24*strip+.30*glint)*mix(.09,1.,faceWeight);
    vec3 rgb = base*(.86+.36*key)+vec3(1.,.64,.36)*shine;
    pixel = vec4(rgb,1.);
  }`

  function shader(type,src) {
    const part = gl.createShader(type)
    gl.shaderSource(part,src)
    gl.compileShader(part)
    if (!gl.getShaderParameter(part,gl.COMPILE_STATUS)) throw Error(gl.getShaderInfoLog(part))
    return part
  }
  const program = gl.createProgram()
  gl.attachShader(program,shader(gl.VERTEX_SHADER,vertex))
  gl.attachShader(program,shader(gl.FRAGMENT_SHADER,fragment))
  gl.linkProgram(program)
  if (!gl.getProgramParameter(program,gl.LINK_STATUS)) throw Error(gl.getProgramInfoLog(program))
  gl.useProgram(program)
  const angle = gl.getUniformLocation(program,'angle')
  gl.bindTexture(gl.TEXTURE_2D,gl.createTexture())
  gl.texImage2D(gl.TEXTURE_2D,0,gl.RGBA,gl.RGBA,gl.UNSIGNED_BYTE,image)
  gl.generateMipmap(gl.TEXTURE_2D)
  gl.enable(gl.DEPTH_TEST)

  const mesh = relief(image)
  gl.bindBuffer(gl.ARRAY_BUFFER,gl.createBuffer())
  gl.bufferData(gl.ARRAY_BUFFER,mesh.vertices,gl.STATIC_DRAW)
  for (const [name,offset] of [['point',0],['normal',12]]) {
    const attr = gl.getAttribLocation(program,name)
    gl.enableVertexAttribArray(attr)
    gl.vertexAttribPointer(attr,3,gl.FLOAT,false,24,offset)
  }
  gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER,gl.createBuffer())
  gl.bufferData(gl.ELEMENT_ARRAY_BUFFER,mesh.indices,gl.STATIC_DRAW)

  const motion = matchMedia('(prefers-reduced-motion: no-preference)')
  let yaw=0, pitch=0, drag=null, animation=0
  let spinFrame=0, lastTime=0, visible=false
  const arc=25*Math.PI/180, rate=2*Math.PI/32
  let phase=0, coasting=false, offset=0
  const wrap=x=>Math.atan2(Math.sin(x),Math.cos(x))
  const clampPitch=value=>Math.max(-1.45,Math.min(1.45,value))
  let vx=0, vy=0, paused=false
  function spin(now){
    if(!lastTime) lastTime=now
    const moving=coasting || Math.abs(offset)+Math.abs(vx)+Math.abs(vy)+Math.abs(pitch)>.02
    if(moving || now-lastTime>=32){
      const dt=Math.min(now-lastTime,100)/1000
      if(coasting){
        const decay=Math.exp(-dt/1.15)
        yaw+=vx*1.15*(1-decay)
        vx*=decay
        if(Math.abs(vx)<.65){
          // Rejoin the nearest front-facing arc without reversing a fast flick.
          coasting=false
          yaw=wrap(yaw)
          phase=-Math.asin(Math.max(-1,Math.min(1,yaw/arc)))
          if(vx>0) phase=Math.PI-phase
          offset=yaw+arc*Math.sin(phase)
          vx+=arc*rate*Math.cos(phase)
        }
      }else{
        phase+=rate*dt
        const slope=vx+2*offset, damp=Math.exp(-2*dt)
        offset=(offset+slope*dt)*damp
        vx=(vx-2*slope*dt)*damp
        yaw=-arc*Math.sin(phase)+offset
      }
      // A critically damped spring gently levels the emblem after vertical drags.
      const slope=vy+2*pitch, damp=Math.exp(-2*dt)
      pitch=clampPitch((pitch+slope*dt)*damp)
      vy=Math.abs(pitch)>=1.45 ? 0 : (vy-2*slope*dt)*damp
      lastTime=now
      draw()
    }
    spinFrame=requestAnimationFrame(spin)
  }
  function syncSpin(){
    cancelAnimationFrame(spinFrame)
    lastTime=0
    if(visible && !document.hidden && motion.matches && !canvas.hidden &&
       !drag && !animation && !paused) spinFrame=requestAnimationFrame(spin)
  }
  function draw() {
    gl.clear(gl.COLOR_BUFFER_BIT|gl.DEPTH_BUFFER_BIT)
    gl.uniform2f(angle,yaw,pitch)
    gl.drawElements(gl.TRIANGLES,mesh.indices.length,gl.UNSIGNED_INT,0)
  }
  function resize(){
    const size = Math.min(1400, Math.ceil(root.clientWidth*.9*Math.max(2,devicePixelRatio)))
    canvas.width=canvas.height=size
    gl.viewport(0,0,size,size)
    draw()
  }
  function stop(){
    cancelAnimationFrame(animation)
    animation=0
  }
  function turn(x,y){
    yaw=x
    pitch=clampPitch(y)
    syncSpin()
    draw()
  }
  function home(){
    stop()
    drag=null
    paused=false
    coasting=false
    phase=offset=vx=0
    vy=0
    canvas.focus({preventScroll:true})
    const x=Math.atan2(Math.sin(yaw),Math.cos(yaw)), y=pitch, start=performance.now()
    function step(now){
      const left=motion.matches ? Math.max(0,1-(now-start)/460)**3 : 0
      yaw=x*left
      pitch=y*left
      draw()
      animation=left ? requestAnimationFrame(step) : 0
      syncSpin()
    }
    step(start)
  }
  canvas.addEventListener('pointerdown',e=>{
    if(!e.isPrimary || e.button!==0) return
    stop()
    canvas.setPointerCapture(e.pointerId)
    drag={id:e.pointerId,x:e.clientX,y:e.clientY,time:e.timeStamp,vx:0,vy:0,moved:false}
    syncSpin()
  })
  canvas.addEventListener('pointermove',e=>{
    if(drag?.id!==e.pointerId) return
    const scale=4.5/canvas.clientWidth
    const dx=(e.clientX-drag.x)*scale, dy=(e.clientY-drag.y)*scale
    if(!dx && !dy) return
    const dt=Math.max(1,e.timeStamp-drag.time)/1000
    const weight=1-Math.exp(-dt/.045)
    drag.vx+=(dx/dt-drag.vx)*weight
    drag.vy+=(dy/dt-drag.vy)*weight
    Object.assign(drag,{x:e.clientX,y:e.clientY,time:e.timeStamp,moved:true})
    turn(yaw+dx,pitch+dy)
  })
  function release(e){
    if(drag?.id!==e.pointerId) return
    // Holding still before release cancels the flick.
    const age=Math.max(0,e.timeStamp-drag.time-16)
    const gain=e.type==='pointerup' && motion.matches ? Math.exp(-age/38) : 0
    vx=drag.moved ? Math.max(-8,Math.min(8,drag.vx*gain)) : 0
    coasting=true
    vy=Math.max(-4,Math.min(4,drag.vy*gain))
    paused=false
    drag=null
    syncSpin()
  }
  for(const event of ['pointerup','pointercancel','lostpointercapture'])
    canvas.addEventListener(event,release)
  canvas.addEventListener('keydown',e=>{
    if(e.key==='Home'){e.preventDefault();home();return}
    const move={ArrowLeft:[-1,0],ArrowRight:[1,0],ArrowUp:[0,-1],ArrowDown:[0,1]}[e.key]
    if(!move) return
    e.preventDefault()
    stop()
    paused=true
    turn(yaw+move[0]*.22,pitch+move[1]*.22)
  })
  canvas.addEventListener('webglcontextlost',()=>{
    stop()
    canvas.hidden=true
    syncSpin()
    original.hidden=false
  })
  resize()
  if(gl.getError()!==gl.NO_ERROR) return
  new ResizeObserver(resize).observe(root)
  original.hidden=true
  canvas.hidden=false
  motion.addEventListener('change',syncSpin)
  document.addEventListener('visibilitychange',syncSpin)
  new IntersectionObserver(([entry])=>{
    visible=entry.isIntersecting
    syncSpin()
  }).observe(canvas)
})().catch(error=>console.warn('Using static emblem',error))

function relief(image){
  // Sample a height field, then clip its triangles against the silhouette.
  const size=257, last=size-1, unit=2/last
  const source=document.createElement('canvas')
  source.width=source.height=size
  const ctx=source.getContext('2d')
  ctx.imageSmoothingQuality='high'
  ctx.drawImage(image,0,0,size,size)
  const data=ctx.getImageData(0,0,size,size).data
  const points=[], vertices=[], indices=[]
  const ridgeAt=(x,y)=>Math.exp(-(((x-y)/(unit*38))**2))
  const count=size*size
  const mask=new Float32Array(count), raised=new Float32Array(count)
  const temp=new Float32Array(count)
  // The artwork supplies the finish. Build elevations from broad regions
  // instead of turning every painted highlight and scratch into a bump.
  function smooth(field, passes){
    for(let pass=0;pass<passes;pass++){
      for(let i=1;i<count-1;i++)
        temp[i]=(field[i-1]+2*field[i]+field[i+1])*.25
      for(let i=size;i<count-size;i++)
        field[i]=(temp[i-size]+2*temp[i]+temp[i+size])*.25
    }
  }
  for(let i=0;i<count;i++){
    mask[i]=data[4*i+3]/255
    raised[i]=mask[i]*Math.max(0,Math.min(1,(data[4*i]-84)/52))
  }
  smooth(mask,6)
  smooth(raised,42)
  const contour=.59
  for(let i=0;i<count;i++){
    const x=i%size,y=Math.floor(i/size)
    const ridge=ridgeAt(x*unit-1,1-y*unit)
    const a=mask[i]-contour
    // A rounded shoulder joins the face to the vertical wall.
    const t=a/(1-contour)
    // Extend the slope beyond the cut for continuous normals at the rim.
    const bevel=t*(1.24-.24*t)
    const z=.038+.012*ridge+bevel*(.025+.042*raised[i]+.016*ridge)
    points.push({x:x*unit-1,y:1-y*unit,a,z})
  }
  for(let i=size;i<count-size;i++){
    const p=points[i]
    p.nx=(points[i-1].z-points[i+1].z)/(2*unit)
    p.ny=(points[i+size].z-points[i-size].z)/(2*unit)
    // Shared gradient normals make the perimeter continuous across triangles.
    p.wx=mask[i-1]-mask[i+1]
    p.wy=mask[i+size]-mask[i-size]
  }
  function face(p){
    if(p.index===undefined){
      p.index=vertices.length/6
      // At the silhouette both surfaces share the same trim and normal.
      const weight=Math.min(1,p.a/.25)
      const nx=p.wx+(p.nx-p.wx)*weight, ny=p.wy+(p.ny-p.wy)*weight
      vertices.push(p.x,p.y,p.z,nx,ny,weight, p.x,p.y,-p.z,nx,ny,-weight)
    }
    return p.index
  }
  function triangle(a,b,c){
    const i=face(a),j=face(b),k=face(c)
    indices.push(i,j,k,k+1,j+1,i+1)
  }
  function clip(a,b,c){
    if(a.a<0&&b.a<0&&c.a<0)return
    if(a.a>=0&&b.a>=0&&c.a>=0){triangle(a,b,c);return}
    const polygon=[], edge=[]
    for(const [p,q] of [[a,b],[b,c],[c,a]]){
      if(p.a>=0) polygon.push(p)
      if((p.a>=0)===(q.a>=0))continue
      const t=p.a/(p.a-q.a)
      const r={a:0,x:p.x+(q.x-p.x)*t,y:p.y+(q.y-p.y)*t,z:p.z+(q.z-p.z)*t,
        nx:p.nx+(q.nx-p.nx)*t,ny:p.ny+(q.ny-p.ny)*t,
        wx:p.wx+(q.wx-p.wx)*t,wy:p.wy+(q.wy-p.wy)*t}
      r.z=.038+.012*ridgeAt(r.x,r.y)
      polygon.push(r)
      edge[p.a>=0?0:1]=r
    }
    triangle(polygon[0],polygon[1],polygon[2])
    if(polygon.length===4) triangle(polygon[0],polygon[2],polygon[3])
    // Join front and back at the shared rim.
    const i=vertices.length/6
    for(const p of edge)vertices.push(p.x,p.y,p.z,p.wx,p.wy,0, p.x,p.y,-p.z,p.wx,p.wy,0)
    indices.push(i,i+1,i+2,i+2,i+1,i+3)
  }
  for(let y=0;y<last;y++)for(let x=0;x<last;x++){
    const i=y*size+x
    clip(points[i],points[i+size],points[i+1])
    clip(points[i+1],points[i+size],points[i+size+1])
  }
  return {vertices:new Float32Array(vertices),indices:new Uint32Array(indices)}
}
