"""Render supplied WebAudio sources offline. No Web APIs are shipped."""
from pathlib import Path
import base64
import json
import re
import shutil
import subprocess
import struct
from playwright.sync_api import sync_playwright

root = Path("build/assets")
root.mkdir(parents=True, exist_ok=True)
source = Path("index.html").read_text()
audio = source[source.index("const SND = (()"):source.index("/* ---------- 22. UI")]
# The browser normally loads this asynchronously after a user gesture.
# Supply the decoded recording before scheduling any offline voices.
start = audio.index("  const SCREAM = (()")
end = audio.index("  const cryRate =", start)
audio = audio[:start] + "  const SCREAM = window.recording;\n" + audio[end:]
voices = Path("tools/voices.js").read_text()
audio = audio.replace("  return api;\n})();", voices + """  return async (kind,duration,seed)=>{
    Math.random=rngFrom(seed);
    ctx=new OfflineAudioContext(1,Math.floor(24000*duration),24000);
    graph();
    const block={seed:.2,cells:Array(5)};
    if (!renderVoice(kind)) {
      const args = {place:[block], snip:[block], lift:[block], step:[block],
                    skid:[block], trip:[block], bonk:[block], tear:[.75], motor:[true],
                    buzz:[true,2,.48], pour:[1.6]};
      api[kind](...(args[kind] || []));
    }
    const raw=(await ctx.startRendering()).getChannelData(0);
    const samples=new Int16Array(raw.length);
    let peak=0;
    for(let i=0;i<raw.length;i++){
      const v=raw[i]*Math.min(1,(raw.length-i)/512);
      peak=Math.max(peak,Math.abs(v));
      samples[i]=Math.round(32767*Math.max(-1,Math.min(1,v)));
    }
    if(!(peak>.00001))throw Error('silent effect '+kind);
    const arr=new Uint8Array(samples.buffer);
    let str='';for(let j=0;j<arr.length;j+=8192)str+=String.fromCharCode(...arr.subarray(j,j+8192));
    return btoa(str);
  };
})();""")
prelude=source[source.index('const clamp = (v'):source.index('const DIRS4 =')]
cues = [('ui',.35),('place',.55),('nope',.5),('snip',.5),('tear',1.25),('thud',.9),('lidShut',.75),('complete',2.4),('sob',1.1),('buzz',1.4),('lift',.6),('undo',.5),('motor',.7),('snipOpen',.4),('rip',1.3),('crunch',.65),('groan',1.6),('drip',.4),('fanfare',2.6),('binLand',1.3),('pour',2.4),('kiln',2.8),('tileLay',1.1),('saved',2.3),('whimper',1.25),('muffled',1.7),('dive',2),('sizzle',1.8),('chime',1.4),('rustyCreak',1.1),('fiberPop',.5),('step',.23),('pant',1.25),('skid',.45),('trip',.35),('bonk',.4),('whoosh',.5),('yelp',1.25),('moan',1.65),('glazeSplat',.7),('rise',1.9),('screamChorus',2),('boil',2),('kilnReady',1),('heartbeat',.9),
        ('scream',1.8),('yelpAlt',1.1),('binYelp',1.2),('binScream',2.3)]

def decode(data):
    return subprocess.run(['ffmpeg','-loglevel','error','-i','pipe:','-ac','1',
                           '-ar','24000','-f','s16le','pipe:'],
                          input=base64.b64decode(data),check=True,stdout=subprocess.PIPE).stdout

notes = json.loads(re.search('window.__PIANO__=(.*?);',source)[1])
recording = decode(json.loads(re.search('window.__SCREAM__=(.*?);',source)[1]))
data = bytearray()
for key, value in notes.items():
    pcm = decode(value)
    data.extend(struct.pack('<II',int(key),len(pcm)//2))
    data.extend(pcm)

with sync_playwright() as pw:
    browser=pw.chromium.launch(executable_path=shutil.which('chromium'),args=['--disable-gpu'])
    page=browser.new_page()
    page.route('**/*',lambda route:route.abort())
    script="""async ([kind,duration,seed])=>{
    const G={rescue:false},lost=false;
    const BIN={root:{position:{clone(){return {project(){return {x:.7}}}}}}}, camera={};
    """+prelude+audio+"""
    return SND(kind,duration,seed);
    }"""
    page.evaluate("""encoded => {
      const pcm = new Int16Array(Uint8Array.from(atob(encoded), c => c.charCodeAt(0)).buffer);
      const buf = new AudioBuffer({length: pcm.length, sampleRate: 24000, numberOfChannels: 1});
      const samples = buf.getChannelData(0);
      samples.set(Float32Array.from(pcm, n => n / 32768));
      const onset = samples.findIndex(x => Math.abs(x) >= .02);
      if (onset < 0 || samples.length - onset < 24000) throw Error('Invalid scream recording');
      window.recording = {buf, lead: Math.max(0, onset / 24000 - .003)};
    }""", base64.b64encode(recording).decode())
    for i,(name,seconds) in enumerate(cues):
        pcm = base64.b64decode(page.evaluate(script, [name, seconds, 1001+i]))
        if len(pcm) != int(24000*seconds)*2:
            raise SystemExit('Incomplete effect export: ' + name)
        data.extend(struct.pack('<II', 85+i, len(pcm)//2))
        data.extend(pcm)
    browser.close()
(root/'sound.dat').write_bytes(data)
print('Rendered',len(cues),'effects and voices')
