"""Bake the browser's bin entrance scenery and matching camera poses."""
import base64
import shutil
from pathlib import Path

from playwright.sync_api import sync_playwright

root = Path.cwd()
out = root / "build/assets"
out.mkdir(parents=True, exist_ok=True)
html = (root / "index.html").read_text().replace(
    "window.__bp = {", "window.__bp = {scene,renderer,canvas,floor,sky,"
).replace("canvas, antialias: true", "canvas, alpha: true, antialias: true")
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
            route.fulfill(path=root / "bin.js", content_type="application/javascript")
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
      __bp.manual(true);
      __bp.G.frontier = 20;
      __bp.setupLevel(20);
      __bp.binLevelStart();
    }""")
    page.wait_for_function("!!__bp.rescue")
    shots = page.evaluate("""() => {
      const api = __bp, {scene, renderer, canvas, floor, sky, BOARD, BIN, camera, G} = api;
      api.manual(true);
      api.setupLevel(1);
      api.startIntro(true);
      api.advance(7, 60);
      api.setCam(G.camGame);
      G.level = 20;
      const outside = new Map(scene.children.map(node => [node, node.visible]));
      for (const node of outside.keys())
        node.visible = node.isLight || node.isCamera ||
          [floor, sky, BIN.root].includes(node);
      api.rescue.enterBin();
      if (G.mode !== 'rescue') throw Error('Bin entrance did not start');

      const cols = 6, width = 320, height = 144;
      const mask = document.createElement('canvas');
      mask.width = width;
      mask.height = height;
      const maskContext = mask.getContext('2d', {willReadFrequently: true});
      const shadow = BIN.root.children.find(child => child !== BIN.body);
      function binMask() {
        const background = scene.background, opacity = renderer.getClearAlpha();
        const shadowVisible = shadow.visible;
        floor.visible = sky.visible = shadow.visible = false;
        scene.background = null;
        renderer.setClearAlpha(0);
        api.render();
        maskContext.clearRect(0, 0, width, height);
        maskContext.drawImage(canvas, 0, 0, width, height);
        const rgba = maskContext.getImageData(0, 0, width, height).data;
        floor.visible = sky.visible = true;
        shadow.visible = shadowVisible;
        scene.background = background;
        renderer.setClearAlpha(opacity);
        const edges = [];
        for (let y = 0; y <= height; y += 4) {
          const row = Math.min(y, height - 1) * width;
          let left = 0;
          while (left < width && rgba[4 * (row + left) + 3] < 235) ++left;
          let right = left;
          while (right < width && rgba[4 * (row + right) + 3] >= 235) ++right;
          edges.push([left, right]);
        }
        return edges;
      }
      function capture(count, hideForeground, maskBin = false) {
        const sheet = document.createElement('canvas'), poses = [], masks = [];
        sheet.width = cols * width;
        sheet.height = Math.ceil(count / cols) * height;
        const ctx = sheet.getContext('2d');
        for (let i = 0; i < count; ++i) {
          if (i) api.advance(1 / 30, 60);
          hideForeground();
          api.render();
          ctx.drawImage(canvas, (i % cols) * width, Math.floor(i / cols) * height,
                        width, height);
          const f = camera.getWorldDirection(new THREE.Vector3());
          poses.push([...camera.position.toArray(), -f.y, -f.z,
                      215 / Math.tan(camera.fov * Math.PI / 360)]);
          if (maskBin) masks.push(binMask());
        }
        return {jpg: sheet.toDataURL('image/jpeg', 0.94).split(',')[1], poses, masks};
      }
      const exterior = capture(75, () => {
        for (const piece of G.pieces)
          if (piece.m) piece.m.root.visible = piece.m.shadow.visible = false;
      }, true);
      // Restore scene visibility before the browser itself switches the sets.
      for (const [node, visible] of outside) node.visible = visible;
      for (let i = 0; i < 8 && !G.rescue; ++i) api.advance(1 / 60, 60);
      if (G.rescue?.phase !== 'fall') throw Error('Missing landing shot');
      const interior = capture(64, () => {
        BOARD.group.visible = false;
        for (const piece of G.pieces)
          if (piece.m) piece.m.root.visible = piece.m.shadow.visible = false;
      });
      return {exterior, interior};
    }""")
    browser.close()

header = ["#pragma once", "namespace bp {"]
for name, shot in shots.items():
    (out / f"bin-{name}.jpg").write_bytes(base64.b64decode(shot["jpg"]))
    header.append(f"constexpr float bin_{name}[][6] = {{")
    header.extend("  {" + ", ".join(f"{n:.8f}f" for n in p) + "}," for p in shot["poses"])
    header.append("};")
    if shot["masks"]:
        header.append(f"constexpr unsigned short bin_{name}_mask[][37][2] = {{")
        for frame in shot["masks"]:
            header.append("  {" + ", ".join(f"{{{a}, {b}}}" for a, b in frame) + "},")
        header.append("};")
header.append("} // namespace bp")
(out / "bin_entry.hpp").write_text("\n".join(header) + "\n")
