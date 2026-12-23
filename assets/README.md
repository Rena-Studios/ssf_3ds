# Assets

The original game's media, from the Super Smash Flash source (McLeodGaming), kept here so the port has everything in one place. Nothing in this folder is built into the game as it is; the game uses converted copies (`romfs/`, `gfx/`).

| Folder | What |
|---|---|
| `Audio/` | every sound and music track of the source (`Finished Sounds/`, `Unfinished Sounds/`), as they were |
| `SSBM Sprites/` | the sprite sheets the characters were cut from |
| `Stages/` | the stage pictures |
| `icons/`, `logos/` | the game's icons and logos |
| `Extra/`, `Ad/` | screenshots and the ad banner (with its FLA) |
| `fla_sounds.txt` | the sounds inside SuperSmashFlash.fla: library name, how each is stored (MP3 or raw PCM) and the file it was imported from (most are in `Audio/`) |

The bitmaps inside SuperSmashFlash.fla (sprite sheets, stages, menus...) are in `../gfx/fla/`, one PNG per "Media N", listed with their library names in `../gfx/fla/index.txt`.

SuperSmashFlash.fla itself is not here: at 122 MB it is over GitHub's file size limit.

Characters, sounds and music belong to their respective owners.
