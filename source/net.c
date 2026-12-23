#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <3ds.h>
#include "net.h"

#ifndef BUILD_COMMIT
#define BUILD_COMMIT "?"
#endif

Net net;
NetRoom net_rooms[NET_ROOMS];

#define MAGIC 0x32465353u // "SSF2"
#define WINDOW 32          // frames of buttons in a message, at most
#define RING 256
#define TIMEOUT 12000      // ms without a word (loading a match takes a few seconds)

// --- messages ---

enum { MSG_JOIN, MSG_NO, MSG_LOBBY, MSG_PICK, MSG_PADS, MSG_ALLPADS, MSG_BYE };
enum { NO_CODE, NO_ROOM, NO_VERSION, NO_FIGHT };

typedef struct __attribute__((packed)) {
	uint32_t magic;
	uint8_t type;
	uint32_t token; // the host gives one to each player: strangers don't have it
} Head;
// id: the same for every call of one player, whichever door it comes through
typedef struct __attribute__((packed)) { Head h; uint16_t code; uint32_t id; char version[16]; char name[NET_NAME]; } MsgJoin;
typedef struct __attribute__((packed)) { Head h; uint8_t why; } MsgNo;
typedef struct __attribute__((packed)) {
	Head h;
	uint8_t you, phase, match, delay, choosing, outofstep;
	NetRules rules;
	NetPlayer players[MAX_PLAYERS];
	uint32_t time; // the host's clock, sent back in MsgPick
} MsgLobby;
typedef struct __attribute__((packed)) { Head h; uint8_t character, ready; uint32_t time; } MsgPick;
typedef struct __attribute__((packed)) {
	Head h;
	uint8_t match, count;
	uint32_t first;    // the first of the frames in pads
	uint32_t have;     // everyone's are here up to this one
	uint32_t hashframe, hash;
	uint8_t pads[WINDOW];
} MsgPads;
typedef struct __attribute__((packed)) {
	Head h;
	uint8_t match, count;
	uint32_t first;
	uint32_t have;     // this player's are here up to this one
	uint8_t pads[WINDOW][MAX_PLAYERS];
} MsgAllPads;

// --- reaching the others ---

typedef struct { uint32_t ip; uint16_t port; } Address; // local: ip is the node's number

static int sock = -1;
static void *socbuffer;

static uint32_t now(void) { return (uint32_t)osGetTime(); }

static bool socketsOn(void) {
	if (!socbuffer) {
		socbuffer = memalign(0x1000, 0x40000);
		if (!socbuffer || R_FAILED(socInit(socbuffer, 0x40000))) {
			free(socbuffer);
			socbuffer = NULL;
			net.error = "The Wi-Fi isn't on.";
			return false;
		}
	}
	return true;
}

static void socketsOff(void) {
	if (sock >= 0) close(sock);
	sock = -1;
	if (socbuffer) { socExit(); free(socbuffer); }
	socbuffer = NULL;
}

// port 0: any. (The console refuses to bind the port 0 and choose one itself, as
// a PC does: it's picked here.)
static bool openSocket(uint16_t port) {
	bool open = false;
	sock = socket(AF_INET, SOCK_DGRAM, 0);
	for (int k = 0; sock >= 0 && !open && k < 16; k++) {
		uint16_t p = port ? port : 49152 + (svcGetSystemTick() / 7 + k * 977) % 16000;
		struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(p), .sin_addr.s_addr = INADDR_ANY };
		open = bind(sock, (struct sockaddr *)&a, sizeof a) == 0;
		if (port) break;
	}
	if (!open) {
		static char why[48];
		snprintf(why, sizeof why, "The network doesn't answer (%d).", errno);
		net.error = why;
		return false;
	}
	fcntl(sock, F_SETFL, fcntl(sock, F_GETFL, 0) | O_NONBLOCK);
	return true;
}

#ifdef __3DS__
#define WLAN_ID 0x53534633 // this game's
#define PASS "ssf_3ds"
static udsBindContext bound;
static bool udson, udsnetwork;
static udsNetworkStruct found[NET_ROOMS];

