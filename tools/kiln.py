"""Sample the browser's original kiln scenery, tile travel and landing cameras."""
import base64
import shutil
import struct
from pathlib import Path

from playwright.sync_api import sync_playwright

root = Path.cwd()
out = root / "build/assets"
out.mkdir(parents=True, exist_ok=True)
html = (root / "index.html").read_text().replace(
    "window.__bp = {", "window.__bp = {scene,renderer,canvas,floor,sky,tick,"
)
game = (root / "bin.js").read_text().replace(
    "return { calls, ageSurface", "return { EDGE, tileSlots, landingCameras, updateLay, updateBeatPhase, glazeAt, calls, ageSurface"
)
with sync_playwright() as pw:
    browser = pw.chromium.launch(
        executable_path=shutil.which("chromium"),
        args=["--enable-unsafe-swiftshader", "--use-angle=swiftshader"],
    )
    page = browser.new_page(viewport={"width": 960, "height": 544}, locale="en-US")

    def serve(route):
        if route.request.url == (root / "index.html").as_uri():
            route.fulfill(body=html, content_type="text/html")
        elif route.request.url.startswith((root / "bin.js").as_uri()):
            route.fulfill(body=game, content_type="application/javascript")
        elif route.request.url.startswith(root.as_uri() + "/"):
            route.continue_()
        else:
            route.abort()

    page.route("**/*", serve)
    page.add_init_script(
        "Date.now=()=>1780000000000;let seed=17;"
        "Math.random=()=>((seed=Math.imul(seed,1664525)+1013904223>>>0)/4294967296)"
    )
    page.goto((root / "index.html").as_uri())
    page.wait_for_function("!!window.__bp")
    page.locator("#startBtn").click()
    page.evaluate("""() => {
      __bp.manual(true); __bp.G.frontier = 20;
      __bp.setupLevel(20); __bp.binLevelStart();
    }""")
    page.wait_for_function("!!__bp.rescue")

    assets = page.evaluate("""() => {
      const api = __bp, {G, scene, renderer, canvas, camera, tick, TOWER} = api;
      const {TILES, EDGE, tileSlots, landingCameras, updateLay, updateBeatPhase, glazeAt} = api.rescue;
      api.setupLevel(1);
      api.startIntro(true);
      for (let i=0; i<420; ++i) tick(1/60);
      api.setCam(G.camGame);
      G.level = 20;
      api.rescue.enterBin();
      function seek(condition, seconds) {
        for (let i = 0; i < seconds * 120 && !condition(); ++i) tick(1/120);
        if (!condition()) throw Error('Missing phase ' + G.rescue?.phase);
      }
      seek(() => G.rescue?.phase === 'play', 12);
      const R = G.rescue;
      R.P.bodies.forEach((b, i) => {
        const pos = b.plan.pos || (b.isPart && b.plan.keep?.[0]);
        if (pos) api.putDown(G.pieces[i], pos, null, true);
      });
      const glimpse = () => [
        ...camera.position.toArray(), ...camera.getWorldDirection(new THREE.Vector3()).toArray(),
        camera.fov,
      ];
      const tile = f => [
        ...f.position.toArray(), f.rotation.x, f.rotation.y, f.rotation.z,
      ];
      seek(() => R.phase === 'pour', 2);
      const pour = [], rise = [];
      for (let count = 0; count < 432 && (R.phase === 'pour' || R.phase === 'rise'); ++count) {
        const z = R.glz, flowing = !!z.stream?.visible;
        const table = R.phase === 'pour' ? pour : rise;
        const data = [...glimpse(), ...(R.tile ? tile(R.tile) : [0,0,0,0,0,0]), flowing ? 1 : 0];
        for (let j = 0; j <= 12; ++j)
          for (let i = 0; i <= 12; ++i)
            data.push(glazeAt(z, i / 3 - 2, j / 3 - 2));
        for (let row = 0; row <= 48; row += 4)
          for (let corner = 0; corner < 16; corner += 4) {
            const i = row * 17 + corner;
            if (flowing) {
              const pos = z.sGeo.attributes.position;
              data.push(pos.getX(i), pos.getY(i), pos.getZ(i));
            } else data.push(0,0,0);
          }
        table.push(data);
        for (let i = 0; i < 5; ++i) tick(1/120);
      }
      if (R.phase !== 'fly') throw Error('The original pour did not reach the flight');
      const cols = 8, w = 256, h = 116;
      const flightCount = 94, kilnCount = 111;
      const poses = [];
      function capture(count, phase) {
        const sheet = document.createElement('canvas');
        sheet.width = cols * w;
        sheet.height = Math.ceil(count / cols) * h;
        const c = sheet.getContext('2d');
        for (let i = 0; i < count; ++i) {
          if (i) {
            for (let j = 0; j < 5; ++j) {
              if (R.t + 1/120 >= (phase === 'fly' ? 3.9 : 4.62)) break;
              tick(1/120);
            }
          }
          if (R.phase !== phase) throw Error('Unexpected ' + R.phase);
          const f = R.fly, visible = f.visible;
          poses.push([...glimpse(), ...tile(f), visible ? 1 : 0]);
          f.visible = false;
          api.render();
          c.drawImage(canvas, i % cols * w, Math.floor(i / cols) * h, w, h);
          f.visible = visible;
        }
        return sheet.toDataURL('image/jpeg', 0.94).split(',')[1];
      }
      const flight = capture(flightCount, 'fly');
      seek(() => R.phase === 'kiln', .2);
      const kiln = capture(kilnCount, 'kiln');
      seek(() => R.phase === 'lay', .2);
      const start = R.fly.position.clone();

      // The ground is reprojected in the matching landing camera, with the
      // player's tiles drawn at the browser's actual slot coordinates.
      const ortho = new THREE.OrthographicCamera(-64, 64, 64, -64, .1, 200);
      ortho.position.set(114, 76, 0); ortho.up.set(0,0,-1); ortho.lookAt(114,0,0);
      const fog = scene.fog, shown = [];
      for (const node of [R.fly, TILES.group, EDGE.kiln.group, TOWER.root, api.sky, api.BIN.root]) {
        shown.push([node,node.visible]); node.visible = false;
      }
      scene.fog = null;
      renderer.render(scene, ortho);
      const ground = canvas.toDataURL('image/jpeg', .94).split(',')[1];
      for (const [node, visible] of shown) node.visible = visible;
      scene.fog = fog;

      const landing = tileSlots().map(slot => {
        const fx = new THREE.Object3D();
        const material = () => ({emissive:new THREE.Color(), color:new THREE.Color()});
        fx.userData = {top:material(), side:material()};
        const shot = { slot, fly:fx, layFrom:start, camKiln:R.camKiln,
                       t:0, coolT:-1, landed:false, hb0:true, hb1:true, hb2:true };
        landingCameras(shot);
        const frames = [];
        for (let i = 0; i < 19; ++i) {
          shot.t = i / 12;
          if (i === 18) { shot.fly = null; shot.landed = true; }
          updateLay(shot, 0);
          if (!shot.fly) {
            fx.position.set(slot.x,0,slot.z);
            fx.rotation.set(0,0,0);
          }
          frames.push([...glimpse(), ...tile(fx), 1]);
        }
        shot.t = 3.3;
        updateBeatPhase(shot, 0);
        frames.push([...glimpse(), ...tile(fx), 1]);
        return frames;
      });
      return {flight, kiln, ground, poses, landing, pour, rise};
    }""")
    browser.close()

for name in ("flight", "kiln", "ground"):
    (out / f"kiln-{name}.jpg").write_bytes(base64.b64decode(assets[name]))
with (out / "kiln-motion.dat").open("wb") as file:
    file.write(struct.pack("<III", 94, 111, len(assets["landing"])))
    for slot in assets["landing"]:
        file.write(struct.pack("<2f", slot[18][7], slot[18][9]))
    for frame in assets["poses"]:
        file.write(struct.pack("<14f", *frame))
    for slot in assets["landing"]:
        for frame in slot:
            file.write(struct.pack("<14f", *frame))
with (out / "kiln-pour.dat").open("wb") as file:
    file.write(struct.pack("<II", len(assets["pour"]), len(assets["rise"])))
    for frame in assets["pour"] + assets["rise"]:
        file.write(struct.pack("<339f", *frame))
