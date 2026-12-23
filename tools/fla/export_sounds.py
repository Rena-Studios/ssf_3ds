#!/usr/bin/env python3
# export_sounds.py <SuperSmashFlash.fla> [names...]: the sounds the game attaches by
# linkage name (attachSound("mario1")), from the FLA's library.
#
# A linkage name is found in the library (Contents) after its Media entry.
# Each is taken from the file it was imported from (assets/fla_sounds.txt,
# under assets/); one imported from outside the source is decoded from the
# MP3 the FLA keeps, or its raw PCM (RAW).
# Effects: romfs/sfx/<linkage>.pcm, raw 16-bit mono 22050 Hz (source/sfx.c).
# Music: romfs/music/<linkage>.ogg, Ogg Vorbis 32000 Hz stereo (source/music.c).
import os, re, subprocess, sys, tempfile
import olefile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')


def characters(field):
    """a name of every character, from source/chars.c"""
    return re.findall(r'\.%s = "(\w+)"' % field, open(os.path.join(ROOT, 'source', 'chars.c')).read())


# the narrator's lines and the menus' sounds are still converted by tools/convert_sfx.sh
EFFECTS = ['punch1', 'punch2', 'punch3', 'punch4', 'punch5', 'crowd_risky', 'p1defeated', 'p2defeated', 'compdefeat',
           'timebeep', 'winneris', 'team1', 'team2', 'crowd_cheer', 'crowd_boo', 'nocontest', 'Narrator_choosecharacter',
           'itemappear', 'itempickup', 'itemthrow', 'itemtoss', 'bombexplode', 'bombclick', 'bathit', 'fanhit', 'flipper',
           'fireburn', 'healthgain',
           # the single player modes'
           'Narrator_versus', 'Narrator_melee', 'Narrator_continue', 'Narrator_gameover', 'Narrator_congrats', 'Narrator_allstar',
           'Narrator_training', 'masterlaugh', 'crazylaugh', 'mastershoot', 'mastercrush', 'masterpoke', 'masterdead', 'racefinish',
           'targethit', 'failure', 'complete', 'newrecord', 'lifeget', 'shellhit',
           'Narrator_howtoplay'] + \
          ['%s%d' % (c, i) for c in characters('sound') for i in range(1, 8)] + \
          ['select_' + c for c in characters('voice') if c != 'metaknight']
# the stages', from their frames' scripts
MUSIC = ['finaldestination', 'emeraldhill', 'temple', 'mariosong', 'menu2', 'pokemonsong', 'kirbysong', 'menu1',
         'targets', 'allstarmusic', 'burlybrawl', 'classicintro', 'endingmusic', 'continuemusic', 'gameovermusic', 'wingame1', 'wingame2',
         'unlocked', 'challenger', 'howtoplaymusic']


def media_of(contents, name):
    """the Media number a linkage name belongs to"""
    pat = b'\xff\xfe\xff' + bytes([len(name)]) + name.encode('utf-16le') + b'(?![a-zA-Z0-9]\x00)'
    for m in re.finditer(pat, contents):
        before = contents[max(0, m.start() - 3000):m.start()]
        ms = re.findall(rb'M\x00e\x00d\x00i\x00a\x00 \x00((?:[0-9]\x00)+)', before)
        if ms: return int(ms[-1].decode('utf-16le'))
    return None


def sources():
    out = {}
    for line in open(os.path.join(ROOT, 'assets', 'fla_sounds.txt'), encoding='utf-8'):
        if line.startswith('#'): continue
        p = line.rstrip('\n').split('\t')
        out[int(p[0].split()[1])] = (p[2], p[4])
    return out


# raw sounds whose file is gone (Blade's, Super Mario World's): their format, by their length in the published SWF
RAW = {600: ['-f', 'u8', '-ar', '11025', '-ac', '1'], 606: ['-f', 'u8', '-ar', '11025', '-ac', '1'],
       10: ['-f', 'u8', '-ar', '22050', '-ac', '1'], 25: ['-f', 'u8', '-ar', '22050', '-ac', '1'],
       33: ['-f', 's16le', '-ar', '11025', '-ac', '1']}


def convert(src, dst, music, fmt=[]):
    args = ['-ac', '2', '-ar', '32000', '-c:a', 'libvorbis', '-q:a', '4'] if music else ['-ac', '1', '-ar', '22050', '-f', 's16le']
    subprocess.run(['ffmpeg', '-loglevel', 'error', '-y'] + fmt + ['-i', src] + args + [dst], check=True)


def main():
    ole = olefile.OleFileIO(sys.argv[1])
    contents = ole.openstream('Contents').read()
    src = sources()
    # the animations' own sounds, by Media number (source/fighter_gfx.c)
    gfx = open(os.path.join(ROOT, 'source', 'fighter_gfx.c')).read()
    extra = sorted(set(re.findall(r'"(media\d+)"', gfx)))
    for name in EFFECTS + extra + MUSIC:
        if sys.argv[2:] and name not in sys.argv[2:]: continue
        music = name in MUSIC
        n = int(name[5:]) if name in extra else media_of(contents, name)
        kind, path = src[n]
        dst = os.path.join(ROOT, 'romfs', 'music' if music else 'sfx', name + ('.ogg' if music else '.pcm'))
        f = os.path.join(ROOT, 'assets', *path.replace('\\', '/').lstrip('./').split('/'))
        if not os.path.exists(f) and kind == 'pcm':
            # imported from elsewhere: the same file may still be among the source's
            base = os.path.basename(f).lower()
            same = sorted(os.path.join(r, x) for r, ds, fs in os.walk(os.path.join(ROOT, 'assets', 'Audio')) for x in fs if x.lower() == base)
            if same: f = path = same[0]
        if os.path.exists(f):
            convert(f, dst, music)
            how = path
        elif kind == 'mp3':
            # imported from outside the source: the MP3 the FLA keeps
            with tempfile.NamedTemporaryFile(suffix='.mp3') as t:
                t.write(ole.openstream('Media %d' % n).read()); t.flush()
                convert(t.name, dst, music)
            how = 'the FLA'
        elif n in RAW:
            with tempfile.NamedTemporaryFile(suffix='.raw') as t:
                t.write(ole.openstream('Media %d' % n).read()); t.flush()
                convert(t.name, dst, music, RAW[n])
            how = 'the FLA'
        else:
            sys.exit('%s: Media %d, %s not found' % (name, n, path))
        print('%s: Media %d, %s' % (name, n, how))


if __name__ == '__main__':
    main()