static bool udsOn(const char *name) {
	if (!udson && R_FAILED(udsInit(0x3000, name))) { net.error = "The local wireless isn't on."; return false; }
	udson = true;
	return true;
}
static void udsOff(void) {
	if (udsnetwork) {
		if (net.host) udsDestroyNetwork();
		else udsDisconnectNetwork();
		udsUnbind(&bound);
	}
	udsnetwork = false;
	if (udson) udsExit();
	udson = false;
}
static bool udsHost(const char *name) {
	udsNetworkStruct n;
	if (!udsOn(name)) return false;
	udsGenerateDefaultNetworkStruct(&n, WLAN_ID, 0, MAX_PLAYERS);
	if (R_FAILED(udsCreateNetwork(&n, PASS, sizeof PASS, &bound, 1, UDS_DEFAULT_RECVBUFSIZE))) { net.error = "The room couldn't be made."; return false; }
	udsnetwork = true;
	udsSetApplicationData(name, NET_NAME);
	return true;
}
bool netLook(void) {
	netLeave();
	net.error = NULL;
	return udsOn("Player");
}
int netLookStep(void) {
	static uint32_t buffer[0x4000 / 4];
	udsNetworkScanInfo *list = NULL;
	size_t total = 0;
	int n = 0;
	if (R_FAILED(udsScanBeacons(buffer, sizeof buffer, &list, &total, WLAN_ID, 0, NULL, false))) return 0;
	for (size_t i = 0; i < total && n < NET_ROOMS; i++) {
		size_t size = 0;
		char name[NET_NAME] = "";
		if (R_FAILED(udsGetNetworkStructApplicationData(&list[i].network, name, sizeof name, &size)) || !size) continue;
		name[NET_NAME - 1] = 0;
		found[n] = list[i].network;
		memcpy(net_rooms[n].name, name, NET_NAME);
		net_rooms[n++].players = list[i].network.total_nodes;
	}
	free(list);
	return n;
}
static bool udsEnter(int room) {
	if (R_FAILED(udsConnectNetwork(&found[room], PASS, sizeof PASS, &bound, UDS_BROADCAST_NETWORKNODEID, UDSCONTYPE_Client, 1, UDS_DEFAULT_RECVBUFSIZE))) {
		net.error = "The room can't be reached.";
		return false;
	}
	udsnetwork = true;
	return true;
}
// is this node still in the network?
static bool udsThere(uint32_t node) {
	udsConnectionStatus s;
	return R_FAILED(udsGetConnectionStatus(&s)) || (s.node_bitmask >> (node - 1) & 1);
}
static void udsSend(uint32_t node, const void *data, int size) { udsSendTo(node, 1, UDS_SENDFLAG_Default, data, size); }
static int udsReceive(uint32_t *from, void *data, int size) {
	size_t got = 0;
	uint16_t node = 0;
	if (R_FAILED(udsPullPacket(&bound, data, size, &got, &node))) return 0;
	*from = node;
	return got;
}
#else // the PC bench has no local wireless
static bool udsHost(const char *name) { net.error = "The local wireless isn't on."; return false; }
static bool udsEnter(int room) { return false; }
static void udsOff(void) {}
static bool udsThere(uint32_t node) { return true; }
static void udsSend(uint32_t node, const void *data, int size) {}
static int udsReceive(uint32_t *from, void *data, int size) { return 0; }
bool netLook(void) { net.error = "The local wireless isn't on."; return false; }
int netLookStep(void) { return 0; }
#endif

static void sendTo(Address to, const void *data, int size) {
	if (net.kind == NET_LOCAL) { udsSend(to.ip, data, size); return; }
	struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(to.port), .sin_addr.s_addr = to.ip };
	sendto(sock, data, size, 0, (struct sockaddr *)&a, sizeof a);
}

static int receive(Address *from, void *data, int size) {
	if (net.kind == NET_LOCAL) { from->port = 0; return udsReceive(&from->ip, data, size); }
	struct sockaddr_in a = {0};
	socklen_t n = sizeof a;
	int got = recvfrom(sock, data, size, 0, (struct sockaddr *)&a, &n);
	from->ip = a.sin_addr.s_addr;
	from->port = ntohs(a.sin_port);
	return got;
}

