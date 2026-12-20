"""Bake the supplied canvas drawings into native resources."""
import shutil
chromium=shutil.which("chromium")
magick=shutil.which("magick") or shutil.which("convert")
import base64, json, re, subprocess
from pathlib import Path
from playwright.sync_api import sync_playwright
out=Path('build/assets')
out.mkdir(parents=True,exist_ok=True)
s=Path('index.html').read_text()
def part(start,end):
    a=s.index(start)
    return s[a:s.index(end,a)]
def export_faces():
    code=part('const clamp = (v','const DIRS4 =')+part('function roundRectPath(', '/* ---------- 2. renderer')+part('const FACE = {','function faceMat(')+part('Object.assign(MOODS, {','const FFX =')+part('function softOval(', '\n')
    with sync_playwright() as pw:
        browser=pw.chromium.launch(executable_path=chromium,args=['--disable-gpu'])
        page=browser.new_page()
        page.route('**/*',lambda route:route.abort())
        names,url=page.evaluate("""()=>{"""+code+"""
        let names=Object.keys(MOODS);
        let sheet=document.createElement('canvas'),face=document.createElement('canvas');
        sheet.width=1024;sheet.height=Math.ceil(names.length/4)*96;
        face.width=face.height=256;
        let c=face.getContext('2d'),dest=sheet.getContext('2d');
        for(let i=0;i<names.length*2;i++){
          c.clearRect(0,0,256,256);
          drawFace(c,names[i>>1],i%2);
          dest.drawImage(face,0,32,256,192,(i%8)*128,(i>>3)*96,128,96);
        }
        return [names,sheet.toDataURL()];
        }""")
        (out/'faces.png').write_bytes(base64.b64decode(url.split(',')[1]))
        (out/'moods.hpp').write_text('#pragma once\nenum Mood { '+', '.join('face_'+x for x in names)+' };\n')
        browser.close()
export_faces()
# Render the upstream SVG and localized label atlas at build time.
catalog=json.loads(Path('messages.js').read_text().split(' = ',1)[1].strip().rstrip(';'))
keys='start pause resume restart replay levelClear nextLevel back undo sound hint cut bin.name bin.up settings.language settings.effects settings.classic settings.current hint.discard hint.cutAcross hint.chooseCut hint.noFit rescue.saved hint.fillFirst'.split()
labels=[[catalog[lang][k] for k in keys] for lang in ['en','ja','ko','zh-Hans','zh-Hant']]
labels.append(['Start','Pause','Fortsetzen','Neu starten','Level wählen','Level geschafft','Weiter','Zurück','Rückgängig','Ton','Tipp','Schneiden','Mülleimer','Nach oben','Sprache','Effekte','Klassisch','Aktuell','Wirf die übrigen Teile in den Eimer.','Ziehe eine Linie durch den Block.','Wähle einen Block aus.','Passt hier nicht.','Blöcke','Fülle erst das Spielfeld.'])
extras=[
['Settings','Music','Effects','Cursor','Precision','Hold','Click','Auto','Main menu','Level'],
['設定','音楽','効果音','カーソル','微調整','長押し','クリック','自動','メニュー','レベル'],
['설정','음악','효과음','커서','미세 조정','길게 누르기','클릭','자동','메뉴','레벨'],
['设置','音乐','音效','光标','精度','按住','点击','自动','主菜单','关卡'],
['設定','音樂','音效','游標','精度','按住','點擊','自動','主選單','關卡'],
['Einstellungen','Musik','Effekte','Cursor','Präzision','Halten','Klicken','Auto','Hauptmenü','Level']]
for a,b,locale in zip(labels,extras,['en','ja','ko','zh-Hans','zh-Hant','de']):
    a.extend(b)
    a.append('Überspringen' if locale=='de' else catalog[locale]['bin.skip'])
    a.append('Zieh die Blöcke, um das Brett zu füllen. Lass keine Lücken.' if locale=='de' else catalog[locale]['hint.fill'])
    a.append('Noch' if locale=='de' else catalog[locale]['cutsLeft'].replace('{count}','').strip())
    a.extend(['Tippe auf die Schere und schneide entlang der Linie.', 'Setze den leuchtenden Block in die markierte Fläche.', 'Nimm den leuchtenden Block vom Brett.', 'Ziehe eine Schnittlinie. Schnitte sind endgültig.', 'Wirf die übrigen Blöcke in den Eimer.'] if locale=='de' else [catalog[locale]['hint.'+k] for k in ('guideCut','guidePlace','guideRemove','aim','discard')])
