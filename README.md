# Super Smash Flash 3DS

A native Nintendo 3DS port of McLeodGaming's Super Smash Flash (2006), built from the game's original Flash source. Runs on all 3DS and 2DS models.

## Features

- All 30 characters (counting Sheik and Meta Knight, whom Zelda and Kirby turn into), 15 of them to unlock as in the original
- VS. Mode against up to three CPU players on 8 stages, with items, teams and the original's options
- Local Play and Online Play for 2 to 4 consoles
- Classic, Adventure, All-Star, Target Test, the six Multi-Man melees and Training
- How to Play, records and saves
- Original music, sounds and screens
- The other players, the menus' help and touch controls on the bottom screen

## Installation

Download the latest release from the [Releases](../../releases) page, then either:

- install `ssf_3ds.cia` with FBI, or
- copy `ssf_3ds.3dsx` to `/3ds/` on your SD card and launch it from the Homebrew Launcher.

To install the latest `.cia` straight from the console, scan this QR code in FBI (Remote Install > Scan QR Code):

<img src="meta/qr_cia.png" alt="QR code for the latest ssf_3ds.cia" width="200">

Audio requires a DSP firmware dump at `/3ds/dspfirm.cdc` (run DSP1 once). The save is stored in `/3ds/ssf_3ds/`.

## Controls

| Button | Action |
| --- | --- |
| Circle Pad / D-Pad | Move |
| A | Attack (with forward, up or down for the other attacks), pick up, use or throw an item |
| B / X / Y | Jump |
| START | Pause (START held for 3 seconds in pause: no contest) |

On the character select:

| Button | Action |
| --- | --- |
| Circle Pad / D-Pad | Move the hand freely / from character to character |
| Touch screen | Add or take away a CPU, its level, the teams, the options, GO! |
| X / Y | CPU or nobody / next player |
| L / R | CPU level |
| SELECT | VS. options |

How to Play (Data > Archives) goes through the rest.

## Multiplayer

VS. Mode > Local Play or Online Play. Whoever creates the room is player 1 and chooses the options and the stage. Every console needs the same build of the game: a `.cia` and a `.3dsx` from the same release can play together.

- **Local Play** uses the consoles' own wireless, no Wi-Fi needed.
- **Online Play**: give the other players the address and the code shown on the bottom screen: "On the same Wi-Fi" for a console at home, "From the internet" for the others.

The game opens the port on the host's router by itself (UPnP). If the router refuses, forward UDP port 6464 to the console. If your provider only gives you some of the ports, forward 22848, 39232 or 55616 to the console's port 6464 instead. Phone hotspots can join a room, but usually can't host one.

## Unlocks

A challenger comes at the end of a mode: beat them to unlock them.

<details>
<summary>Show the list</summary>

| | |
| --- | --- |
| Jigglypuff | clear Adventure |
| Luigi, Blue | clear Adventure on Normal or harder with Mario, Blade |
| Zero | clear Adventure on Normal or harder with Mega Man, without a continue |
| Shadow | clear Adventure with Knuckles, Sonic and Tails |
| Mewtwo | clear Adventure with Pikachu and Jigglypuff |
| Naruto | clear Adventure with the first 13 characters |
| Inuyasha | clear Adventure without losing a life |
| Lloyd | clear Adventure after an hour of play |
| Young Link | clear Classic with Link |
| Super Sonic | clear Classic with Sonic, without a continue |
| Mr. Incredible | clear Classic with the first 13 characters |
| Mr. Game & Watch | break every target with every other character |
| Cloud, Crono | win the 100-Man Melee, the 3-Minute Melee |
| Final Destination, then All-Star Mode | unlock every character |
| Battlefield | clear All-Star Mode |

</details>

## Differences from the original

- Local and online multiplayer, and everything on the bottom screen
- After a KO, the top of the stage can't KO you until you land or get hit: on some stages, jumping right away was another KO
- Two records are fixed: breaking every target in Classic or Adventure no longer resets the Target Test's, and the 15-Minute Melee has its own
- "Play More Games" is gone from the menu, and there's a line for the port in the credits

## Bug reports

Found a bug, or something that doesn't play like the original? Open an issue on the [Issues](../../issues) page, with your console, the version shown on the title's bottom screen, where it happened and a photo if you can.

## Building

Requires devkitPro (`3ds-dev`). Run `make`, or `make cia` for the `.cia` (see `meta/README.md`).

The sprites, stages, screens and sounds were converted from the original's source with the scripts in `tools/`. `tools/setup.sh` runs them again and checks the game on a PC (`tools/bench/`).

## Credits

- Super Smash Flash by McLeodGaming
- 3DS port by Renalee5
- stb_vorbis by Sean Barrett (public domain)

The characters, sounds and music belong to their respective owners. This is a non-commercial fan project, not affiliated with Nintendo or McLeodGaming.