// --- the room ---

static struct {
	Address at;
	uint32_t token, heard, id;
	int ping;            // ms, there and back
	uint32_t allhave;    // it has everyone's frames up to this one
	uint32_t hashframe, hash;
} peers[MAX_PLAYERS];    // the host: the players; the others: only [0], the host
static uint32_t token, hosttime, sent, wrongcode, myid;
static char myname[NET_NAME], version[16];
static Thread router;
static uint32_t localip;

// the match's buttons
static uint8_t pads[RING][MAX_PLAYERS];
static uint32_t have[MAX_PLAYERS]; // the frames each one's are here for
static uint32_t all;               // and everyone's
static bool playing[MAX_PLAYERS];
static struct { uint32_t frame, hash; } hashes[8], lasthash;

static void head(Head *h, int type, uint32_t to) { h->magic = MAGIC; h->type = type; h->token = to; }

static void copyName(char *to, const char *from) {
	memset(to, 0, NET_NAME);
	for (int i = 0; i < NET_NAME - 1 && from[i]; i++) to[i] = from[i] >= ' ' && from[i] <= '~' ? from[i] : '?';
}

static void reset(const char *name) {
	netLeave();
	memset(&net, 0, sizeof net);
	memset(peers, 0, sizeof peers);
	copyName(myname, name[0] ? name : "Player");
	snprintf(version, sizeof version, "%s", BUILD_COMMIT);
	sent = 0;
	token = 0;
}

static void routerThread(void *unused) {
	(void)unused;
	char outside[24] = "";
	int open = upnpOpen(localip, outside, sizeof outside);
	memcpy(net.outside, outside, sizeof outside);
	net.open = open;
}

bool netHost(NetKind kind, const char *name) {
	reset(name);
	if (kind == NET_LOCAL ? !udsHost(myname) : !socketsOn() || !openSocket(NET_PORT)) {
		const char *why = net.error;
		udsOff();
		socketsOff();
		net.error = why;
		return false;
	}
	net.kind = kind;
	net.host = true;
	net.phase = NET_LOBBY;
	net.players[0].present = true;
	memcpy(net.players[0].name, myname, NET_NAME);
	srand(now() ^ (uint32_t)svcGetSystemTick());
	net.code = rand() / 7 % 10000;
#ifndef __3DS__
	if (getenv("NETCODE")) net.code = atoi(getenv("NETCODE")); // the bench's
#endif
	if (kind == NET_ONLINE) {
		localip = gethostid();
		struct in_addr a = { .s_addr = localip };
		snprintf(net.address, sizeof net.address, "%s", inet_ntoa(a));
		upnp_stop = false;
		net.open = -1;
		router = threadCreate(routerThread, NULL, 16 * 1024, 0x31, -1, false);
	}
	return true;
}

static bool joining(NetKind kind, Address host, int code) {
	net.kind = kind;
	net.phase = NET_JOINING;
	net.code = code;
	peers[0].at = host;
	myid = (uint32_t)svcGetSystemTick() * 2654435761u ^ now();
	peers[0].heard = now();
	return true;
}

bool netJoin(const char *address, int code, const char *name) {
	reset(name);
	struct in_addr a;
	if (!inet_aton(address, &a)) { net.error = "This isn't an address."; return false; }
	if (!socketsOn() || !openSocket(0)) {
		const char *why = net.error;
		socketsOff();
		net.error = why;
		return false;
	}
	return joining(NET_ONLINE, (Address){ a.s_addr, NET_PORT }, code);
}

bool netEnter(int room, const char *name) {
	Address host = { 1, 0 }; // UDS_HOST_NETWORKNODEID
	copyName(myname, name[0] ? name : "Player");
	snprintf(version, sizeof version, "%s", BUILD_COMMIT);
	memset(&net, 0, sizeof net);
	memset(peers, 0, sizeof peers);
	sent = token = 0;
	if (!udsEnter(room)) { const char *why = net.error; udsOff(); net.error = why; return false; }
	return joining(NET_LOCAL, host, 0);
}

