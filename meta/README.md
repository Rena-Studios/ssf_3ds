# The .cia

`make cia` builds `ssf_3ds.cia`, to install with FBI. It is the same game as the .3dsx.

`../tools/make_cia_art.py` makes the icon, the banner and its sound from the original's:

- `../icon.png`: the icon (48x48): the original's ball (`icons/ssficon_48_48.png`), in yellow on purple.
- `banner.png`: the HOME Menu banner (256x128): the title screen's logo (`ssftitlelogo1.png`), on a transparent background.
- `banner.wav`: the first phrase of the main menu's theme ("Menu 1"), 2.95 seconds (a banner holds 3), its treble raised (the original's file is muffled).
- `qr_cia.png`: the QR code of the latest release's `.cia`, for FBI (not made by the script).
- `cia.rsf`: makerom's settings (title ID `000400000F5F3300`, unique ID 0xF5F33, product code CTR-H-SSF3).

The version comes from `APP_VERSION` in the Makefile, which also shows on the bottom screen.

## Tools

makerom (https://github.com/3DSGuy/Project_CTR/releases) and bannertool (https://github.com/Epicpkmn11/bannertool/releases) are not part of devkitPro and must be on the PATH. The CI downloads them.
