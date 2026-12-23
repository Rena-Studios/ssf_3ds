#ifndef MUSIC_H
#define MUSIC_H

#include <stdbool.h>

// Ogg Vorbis files on the romfs (romfs:/music/<name>.ogg, tools/fla/export_sounds.py)

// Without the DSP firmware (sdmc:/3ds/dspfirm.cdc) the game stays silent.
bool musicInit(void);
void musicExit(void);

// an intro played once, then a loop; either can be NULL (no loop: played once)
void musicPlay(const char *intro, const char *repeat);
// the same, starting a number of seconds in
void musicPlayAt(const char *intro, const char *repeat, float seconds);
// the song goes on in another loop, from where it is
void musicSwitchLoop(const char *repeat);
void musicStop(void);
// setVolume(), 0 to 1; every new song starts at the volume set last
void musicVolume(float v);
float musicGetVolume(void);
// still something to hear
bool musicPlaying(void);
void musicMute(bool on);
bool musicMuted(void);

#endif