static void closeAll(void) {
	if (router) {
		upnp_stop = true;
		threadJoin(router, U64_MAX);
		threadFree(router);
		router = NULL;
		if (net.open > 0) upnpClose();
	}
	udsOff();
	socketsOff();
}

void netLeave(void) {
	if (net.kind != NET_OFF) {
		Head bye;
		for (int k = 0; k < 3; k++) { // (one may be lost)
			for (int i = 0; i < MAX_PLAYERS; i++) {
				if (net.host ? i == 0 || !net.players[i].present : i != 0) continue;
				head(&bye, MSG_BYE, net.host ? peers[i].token : token);
				sendTo(peers[i].at, &bye, sizeof bye);
			}
			svcSleepThread(20 * 1000 * 1000); // (they have to go before the network's closed)
		}
	}
	closeAll();
	net.kind = NET_OFF;
}

static void over(const char *why) {
	closeAll();
	net.kind = NET_OFF;
	net.error = why;
}

int netCount(void) {
	int n = 0;
	for (int i = 0; i < MAX_PLAYERS; i++) n += net.players[i].present;
	return n;
}

void netPick(int character, bool ready) {
	NetPlayer *p = &net.players[net.me];
	if (p->character != character || p->ready != ready) sent = 0;
	p->character = character;
	p->ready = ready;
}

void netChoosing(bool on) { net.choosing = on; }

// --- the match ---

static void startMatch(void) {
	memset(pads, 0, sizeof pads);
	memset(have, 0, sizeof have);
	memset(hashes, 0xff, sizeof hashes);
	memset(&lasthash, 0xff, sizeof lasthash);
	all = 0;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		playing[i] = net.players[i].present;
		peers[i].allhave = 0;
		peers[i].hashframe = UINT32_MAX;
	}
	net.phase = NET_FIGHT;
	net.outofstep = false;
}

void netRoom(void) {
	net.phase = NET_LOBBY;
	for (int i = 0; i < MAX_PLAYERS; i++) if (net.host || i == net.me) net.players[i].ready = false;
	sent = 0;
}

void netStart(const NetRules *rules) {
	int worst = 0;
	for (int i = 1; i < MAX_PLAYERS; i++) if (net.players[i].present && peers[i].ping > worst) worst = peers[i].ping;
	// (from one player to another through the host, plus a frame for the unsteadiness)
	net.delay = (worst + 32) / 33 + 1;
	if (net.delay < 2) net.delay = 2;
	if (net.delay > 12) net.delay = 12;
	net.rules = *rules;
	net.rules.seed = (uint32_t)svcGetSystemTick() ^ now() * 2654435761u;
	net.match = (net.match + 1) & 255;
	net.choosing = false;
	startMatch();
	sent = 0;
}

static uint8_t pack(const PadState *p) { return p->up | p->down << 1 | p->left << 2 | p->right << 3 | p->control << 4 | p->space << 5; }

static void complete(void) {
	uint32_t n = UINT32_MAX;
	for (int i = 0; i < MAX_PLAYERS; i++) if (playing[i] && have[i] < n) n = have[i];
	if (n == UINT32_MAX) return;
	for (; all < n; all++) // who has left does nothing
		for (int i = 0; i < MAX_PLAYERS; i++) if (!playing[i]) pads[all % RING][i] = 0;
}

int netPushed(void) { return have[net.me]; }
int netComplete(void) { return all; }
bool netPlaying(int i) { return playing[i]; }

void netPush(const PadState *pad) {
	// (nobody can be a whole ring ahead of the others)
	if (have[net.me] - all >= RING / 2) return;
	pads[have[net.me]++ % RING][net.me] = pack(pad);
	if (net.host) complete();
}

bool netTake(int frame, PadState out[MAX_PLAYERS]) {
	if ((uint32_t)frame >= all) return false;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		uint8_t b = pads[frame % RING][i];
		out[i] = (PadState){ .up = b & 1, .down = b >> 1 & 1, .left = b >> 2 & 1, .right = b >> 3 & 1, .control = b >> 4 & 1, .space = b >> 5 & 1 };
	}
	return true;
}

