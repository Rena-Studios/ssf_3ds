// net: a host and one to three others, each its own process, playing matches
// through real sockets with a bad line (messages late, lost, out of order), with
// random buttons. They must end with the same state, whatever the line.
//   ./net [MATCHES] [LOSS %] [LAG ms]
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <3ds.h>
#include "net.h"

static int loss, lag;
static u64 ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000ull + t.tv_nsec / 1000000; }
// (four times faster than a console)
#define FAST 4
u64 osGetTime(void) { return ms() * FAST; }

// the bad line: what's sent waits here
static struct { u64 at; int s, size; struct sockaddr_in to; char data[1024]; } line[512];
ssize_t __real_sendto(int s, const void *d, size_t n, int f, const struct sockaddr *to, socklen_t l);
ssize_t __wrap_sendto(int s, const void *d, size_t n, int f, const struct sockaddr *to, socklen_t l) {
	if (rand() % 100 < loss) return n;
	for (int i = 0; i < 512; i++) {
		if (line[i].size) continue;
		line[i].at = osGetTime() + lag / 2 + rand() % (lag / 2 + 1);
		line[i].s = dup(s); line[i].size = n; line[i].to = *(const struct sockaddr_in *)to;
		memcpy(line[i].data, d, n);
		return n;
	}
	return n;
}
static void lineStep(void) {
	for (int i = 0; i < 512; i++) if (line[i].size && osGetTime() >= line[i].at) {
		__real_sendto(line[i].s, line[i].data, line[i].size, 0, (struct sockaddr *)&line[i].to, sizeof line[i].to);
		close(line[i].s);
		line[i].size = 0;
	}
}
static void frame(void) { lineStep(); netUpdate(); usleep(16667 / FAST); }

