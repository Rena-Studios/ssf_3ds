#ifndef NET_H
#define NET_H

#include <stdbool.h>
#include <stdint.h>
#include "fighter.h"

// Two to four consoles in the same match. Each one runs the whole match: only the
// buttons travel (fighter.h's logic gives the same thing everywhere from the same
// seed and the same buttons), a few frames ahead of when they're used.
// The host is player 1 and passes on what everyone sends.
//
// Two ways to reach the others, with the same messages:
// - local: the console's own wireless (nwm::UDS), rooms are found by themselves
// - online: UDP to the host's address, with the room's code of four digits

#define NET_PORT 6464 // UDP
// From the internet, the router can listen on any of these and send them all to
// NET_PORT: some providers (Free) share an address between four homes, each with
// a quarter of the ports. Whoever joins calls the four.
#define NET_DOORS 4
#define NET_DOOR(i) (NET_PORT + (i) * 16384)
#define NET_ROOMS 8
#define NET_NAME 16

typedef enum { NET_OFF, NET_LOCAL, NET_ONLINE } NetKind;
typedef enum { NET_JOINING, NET_LOBBY, NET_FIGHT } NetPhase;

typedef struct {
	bool present, ready;
	uint8_t character; // chars[]
	char name[NET_NAME];
} NetPlayer;

// the host's choices, that everyone needs
typedef struct {
	uint32_t seed;
	uint8_t game, timer, uselives, names, stage;
	uint8_t lives, minutes, respawn, knock, items; // knock: tenths, items: hundredths
} NetRules;

typedef struct {
	NetKind kind;
	NetPhase phase;
	bool host;
	int me;                   // this console's player
	NetPlayer players[MAX_PLAYERS];
	NetRules rules;
	bool choosing;            // the host is on the stage select
	int match;                // one more every match
	int delay;                // frames between a button and its effect
	bool outofstep;           // the consoles don't agree any more
	int code;                 // online
	char address[24];         // online, the host's on its own network
	char outside[24];         // and on the internet, if the router says
	int8_t open;              // how many of the doors the router has opened (UPnP), -1: not known yet
	const char *error;        // why it's over (NET_OFF)
} Net;
extern Net net;

typedef struct { char name[NET_NAME]; int players; } NetRoom;
extern NetRoom net_rooms[NET_ROOMS];

// false: net.error says why
bool netHost(NetKind kind, const char *name);
bool netJoin(const char *address, int code, const char *name); // online
bool netLook(void);                                            // local: starts looking for rooms
int netLookStep(void);                                         // how many there are (it takes a moment)
bool netEnter(int room, const char *name);
void netLeave(void);
// every frame of the screen: reads and sends
void netUpdate(void);

int netCount(void);
void netPick(int character, bool ready);
void netChoosing(bool on);
void netStart(const NetRules *rules); // the host's
void netRoom(void);                   // after a match

// The match, by frames of the logic. netPush(): this console's buttons for the
// next frame that has none; netPushed(): how many it has given. netTake(): everyone's
// for a frame, or false if some are still on their way.
void netPush(const PadState *pad);
int netPushed(void);
int netComplete(void); // the frames everyone's buttons are here for
bool netTake(int frame, PadState pads[MAX_PLAYERS]);
bool netPlaying(int player); // still there
void netCheck(int frame, uint32_t hash);
uint32_t netHash(const Match *m);

// upnp.c: asks the router to send the doors here; how many it has. It can take a few seconds.
extern volatile bool upnp_stop; // gives up
int upnpOpen(uint32_t local, char *outside, int size);
void upnpClose(void);

#endif