uint32_t netHash(const Match *m) {
	uint32_t h = 2166136261u;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const Fighter *f = &m->f[i];
		uint32_t v[6];
		memcpy(&v[0], &f->x, 4);
		memcpy(&v[1], &f->y, 4);
		memcpy(&v[2], &f->speed, 4);
		v[3] = f->health;
		v[4] = f->lives;
		v[5] = f->pose;
		for (int k = 0; k < 6; k++) h = (h ^ v[k]) * 16777619u;
	}
	return h;
}

void netCheck(int frame, uint32_t hash) {
	if (frame % 32) return;
	hashes[frame / 32 % 8].frame = lasthash.frame = frame;
	hashes[frame / 32 % 8].hash = lasthash.hash = hash;
}

// --- reading ---

static void refuse(Address to, int why) {
	MsgNo no;
	head(&no.h, MSG_NO, 0);
	no.why = why;
	sendTo(to, &no, sizeof no);
}

static void gone(int i) { // the match goes on: its fighter stands there
	net.players[i].present = net.players[i].ready = false;
	playing[i] = false;
	complete();
	sent = 0;
}

static void hostReads(const uint8_t *data, int size, Address from) {
	const Head *h = (const Head *)data;
	if (h->type == MSG_JOIN && size == sizeof(MsgJoin)) {
		MsgJoin j;
		memcpy(&j, data, sizeof j);
		// (asked again: the answer was lost)
		for (int i = 1; i < MAX_PLAYERS; i++)
			if (net.players[i].present && peers[i].at.ip == from.ip && peers[i].at.port == from.port) { sent = 0; return; }
			else if (net.kind == NET_ONLINE && net.players[i].present && peers[i].id == j.id) return; // by another door
		if (net.kind == NET_ONLINE) {
			// one guess every half second, right or wrong: the code can't be tried out
			if (wrongcode && now() - wrongcode < 500) return;
			if (j.code != net.code) { wrongcode = now() | 1; refuse(from, NO_CODE); return; }
		}
		j.version[sizeof j.version - 1] = j.name[NET_NAME - 1] = 0;
		if (strcmp(j.version, version)) { refuse(from, NO_VERSION); return; }
		if (net.phase == NET_FIGHT) { refuse(from, NO_FIGHT); return; }
		for (int i = 1; i < MAX_PLAYERS; i++) {
			if (net.players[i].present) continue;
			memset(&peers[i], 0, sizeof peers[i]);
			memset(&net.players[i], 0, sizeof net.players[i]);
			peers[i].at = from;
			peers[i].id = j.id;
			peers[i].token = (uint32_t)rand() * 2654435761u ^ (uint32_t)svcGetSystemTick();
			peers[i].heard = now();
			net.players[i].present = true;
			copyName(net.players[i].name, j.name);
			sent = 0;
			return;
		}
		refuse(from, NO_ROOM);
		return;
	}
	int i = 1;
	while (i < MAX_PLAYERS && !(net.players[i].present && peers[i].token == h->token && peers[i].at.ip == from.ip && peers[i].at.port == from.port)) i++;
	if (i == MAX_PLAYERS) return;
	peers[i].heard = now();
	if (h->type == MSG_BYE) gone(i);
	else if (h->type == MSG_PICK && size == sizeof(MsgPick)) {
		MsgPick p;
		memcpy(&p, data, sizeof p);
		if (p.character < CHAR_COUNT) net.players[i].character = p.character;
		net.players[i].ready = p.ready;
		if (p.time) {
			int ping = now() - p.time;
			if (ping >= 0 && ping < 5000) peers[i].ping = peers[i].ping ? (peers[i].ping * 7 + ping) / 8 : ping;
		}
	} else if (h->type == MSG_PADS && size == sizeof(MsgPads)) {
		MsgPads p;
		memcpy(&p, data, sizeof p);
		if (net.phase != NET_FIGHT || p.match != net.match || p.count > WINDOW || !playing[i]) return;
		if (p.first > have[i]) return; // a hole: they'll come again
		for (int k = 0; k < p.count; k++) {
			if (p.first + k != have[i] || have[i] - all >= RING / 2) continue;
			pads[have[i]++ % RING][i] = p.pads[k];
		}
		complete();
		if (p.have <= all && p.have > peers[i].allhave) peers[i].allhave = p.have;
		peers[i].hashframe = p.hashframe;
		peers[i].hash = p.hash;
	}
}