#define LENGTH 1500 // frames of the logic
// one console: how each match ends, written on the pipe
static int console(int me, int count, int matches, int leaver, int out) {
	srand(me * 77 + count);
	if (me) {
		usleep(100000 + me * 30000);
		// a wrong code first
		if (me == 1) {
			netJoin("127.0.0.1", (atoi(getenv("CODE")) + 1) % 10000, "Wrong");
			for (int k = 0; k < 3000 && net.kind; k++) frame();
			if (!net.error || strcmp(net.error, "Wrong code.")) { fprintf(stderr, "the wrong code got in: %s\n", net.error ? net.error : "?"); return 1; }
		}
		char name[16];
		snprintf(name, sizeof name, "P%d", me + 1);
		if (!netJoin("127.0.0.1", atoi(getenv("CODE")), name)) return 1;
	} else {
		if (!netHost(NET_ONLINE, "Host")) { fprintf(stderr, "no host: %s\n", net.error); return 1; }
		net.code = atoi(getenv("CODE"));
	}
	int last = 0;
	for (int g = 0; g < matches; g++) {
		for (int k = 0; net.phase != NET_FIGHT || net.match == last; k++) {
			frame();
			if (net.kind == NET_OFF || k > 6000) { fprintf(stderr, "player %d: match %d never starts (%s)\n", me + 1, g, net.error ? net.error : "?"); return 1; }
			if (net.phase == NET_JOINING) continue;
			if (me) { if (net.phase == NET_LOBBY) netPick((me * 5 + g) % 13, true); continue; }
			netPick(g % 13, true);
			int ready = 0;
			for (int i = 0; i < MAX_PLAYERS; i++) ready += net.players[i].present && net.players[i].ready;
			if (ready == count - (g > 0 && leaver ? 1 : 0) && k > 60) {
				NetRules r = { .game = GAME_FFA, .uselives = true, .lives = 3, .minutes = 2, .knock = 10, .items = 50, .stage = g % STAGE_COUNT };
				netStart(&r);
			}
		}
		last = net.match;
		static Match m;
		MatchSetup s = { .stage = &stages[net.rules.stage], .game = net.rules.game, .uselives = true, .knock = 1, .itemchance = .5f };
		for (int i = 0; i < MAX_PLAYERS; i++) s.p[i] = (typeof(s.p[0])){ .exist = net.players[i].present, .character = net.players[i].character, .lives = 3, .healthdivision = 14 };
		ssfSeed(net.rules.seed);
		matchStart(&m, &s);
		usleep(rand() % 200000); // loading
		PadState pad = {0};
		int stalls = 0;
		for (int t = 0, k = 0; t < LENGTH; k++) {
			frame();
			if (net.kind == NET_OFF || net.outofstep || stalls > 4000) {
				fprintf(stderr, "player %d: match %d stops at %d (%s)\n", me + 1, g, t, net.outofstep ? "out of step" : net.error ? net.error : "stuck");
				return 1;
			}
			if (k % 2) continue;
			if (rand() % 6 == 0) pad = (PadState){ .up = rand() % 5 == 0, .down = rand() % 5 == 0, .left = rand() % 3 == 0, .right = rand() % 3 == 0, .control = rand() % 3 == 0, .space = rand() % 5 == 0 };
			for (int n = 0; n < 2 && t < LENGTH; n++) {
				PadState all[MAX_PLAYERS];
				while (netPushed() <= t + net.delay) { int was = netPushed(); netPush(&pad); if (netPushed() == was) break; }
				if (!netTake(t, all)) { stalls++; break; }
				for (int i = 0; i < MAX_PLAYERS; i++) m.f[i].pad = all[i];
				matchStep(&m);
				netCheck(t, netHash(&m));
				t++;
				if (netComplete() - t < net.delay + 2) break;
			}
			if (leaver && me == leaver && g == 0 && t == 700) { netLeave(); while (true) { lineStep(); bool any = false; for (int i = 0; i < 512; i++) any |= line[i].size; if (!any) return 0; } }
		}
		uint32_t h[3] = { g, netHash(&m), stalls };
		if (write(out, h, sizeof h) != sizeof h) return 1;
		if (!me) { for (int k = 0; k < 200; k++) frame(); netRoom(); } // the others may still need it
	}
	for (int k = 0; k < 200; k++) frame();
	if (!me) netLeave();
	else {
		for (int k = 0; k < 2000 && net.kind; k++) frame();
		if (net.kind || !net.error || strcmp(net.error, "The host has left.")) { fprintf(stderr, "player %d: the host's leaving isn't seen\n", me + 1); return 1; }
	}
	for (int k = 0; k < 60; k++) { lineStep(); usleep(4000); }
	return 0;
}

int main(int argc, char **argv) {
	int matches = argc > 1 ? atoi(argv[1]) : 3, played = 0, problems = 0, stalls = 0;
	loss = argc > 2 ? atoi(argv[2]) : 10;
	lag = argc > 3 ? atoi(argv[3]) : 60;
	setenv("CODE", "4711", 1);
	for (int run = 0; run < 4; run++) { // 2, 3 and 4 players, then one who leaves
		int count = run < 3 ? run + 2 : 3, leaver = run == 3 ? 2 : 0, fds[4][2];
		pid_t pids[4];
		for (int i = 0; i < count; i++) {
			if (pipe(fds[i])) return 1;
			if (!(pids[i] = fork())) _exit(console(i, count, matches, leaver, fds[i][1]));
			close(fds[i][1]);
		}
		uint32_t first[64] = {0};
		for (int i = 0; i < count; i++) {
			uint32_t h[3];
			while (read(fds[i][0], h, sizeof h) == sizeof h) {
				if (!i) { first[h[0]] = h[1]; played++; }
				else if (first[h[0]] != h[1]) { printf("problem: %d players, match %d: player %d has another end\n", count, h[0], i + 1); problems++; }
				stalls += h[2];
			}
			int status = 0;
			waitpid(pids[i], &status, 0);
			if (status) problems++;
		}
	}
	printf("net: %d matches of 2 to 4 players, %d problems\n", played, problems);
	fprintf(stderr, "(%d waits)\n", stalls);
	return problems != 0;
}