# Controller prompts share the same locale order as the existing label atlas.
pad_labels = {
    "PickUp": ["Pick up", "持ち上げる", "들기", "拿起", "拿起", "Anheben"],
    "Cut": ["Cut", "切る", "자르기", "切割", "切割", "Schneiden"],
    "Hint": ["Hint", "ヒント", "힌트", "提示", "提示", "Tipp"],
    "Undo": ["Undo", "元に戻す", "되돌리기", "撤销", "復原", "Rückgängig"],
    "Move": ["Move", "移動", "이동", "移动", "移動", "Verschieben"],
    "Place": ["Place", "置く", "놓기", "放下", "放下", "Ablegen"],
    "Cancel": ["Cancel", "キャンセル", "취소", "取消", "取消", "Abbrechen"],
    "ToRack": ["To rack", "棚に戻す", "선반으로", "放回架子", "放回架上", "Ins Fach"],
    "CutLine": ["Cut line", "切断線を選ぶ", "절단선 선택", "选择切割线", "選擇切割線", "Linie wählen"],
    "Back": ["Back", "戻る", "뒤로", "返回", "返回", "Zurück"],
    "Discard": ["Discard", "捨てる", "버리기", "丢弃", "丟棄", "Einwerfen"],
}
pad_label_start = len(labels[0])
assert all(len(row) == pad_label_start for row in labels)
for translations in pad_labels.values():
    assert len(translations) == len(labels) and all(translations)
    for row, translation in zip(labels, translations):
        row.append(translation)
settings_labels = {
    "DeleteSave": ["Delete save data", "セーブデータを削除", "저장 데이터 삭제", "删除存档", "刪除存檔", "Spielstand löschen"],
    "DeletePrompt": ["Delete all progress and reset settings?", "進行状況と設定をリセットしますか？", "진행 상황과 설정을 초기화할까요?", "删除所有进度并重置设置？", "刪除所有進度並重設設定？", "Fortschritt und Einstellungen zurücksetzen?"],
    "DeleteConfirm": ["Delete", "削除", "삭제", "删除", "刪除", "Löschen"],
    "DeleteError": ["Could not delete save data", "セーブデータを削除できませんでした", "저장 데이터를 삭제할 수 없습니다", "无法删除存档", "無法刪除存檔", "Spielstand konnte nicht gelöscht werden"],
    "SaveError": ["Could not save progress", "進行状況を保存できませんでした", "진행 상황을 저장할 수 없습니다", "无法保存进度", "無法儲存進度", "Speichern fehlgeschlagen"],
}
settings_labels["DeleteButton"] = settings_labels["DeleteSave"]
settings_label_start = len(labels[0])
white_labels = [settings_label_start + list(settings_labels).index(key)
                for key in ("DeleteButton", "DeleteConfirm")]
for translations in settings_labels.values():
    assert len(translations) == len(labels) and all(translations)
    for row, translation in zip(labels, translations):
        row.append(translation)
(out/'pad_labels.hpp').write_text('#pragma once\nnamespace bp {\nenum class PadLabel {\n' +
    ',\n'.join(f'  {key} = {i}' for i, key in enumerate(pad_labels, pad_label_start)) +
    '\n};\nenum class SettingsLabel {\n' +
    ',\n'.join(f'  {key} = {i}' for i, key in enumerate(settings_labels, settings_label_start)) +
    '\n};\n} // namespace bp\n')