static void guestReads(const uint8_t *data, int size, Address from) {
	const Head *h = (const Head *)data;
	if (from.ip != peers[0].at.ip) return;
	if (net.phase == NET_JOINING && net.kind == NET_ONLINE) { // the door that opens is the one
		bool door = false;
		for (int i = 0; i < NET_DOORS; i++) door |= from.port == NET_DOOR(i);
		if (!door || (h->type != MSG_LOBBY && h->type != MSG_NO)) return;
		peers[0].at.port = from.port;
	}
	if (from.port != peers[0].at.port) return;
	if (h->type == MSG_NO && size == sizeof(MsgNo) && net.phase == NET_JOINING) {
		static const char *const why[] = { "Wrong code.", "The room is full.", "The host has another version of the game.", "A match is going on. Try again after it." };
		int w = ((const MsgNo *)data)->why;
		over(why[w > NO_FIGHT ? NO_ROOM : w]);
		return;
	}
	if (net.phase == NET_JOINING && h->type == MSG_LOBBY) token = h->token;
	if (!token || h->token != token) return;
	peers[0].heard = now();
	if (h->type == MSG_BYE) over("The host has left.");
	else if (h->type == MSG_LOBBY && size == sizeof(MsgLobby)) {
		MsgLobby l;
		memcpy(&l, data, sizeof l);
		if (l.you >= MAX_PLAYERS || !l.you) return;
		NetPlayer mine = net.players[l.you];
		bool first = net.phase == NET_JOINING;
		net.me = l.you;
		for (int i = 0; i < MAX_PLAYERS; i++) {
			l.players[i].name[NET_NAME - 1] = 0;
			if (l.players[i].character >= CHAR_COUNT) l.players[i].character = 0;
			net.players[i] = l.players[i];
			if (net.phase == NET_FIGHT && !l.players[i].present) playing[i] = false;
		}
		if (!first) { net.players[net.me].character = mine.character; net.players[net.me].ready = mine.ready; }
		hosttime = l.time;
		net.choosing = l.choosing;
		if (net.phase != NET_FIGHT && l.rules.game < GAME_COUNT) net.rules = l.rules;
		net.outofstep = l.outofstep;
		if (first) { net.phase = NET_LOBBY; net.match = l.phase == NET_FIGHT ? -1 : l.match; }
		if (l.phase == NET_FIGHT && l.match != net.match && l.rules.stage < STAGE_COUNT && l.rules.game < GAME_COUNT) {
			// (everyone's characters are the host's word)
			for (int i = 0; i < MAX_PLAYERS; i++) net.players[i] = l.players[i];
			net.match = l.match;
			net.delay = l.delay;
			net.rules = l.rules;
			startMatch();
		} else if (l.phase == NET_LOBBY) net.phase = NET_LOBBY;
	} else if (h->type == MSG_ALLPADS && size == sizeof(MsgAllPads)) {
		MsgAllPads p;
		memcpy(&p, data, sizeof p);
		if (net.phase != NET_FIGHT || p.match != net.match || p.count > WINDOW) return;
		if (p.have <= have[net.me] && p.have > peers[0].allhave) peers[0].allhave = p.have;
		if (p.first > all) return;
		for (int k = 0; k < p.count; k++) {
			if (p.first + k != all) continue;
			memcpy(pads[all % RING], p.pads[k], MAX_PLAYERS);
			all++;
		}
	}
}

// --- sending ---

static void sendLobby(void) {
	MsgLobby l;
	memset(&l, 0, sizeof l);
	l.phase = net.phase;
	l.match = net.match;
	l.delay = net.delay;
	l.choosing = net.choosing;
	l.outofstep = net.outofstep;
	l.rules = net.rules;
	memcpy(l.players, net.players, sizeof l.players);
	l.time = now() | 1;
	for (int i = 1; i < MAX_PLAYERS; i++) {
		if (!net.players[i].present) continue;
		head(&l.h, MSG_LOBBY, peers[i].token);
		l.you = i;
		sendTo(peers[i].at, &l, sizeof l);
	}
}

