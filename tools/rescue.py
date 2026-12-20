"""Capture the supplied bin scenery without the interactive puzzle cast."""
import base64
import shutil
from pathlib import Path
from playwright.sync_api import sync_playwright

root = Path.cwd()
out = root / "build/assets"
src = (root / "index.html").read_text()
src = src.replace("window.__bp = {", "window.__bp = {scene,renderer,canvas,floor,sky,buildBoard,STAIN_TEX,BLOB,pieceTopTexture,PALETTE,fleshColors,stainColor,")
src = src.replace("canvas, antialias: true", "canvas, alpha:true, antialias:true")
with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=shutil.which("chromium"),
        args=["--enable-unsafe-swiftshader", "--use-angle=swiftshader", "--disable-background-networking"])
    p = browser.new_page(viewport={"width":960, "height":544}, locale="en-US")
    def local(route):
        url = route.request.url
        if url == (root/"index.html").as_uri():
            route.fulfill(body=src, content_type="text/html")
        elif url.startswith((root/"bin.js").as_uri()):
            code=(root/"bin.js").read_text().replace('return { calls, ageSurface','return { buildMold, calls, ageSurface')
            route.fulfill(body=code,content_type='application/javascript')
        elif url.startswith(root.as_uri()+"/"):
            route.continue_()
        else:
            route.abort()
    p.route("**/*", local)
    p.add_init_script("Date.now=()=>1780000000000;let seed=17;Math.random=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296)")
    p.goto((root/"index.html").as_uri())
    p.wait_for_function("!!window.__bp")
    p.locator("#startBtn").click(timeout=5000)
    p.evaluate("""()=>{const api=__bp;api.manual(true);api.G.frontier=20;api.setupLevel(20);api.binLevelStart();api.startIntro(true);api.advance(7,30)}""")
    p.wait_for_function('!!__bp.rescue', timeout=30000)
    atlas=p.evaluate("""()=>{
      const {rescue,canvas,renderer,scene,BOARD,G,advance,render}=__bp;
      const a=document.createElement('canvas');a.width=1920;a.height=1155;
      const c=a.getContext('2d');
      if(!rescue.canEnterBin())throw Error('Bin entrance not ready');
      rescue.enterBin();
      const hide=()=>{for(const p of G.pieces){p.m.root.visible=p.m.shadow.visible=false}};
      advance(2.53,100);
      if(!G.rescue)throw Error('Dive did not reach the mould');
      hide();BOARD.group.visible=false;render();
      c.drawImage(canvas,960,0,960,430);
      advance(6,30);hide();BOARD.group.visible=false;render();
      c.drawImage(canvas,0,0,960,430);
      // The first mould retains its actual cut-outs, damaged cells and rails.
      for(const m of scene.children)m.visible=m.isLight||m===BOARD.group;
      renderer.setClearAlpha(0);scene.background=null;render();
      c.drawImage(canvas,152,91,320,320,0,430,320,320);
      for(let i=1;i<6;i++){
        const P=rescue.rescuePuzzle(i+1);
        rescue.buildMold(P.n,P.defects,P.kinds,P.outside,17+i);render();
        c.drawImage(canvas,152,91,320,320,i*320,430,320,320);
      }
      for(let i=0;i<4;i++){
        rescue.buildMold(i+4,[],[],[],17+i);
        const inset=BOARD.group.children.find(m=>m.material?.map?.image?.width===1024&&m.geometry?.type==='PlaneGeometry'&&m.geometry.parameters.width===4);
        c.drawImage(inset.material.map.image,i*190,750,190,190);
      }
      // Feather the rim of the projected floor while the camera is overhead.
      c.drawImage(a,0,0,960,430,0,940,480,215);
      const blend=c.getImageData(0,940,480,215), pixels=blend.data;
      for(let y=0;y<215;y++)for(let x=0;x<480;x++){
        const edge=Math.min(x/60,(479-x)/60,y/36,(214-y)/36,1);
        pixels[(y*480+x)*4+3]=255*edge*edge*(3-2*edge);
      }
      c.putImageData(blend,0,940);
      // Seamless earth material for the live exterior scene.
      const dirt=c.createImageData(512,190), d=dirt.data;
      function hash(x,y){
        let n=Math.imul(x+23,374761393)^Math.imul(y+101,668265263);
        return (Math.imul(n^(n>>>13),1274126177)>>>0)/4294967295;
      }
      function noise(u,v,n){
        const x=u*n,y=v*n,i=Math.floor(x),j=Math.floor(y);
        const a=x-i,b=y-j,s=a*a*(3-2*a),t=b*b*(3-2*b);
        const h=(dx,dy)=>hash((i+dx)%n,(j+dy)%n);
        return (h(0,0)*(1-s)+h(1,0)*s)*(1-t)+(h(0,1)*(1-s)+h(1,1)*s)*t;
      }
      for(let y=0;y<190;y++)for(let x=0;x<512;x++){
        const u=x/512,v=y/190,o=4*(y*512+x);
        let q=.48*noise(u,v,6)+.27*noise(u,v,17)+.15*noise(u,v,43)+.10*hash(x,y);
        const grain=hash(x+101,y+93);
        if(grain>.986)q+=.2;
        if(grain<.025)q-=.16;
        d[o]=69+128*q; d[o+1]=53+113*q; d[o+2]=39+99*q; d[o+3]=255;
      }
      c.putImageData(dirt,768,750);
      return a.toDataURL().split(',')[1];
    }""")
    (out/'rescue.png').write_bytes(base64.b64decode(atlas))
    browser.close()
