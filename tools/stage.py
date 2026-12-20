"""Bake the supplied static Three.js sets and the hinged lid into Vita atlases."""
import base64
import shutil
from pathlib import Path
from playwright.sync_api import sync_playwright

root = Path.cwd()
out = root / "build/assets"
src = (root / "index.html").read_text()
src = src.replace("window.__bp = {", "window.__bp = {SPLAT,pickScissors,setScissors,get tool(){return SCI},scene,renderer,canvas,floor,sky,buildBoard,STAIN_TEX,BLOB,pieceTopTexture,PALETTE,fleshColors,stainColor,")
src = src.replace("canvas, antialias: true", "canvas, alpha:true, antialias:true")
with sync_playwright() as pw:
    browser = pw.chromium.launch(executable_path=shutil.which("chromium"),
        args=["--enable-unsafe-swiftshader", "--use-angle=swiftshader", "--disable-background-networking"])
    p = browser.new_page(viewport={"width":960, "height":544}, locale="en-US")
    def local(route):
        url = route.request.url
        if url == (root/"index.html").as_uri():
            route.fulfill(body=src, content_type="text/html")
        elif url.startswith(root.as_uri()+"/"):
            route.continue_()
        else:
            route.abort()
    p.route("**/*", local)
    p.goto((root/"index.html").as_uri())
    p.wait_for_function("!!window.__bp")
    data = p.evaluate("""()=>{
      const {scene,renderer,canvas,floor,sky,buildBoard,G,BOARD,BIN,manual,setupLevel,setCam,render}=__bp;
      manual(true);
      function target(w,h){
        const c=document.createElement('canvas');c.width=w;c.height=h;
        return c.getContext('2d');
      }
      const tray=target(1920,1770), bin=target(1440,1200);
      setupLevel(1);
      for(const m of scene.children)
        m.visible=m.isLight || m.isCamera || [sky,floor,BOARD.group].includes(m);
      setCam(G.camGame);
      for(let i=0;i<4;i++){
        buildBoard(i+4);render();
        tray.drawImage(canvas,960*(i%2),430*(i>>1),960,430);
      }
      // Overhead textures for the moving camera. Sample the square centre
      // of the 960 x 430 render at one world size for every board size.
      const ortho=new THREE.OrthographicCamera(-2.6*960/430,2.6*960/430,2.6,-2.6,.01,40);
      ortho.position.set(0,12,0);ortho.up.set(0,0,-1);ortho.lookAt(0,0,0);
      for(let i=0;i<4;i++){
        buildBoard(i+4);renderer.render(scene,ortho);
        tray.drawImage(canvas,265,0,430,430,i*480,1290,480,480);
      }
      BOARD.group.visible=false;
      render();tray.drawImage(canvas,0,860,960,430);
      setCam(G.camIntro);render();
      tray.filter='blur(3px)';tray.drawImage(canvas,960,860,960,430);
      setCam(G.camGame);sky.visible=floor.visible=false;
      BIN.root.visible=true;renderer.setClearAlpha(0);
      // A second pass of the actual steel shell occludes falling pieces below
      // the front rim. Exclude the interior, sludge and bottom from that pass.
      const innerParts=BIN.body.children.filter(m=>m.material===BIN.innerMat ||
        m===BIN.sludge || m.geometry?.type==='CircleGeometry');
      for(let pass=0;pass<2;pass++){
        for(const m of innerParts)m.visible=!pass;
        for(let i=0;i<12;i++){
          BIN.lidPivot.rotation.x=-1.92*i/11;render();
          bin.drawImage(canvas,648,28,312,395,(i%3+3*pass)*240,Math.floor(i/3)*300,236.96,300);
        }
      }
      const cuts=target(2048,1024), meta=[];
      const copy=(img,x,y,w,h)=>{
        if(img instanceof ImageData)cuts.putImageData(img,x,y);
        else cuts.drawImage(img,x,y,w,h);
      };
      for(let i=0;i<12;i++){
        const T=__bp.meatTex(i);
        copy(T.tex.image,i%4*512,Math.floor(i/4)*256,512,256);
        // Bake diffuse and clearcoat response from the original fine bump
        // map. Larger ridges and highlights move with the mesh on the Vita.
        const ox=i%4*512,oy=Math.floor(i/4)*256;
        const img=cuts.getImageData(ox,oy,512,256),pix=img.data;
        const H=(x,y)=>T.H[Math.min(127,Math.max(0,y))*256+((x+256)%256)];
        for(let y=0;y<256;y++)for(let x=0;x<512;x++){
          const a=x>>1,b=y>>1,o=(y*512+x)*4;
          const dx=3.25*(H(a+1,b)-H(a-1,b)),dy=3.25*(H(a,b+1)-H(a,b-1));
          const inv=1/Math.hypot(dx,dy,1);
          const light=Math.max(0,(.78+.34*dx+.52*dy)*inv);
          const shine=Math.pow(Math.max(0,(.941+.175*dx+.288*dy)*inv),38);
          const occ=Math.max(.56,1+H(a,b)-(H(a-3,b)+H(a+3,b)+H(a,b-3)+H(a,b+3))*.25);
          // Convert the cross section to a red palette independently of the
          // shell colour. Use luminance to keep the vessels and layers visible.
          const lum=(.2126*pix[o]+.7152*pix[o+1]+.0722*pix[o+2])/255;
          const tone=Math.pow(lum,.77), shade=(.31+.78*light)*occ;
          pix[o]   = (48+198*tone)*shade+shine*53;
          pix[o+1] = (5+126*tone*tone)*shade+shine*20;
          pix[o+2] = (13+135*tone*tone)*shade+shine*24;
        }
        cuts.putImageData(img,ox,oy);
        const shape={w:4,h:4,texSeed:i+1,cells:[]};
        const tile=__bp.pieceTopTexture(shape,new THREE.Color(__bp.PALETTE[i]));
        cuts.drawImage(tile.image,i*128,768,128,128);
        const height=[];
        for(let y=0;y<=8;y++)for(let x=0;x<=24;x++)
          height.push(Math.round(255*T.H[Math.min(y*16,127)*256+Math.min(Math.round(x*256/24),255)]));
        meta.push([__bp.fleshColors(i).juice.getHex(),__bp.stainColor(i).getHex(),height,T.vessels,T.bone]);
      }
      __bp.SPLAT.forEach((v,i)=>copy(v.map.image,i*128,896,128,128));
      __bp.STAIN_TEX.forEach((tex,i)=>copy(tex.image,1536+128*i,768,128,128));
      copy(__bp.BLOB.image,1920,768,128,128);
      window.cutMeta=meta;
      // Isolate each original blade, grip and hinge. The native renderer
      // articulates these independently in the plane of the cut.
      const blades=target(896,2048);
      const isolated=new THREE.Scene();for(const m of scene.children)if(m.isLight)isolated.add(m.clone());
      scene.background=null;
      renderer.setPixelRatio(1);
      renderer.setSize(896,512,false);
      const cam=new THREE.OrthographicCamera(-.72,1.03,.25,-.25,.01,20);
      cam.position.set(0,8,0);cam.up.set(0,0,-1);cam.lookAt(0,0,0);
      for(let kind=0;kind<2;kind++){
        __bp.pickScissors(!!kind);
        const g=__bp.tool;isolated.add(g);g.traverse(m=>m.layers.set(0));
        g.visible=true;g.position.set(0,0,0);g.rotation.set(0,0,0);
        g.scale.setScalar(1);__bp.setScissors(0);
        for(let i=0;i<3;i++){
          g.children.forEach((m,j)=>m.visible=i===j);
          cam.top=.5;
          cam.bottom=-.5;cam.updateProjectionMatrix();
          renderer.render(isolated,cam);
          if(i<2){
            blades.drawImage(canvas,0,512*(kind*2+i));
            if(!blades.getImageData(500,512*(kind*2+i)+(i?290:220),1,1).data[3])throw Error("Missing scissor blade");
          }
          else blades.drawImage(canvas,305,192,128,128,740,kind*512,128,128);
        }
        g.visible=false;
      }
      const menu=target(960,430);
      menu.drawImage(tray.canvas,960,860,960,430,0,0,960,430);
      return [tray,bin,cuts,blades,menu].map(g=>g.canvas.toDataURL().split(',')[1])
    }""")
    for name,raw in zip(["stage","steel","cuts","blades","menu"],data):
        (out/(name+".png")).write_bytes(base64.b64decode(raw))
    with (out/"cutmeta.hpp").open("w") as f:
        meta=p.evaluate("window.cutMeta")
        f.write("#pragma once\n")
        for idx,key in enumerate(["juiceColor","stainColor"]):
            f.write("constexpr unsigned "+key+"[]={"+",".join(hex(row[idx]) for row in meta)+"};\n")
        f.write("constexpr unsigned char relief[][225]={\n")
        for row in meta:
            f.write("{"+",".join(str(max(0,min(255,n))) for n in row[2])+"},\n")
        f.write("};\n")
        f.write("constexpr float vessel[][2]={"+",".join("{%s,%s}"%(row[3][0]["u"],row[3][0]["v"]) for row in meta)+"};\n")
        f.write("constexpr float boneProfile[][4]={"+",".join("{%s,%s,%s,%s}"%tuple(row[4][k] for k in ("u","v","ru","rv")) for row in meta)+"};\n")
    browser.close()