static void sendAllPads(void) {
	for (int i = 1; i < MAX_PLAYERS; i++) {
		if (!net.players[i].present || !playing[i]) continue;
		MsgAllPads p;
		memset(&p, 0, sizeof p);
		head(&p.h, MSG_ALLPADS, peers[i].token);
		p.match = net.match;
		p.first = peers[i].allhave;
		p.have = have[i];
		p.count = all - p.first > WINDOW ? WINDOW : all - p.first;
		for (int k = 0; k < p.count; k++) memcpy(p.pads[k], pads[(p.first + k) % RING], MAX_PLAYERS);
		sendTo(peers[i].at, &p, sizeof p);
	}
}

static void sendPads(void) {
	MsgPads p;
	memset(&p, 0, sizeof p);
	head(&p.h, MSG_PADS, token);
	p.match = net.match;
	p.first = peers[0].allhave;
	p.have = all;
	p.count = have[net.me] - p.first > WINDOW ? WINDOW : have[net.me] - p.first;
	for (int k = 0; k < p.count; k++) p.pads[k] = pads[(p.first + k) % RING][net.me];
	p.hashframe = lasthash.frame;
	p.hash = lasthash.hash;
	sendTo(peers[0].at, &p, sizeof p);
}

static void sendPick(void) {
	MsgPick p;
	head(&p.h, MSG_PICK, token);
	p.character = net.players[net.me].character;
	p.ready = net.players[net.me].ready;
	p.time = hosttime;
	hosttime = 0; // (an old one would look like a long way)
	sendTo(peers[0].at, &p, sizeof p);
}

static void sendJoin(void) {
	MsgJoin j;
	memset(&j, 0, sizeof j);
	head(&j.h, MSG_JOIN, 0);
	j.code = net.code;
	memcpy(j.version, version, sizeof version);
	memcpy(j.name, myname, NET_NAME);
	j.id = myid;
	if (net.kind == NET_LOCAL) { sendTo(peers[0].at, &j, sizeof j); return; }
	for (int i = 0; i < NET_DOORS; i++) sendTo((Address){ peers[0].at.ip, NET_DOOR(i) }, &j, sizeof j);
}

void netUpdate(void) {
	static uint8_t data[1024];
	static unsigned tick;
	if (net.kind == NET_OFF) return;
	tick++;
	for (int k = 0; k < 64 && net.kind != NET_OFF; k++) {
		Address from = {0};
		int size = receive(&from, data, sizeof data);
		if (size <= 0) break;
		if (size < (int)sizeof(Head) || ((Head *)data)->magic != MAGIC) continue;
		if (net.host) hostReads(data, size, from);
		else guestReads(data, size, from);
	}
	if (net.kind == NET_OFF) return;
	uint32_t t = now();
	if (net.host) {
		for (int i = 1; i < MAX_PLAYERS; i++) {
			if (!net.players[i].present) continue;
			if (t - peers[i].heard > TIMEOUT || (net.kind == NET_LOCAL && tick % 30 == 0 && !udsThere(peers[i].at.ip))) { gone(i); continue; }
			uint32_t f = peers[i].hashframe;
			if (net.phase == NET_FIGHT && f != UINT32_MAX && hashes[f / 32 % 8].frame == f && hashes[f / 32 % 8].hash != peers[i].hash && !net.outofstep) {
				net.outofstep = true;
				sent = 0;
			}
		}
		if (!sent || t - sent >= 100) { sendLobby(); sent = t | 1; }
		if (net.phase == NET_FIGHT && tick % 2 == 0) sendAllPads();
	} else {
		if (t - peers[0].heard > (net.phase == NET_JOINING ? 8000 : TIMEOUT)) {
			over(net.phase == NET_JOINING ? "Nobody answers at this address." : "The host doesn't answer any more.");
			return;
		}
		if (!sent || t - sent >= (net.phase == NET_JOINING ? 600 : 100)) {
			if (net.phase == NET_JOINING) sendJoin();
			else sendPick();
			sent = t | 1;
		}
		if (net.phase == NET_FIGHT && tick % 2 == 0) sendPads();
	}
}
