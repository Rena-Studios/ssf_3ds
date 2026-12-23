#!/usr/bin/env python3
"""Makes the HOME Menu's icon, banner and jingle from the original's files.

    tools/make_cia_art.py ../ssf_source/supersmashflash

Needs Pillow, numpy and ffmpeg."""
import subprocess, sys
import numpy as np
from PIL import Image

src = sys.argv[1]

# The icon: the original's (a red ball, dark edges, transparent around), in yellow
# on purple
ball = np.asarray(Image.open(f'{src}/icons/ssficon_48_48.png').convert('RGBA')).astype(float)
shade = ball[..., 0:1] / 255
colour = np.array([74, 30, 0]) * (1 - shade) + np.array([255, 214, 10]) * shade
t = np.linspace(0, 1, 48)[:, None, None]
back = np.array([126, 58, 196]) * (1 - t) + np.array([66, 20, 122]) * t
alpha = ball[..., 3:] / 255
# a little smaller than the icon, so that the purple shows all around
SIZE = 42
small = np.concatenate([colour * alpha, alpha * 255], 2).round().astype('uint8')
small = Image.merge('RGBA', [Image.fromarray(small[..., i]) for i in range(4)]).resize((SIZE, SIZE), Image.BILINEAR)
out = np.broadcast_to(back, (48, 48, 3)).copy()
s = np.asarray(small).astype(float)
o = (48 - SIZE) // 2
part = out[o:o + SIZE, o:o + SIZE]
part[:] = part * (1 - s[..., 3:] / 255) + s[..., :3]
Image.fromarray(out.round().clip(0, 255).astype('uint8')).save('icon.png')

# The banner: the title screen's logo, as large as 256x128 holds
logo = Image.open(f'{src}/ssftitlelogo1.png').convert('RGBA')
logo = logo.crop(logo.getchannel('A').point(lambda a: 255 * (a > 8)).getbbox())
k = min(252 / logo.width, 126 / logo.height)
premult = np.asarray(logo).astype(float)
premult[..., :3] *= premult[..., 3:] / 255
chans = [Image.fromarray(premult[..., i].astype('float32')).resize((round(logo.width * k), round(logo.height * k)), Image.BILINEAR)
         for i in range(4)]
a = np.stack([np.asarray(c) for c in chans], 2)
al = a[..., 3:].clip(0, 255)
rgb = np.where(al > 0.5, a[..., :3] * 255 / np.maximum(al, 0.5), 0)
logo = Image.fromarray(np.concatenate([rgb, al], 2).round().clip(0, 255).astype('uint8'))
banner = Image.new('RGBA', (256, 128))
banner.paste(logo, ((256 - logo.width) // 2, (128 - logo.height) // 2))
banner.save('meta/banner.png')

# The jingle: the first phrase of the main menu's theme (a banner holds 3 seconds).
# The original's file is muffled: its treble is raised
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', f'{src}/Audio/Finished Sounds/Music/56 - Menu 1.mp3',
                '-af', 'atrim=0:2.95,volume=-6dB,lowshelf=f=200:g=-2,highshelf=f=2500:g=8:w=0.7:t=q,'
                'alimiter=limit=0.95:level=false,afade=t=out:st=2.6:d=0.35', '-ar', '32000', '-ac', '2',
                '-c:a', 'pcm_s16le', '-map_metadata', '-1', '-fflags', '+bitexact', 'meta/banner.wav'], check=True)