with sync_playwright() as pw:
    browser=pw.chromium.launch(executable_path=chromium,args=['--disable-gpu'])
    page=browser.new_page()
    page.route('**/*',lambda route:route.abort())
    logo=part('<svg class="big-logo"','</svg>')+'</svg>'
    page.set_content('<style>body{margin:0}svg{width:240px;height:192px;display:block}</style>'+logo)
    page.locator('svg').screenshot(path=str(out/'logo.png'),omit_background=True)
    for name,args in [('labels',labels),('edition', [['PS Vita Edition by PacmanicS']]),('title',[['Block Puzzle Torture']])]:
        uri=page.evaluate("""([name,strings,padStart,settingsStart,whiteLabels])=>{
        let c=document.createElement('canvas'), w=name==='labels'?320:640,h=name==='labels'?38:90;
        c.width=w*strings.length;c.height=h*strings[0].length;
        let g=c.getContext('2d');g.textAlign='center';g.textBaseline='middle';g.lineJoin='round';
        for(let l=0;l<strings.length;l++)strings[l].forEach((s,i)=>{
          const x=l*w+w/2,y=i*h+h/2;
          const pad = name==='labels' && i>=padStart && i<settingsStart;
          const settings = name==='labels' && i>=settingsStart;
          const family = ['"Noto Sans"','"Noto Sans CJK JP"','"Noto Sans CJK KR"',
                          '"Noto Sans CJK SC"','"Noto Sans CJK TC"','"Noto Sans"'][l];
          g.font=(pad ? '700 17px' : settings ? '700 22px' : (i===35||i>=37) ? '600 14px' :
                  '900 '+(name==='labels'?24:name==='title'?57:32)+'px')
                 +' '+(pad || settings ? family+', "Noto Sans"' : '"Noto Sans"')+',sans-serif';
          if(name==='edition'){g.strokeStyle='#662d1a';g.lineWidth=9;g.strokeText(s,x,y,w-12)}
          g.fillStyle=name==='edition'?'#ffde57':
            name==='labels' && whiteLabels.includes(i)?'#fff':'#45291f';
          g.fillText(s,x,y,pad ? 102 : w-12);
        });return c.toDataURL()}""",[name,args,pad_label_start,settings_label_start,white_labels])
        (out/(name+'.png')).write_bytes(base64.b64decode(uri.split(',')[1]))
    browser.close()
def livearea_image(override, name, geometry, logo_size):
    custom = Path('build/local-art') / override
    if custom.is_file():
        source = [str(custom), '-resize', geometry + '^']
    else:
        source = [str(out / 'logo.png'), '-resize', logo_size, '-background', '#fff9ec']
    subprocess.run([magick, *source, '-gravity', 'center', '-extent', geometry,
                    '-depth', '8', '-colors', '256', 'PNG8:' + str(out / name)], check=True)

livearea_image('bubble.png', 'icon0.png', '128x128', '110x110')
livearea_image('livearea.png', 'bg.png', '840x500', '360x300')
subprocess.run([magick,str(out/'logo.png'),'-resize','145x114','-gravity','center','-background','#fff9ec','-extent','280x158','-colors','256','PNG8:'+str(out/'startup.png')],check=True)
# The same seeded materials as the supplied renderer, packed into 1024x1536.
with sync_playwright() as pw:
    browser=pw.chromium.launch(executable_path=chromium,args=['--disable-gpu'])
    page=browser.new_page()
    code=part('const clamp = (v','const DIRS4 =')+part('const floorTex =','const EDGE_X')+part('const woodTex =','const woodMat =')+part('function insetTexture(', 'function roundedRectShape(')+part('const GRAIN =','const SHADOW_COLOR')
    uri=page.evaluate("""()=>{
    function canvasTex(w,h,draw){let c=document.createElement('canvas');c.width=w;c.height=h;draw(c.getContext('2d'),w,h);return c}
    """+code+"""
    return canvasTex(1024,1536,c=>{
      c.drawImage(floorTex,0,0,512,512);c.drawImage(woodTex,512,0,512,512);
      for(let i=0;i<4;i++)c.drawImage(insetTexture(i+4),i%2*512,512+512*(i>>1),512,512)
    }).toDataURL()}""")
    (out/'material.png').write_bytes(base64.b64decode(uri.split(',')[1]))
    icons=[re.search('<button id="'+i+'Btn".*?(<svg.*?</svg>)',s)[1] for i in ['undo','redo','sound','pause','cut']]
    page.set_content('<style>body{display:flex;margin:0;color:#864c2c}svg{width:64px;height:64px;fill:none;stroke:currentColor;stroke-width:2.4;stroke-linecap:round;stroke-linejoin:round}</style>'+''.join(icons))
    page.screenshot(path=str(out/'tools.png'),omit_background=True,clip=dict(x=0,y=0,width=320,height=64))
    browser.close()
