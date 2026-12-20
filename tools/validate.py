"""Check the package actually destined for VitaShell."""
import struct
import sys
import zipfile
import xml.etree.ElementTree as ET
from pathlib import PurePosixPath

def check(ok, message):
    if not ok:
        raise SystemExit(message)

def sfo(raw):
    magic, version, keys, values, n = struct.unpack_from('<4sIIII',raw)
    check(magic == b'\0PSF' and n <= 256, 'Invalid SFO')
    result = {}
    for i in range(n):
        pos, kind, size, capacity, offset = struct.unpack_from('<HHIII',raw,20+i*16)
        name = raw[keys+pos:].split(b'\0',1)[0].decode()
        check(size<=capacity and values+offset+size<=len(raw),name)
        if kind == 0x204:
            result[name] = raw[values+offset:values+offset+size].rstrip(b'\0').decode()
    return result

with zipfile.ZipFile(sys.argv[1]) as z:
    names=z.namelist()
    check(len(set(names))==len(names) and not z.testzip(),'Duplicate or damaged VPK entries')
    for name in names:
        p=PurePosixPath(name)
        check('..' not in p.parts and not p.is_absolute() and p.suffix not in ['.html','.js','.cjs','.py'],'Unexpected path '+name)
    check(z.read('eboot.bin')[:4]==b'SCE\0','Missing SELF')
    meta=sfo(z.read('sce_sys/param.sfo'))
    for field,value in dict(TITLE='Block Puzzle Torture',STITLE='Block Puzzle Torture',TITLE_ID='BLKPUZPAC',APP_VER='01.00').items():
        check(meta.get(field)==value,field+' mismatch')
    root='sce_sys/livearea/contents/'
    xml=ET.fromstring(z.read(root+'template.xml'))
    bg=xml.findtext('livearea-background/image')
    start=xml.findtext('gate/startup-image')
    for name,w,h in [('sce_sys/icon0.png',128,128),(root+bg,840,500),(root+start,280,158)]:
        raw=z.read(name)
        check(raw[:8]==b'\x89PNG\r\n\x1a\n' and struct.unpack_from('>IIBB',raw,16)==(w,h,8,3),name+' format')
    for key in ['menu.png','rescue.png','stage.png','blades.png','steel.png','cuts.png','levels.dat','sound.dat','tools.png','logo.png','labels.png','material.png','faces.png','edition.png','title.png','CREDITS.md','THIRD-PARTY-NOTICES.md']:
        check(z.getinfo(key).file_size>0,key)
    for name in ['bin-exterior.jpg', 'bin-interior.jpg', 'kiln-flight.jpg',
                 'kiln-kiln.jpg', 'kiln-ground.jpg']:
        check(z.read(name).startswith(b'\xff\xd8'), name + ' format')
    cinema = z.read('kiln-motion.dat')
    flight, kiln, slots = struct.unpack_from('<III', cinema)
    check((flight, kiln) == (94, 111) and slots > 0 and
          len(cinema) == 12 + slots * 8 + (flight + kiln + slots * 20) * 56,
          'Kiln motion tracks')
    glaze=z.read('kiln-pour.dat')
    pour,rise=struct.unpack_from('<II',glaze)
    check(pour>0 and rise>0 and len(glaze)==8+339*4*(pour+rise), 'Glaze motion tracks')
    rescue = z.read('rescue.png')
    check(rescue[:8] == b'\x89PNG\r\n\x1a\n' and
          struct.unpack_from('>II', rescue, 16) == (1920, 1155),
          'Bin scenery atlas dimensions')
    levels=z.read('levels.dat')
    offsets=struct.unpack_from('<2085I',levels)
    check(offsets[0]==2085*4 and offsets[-1]==len(levels) and all(0<b-a<=4096 for a,b in zip(offsets,offsets[1:])),'Level offsets')
    print('VPK validated',meta['TITLE'],meta['TITLE_ID'],meta['APP_VER'],len(names),'files')
