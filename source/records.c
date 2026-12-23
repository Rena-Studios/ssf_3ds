#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "records.h"
#include "stage.h"

Save save;

const char *const record_ids[RECORD_CHARS] = {
	"blade", "captainfalcon", "fox", "kirby", "knuckles", "link", "mario", "megaman", "pikachu", "samus", "sonic", "tails",
	"zelda", "blue", "cloud", "crono", "gameandwatch", "inuyasha", "jigglypuff", "lloyd", "luigi", "mewtwo", "mrincredible",
	"naruto", "shadow", "supersonic", "younglink", "zero",
};
const char *const record_names[RECORD_CHARS] = {
	"Blade", "Captain Falcon", "Fox", "Kirby", "Knuckles", "Link", "Mario", "Megaman", "Pikachu", "Samus", "Sonic", "Tails",
	"Zelda", "Blue", "Cloud", "Crono", "Mr. Game & Watch", "Inuyasha", "Jigglypuff", "Lloyd", "Luigi", "Mewtwo", "Mr. Incredible",
	"Naruto", "Shadow", "Super Sonic", "Young Link", "Zero",
};
#define FIRST_LOCKED 13 // Blue; the ones before are there from the start

// --- the file ---

#ifdef __3DS__
#define SAVE_DIR "sdmc:/3ds/ssf_3ds"
#else
#define SAVE_DIR "sdmc"
#endif
#define SAVE_FILE SAVE_DIR "/save.bin"
#define SAVE_MAGIC 0x31465353u // "SSF1"

static unsigned checksum(const Save *s) {
	const unsigned char *p = (const unsigned char *)s;
	unsigned h = 2166136261u;
	for (size_t i = 0; i < sizeof *s; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}

static void newSave(void) {
	memset(&save, 0, sizeof save);
	save.misc[MISC_CHARACTERS] = 13;
	save.misc[MISC_MAPS] = 6;
	save.misc[MISC_CLASSIC] = 1;
	for (int i = 0; i < RECORD_CHARS; i++) {
		save.chars[i][REC_OPEN] = i < FIRST_LOCKED;
		save.chars[i][REC_TARGETS] = save.chars[i][REC_MAN10] = save.chars[i][REC_MAN100] = -1;
	}
}

static bool readSave(const char *path) {
	struct { unsigned magic, size, sum; } head;
	Save s;
	FILE *f = fopen(path, "rb");
	if (!f) return false;
	bool ok = fread(&head, sizeof head, 1, f) == 1 && head.magic == SAVE_MAGIC && head.size == sizeof s
		&& fread(&s, sizeof s, 1, f) == 1 && head.sum == checksum(&s);
	fclose(f);
	if (ok) save = s;
	return ok;
}

void saveLoad(void) {
	// the last write can have been cut short: the one before it is kept aside
	if (!readSave(SAVE_FILE) && !readSave(SAVE_FILE ".old")) newSave();
	save.misc[MISC_POWERCOUNT]++;
}

bool saveWrite(void) {
	struct { unsigned magic, size, sum; } head = { SAVE_MAGIC, sizeof save, checksum(&save) };
	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);
	FILE *f = fopen(SAVE_FILE ".new", "wb");
	if (!f) return false;
	bool ok = fwrite(&head, sizeof head, 1, f) == 1 && fwrite(&save, sizeof save, 1, f) == 1;
	if (fclose(f)) ok = false;
	if (!ok) return false;
	remove(SAVE_FILE ".old");
	rename(SAVE_FILE, SAVE_FILE ".old");
	return rename(SAVE_FILE ".new", SAVE_FILE) == 0;
}

void saveErase(void) {
	newSave();
	saveWrite();
}

int recordOf(int character) {
	const char *id = chars[character].id;
	if (!strcmp(id, "sheik")) id = "zelda";
	if (!strcmp(id, "metaknight")) id = "kirby";
	for (int i = 0; i < RECORD_CHARS; i++) if (!strcmp(record_ids[i], id)) return i;
	return 0;
}

// --- the unlocks ---

static bool won(const char *id) {
	for (int i = 0; i < RECORD_CHARS; i++) if (!strcmp(record_ids[i], id)) return save.chars[i][REC_OPEN] != 0;
	return true;
}

bool characterOpen(int character) { return ALL_OPEN || save.chars[recordOf(character)][REC_OPEN]; }

bool stageOpen(int stage) {
	if (ALL_OPEN) return true;
	if (stage == STAGE_BATTLEFIELD) return save.misc[MISC_BATTLEFIELD];
	if (stage == STAGE_FD) return save.misc[MISC_FINALDESTINATION];
	return true;
}

static int opened(void) {
	int n = 0;
	for (int i = FIRST_LOCKED; i < RECORD_CHARS; i++) n += save.chars[i][REC_OPEN] != 0;
	return n;
}

void savePercent(void) {
	int maps = (save.misc[MISC_BATTLEFIELD] != 0) + (save.misc[MISC_FINALDESTINATION] != 0), n = opened();
	save.misc[MISC_MAPS] = 6 + maps;
	save.misc[MISC_CHARACTERS] = 13 + n;
	save.misc[MISC_COMPLETE] = floor((n + maps) / 17.0 * 100 + .5);
}

void saveNote(const char *text) {
	char line[160];
	time_t now = time(NULL);
	struct tm *t = localtime(&now);
	int n = snprintf(line, sizeof line, "%d.%d.%d - %02d:%02d\n%s\n", t->tm_mon + 1, t->tm_mday, t->tm_year + 1900, t->tm_hour, t->tm_min, text);
	if (n >= (int)sizeof line) n = sizeof line - 1;
	// the oldest notes go when it's full
	while (strlen(save.special) + n + 1 > SPECIAL_LENGTH) {
		char *p = strchr(save.special, '\n');
		p = p ? strchr(p + 1, '\n') : NULL;
		if (!p) { save.special[0] = 0; break; }
		memmove(save.special, p + 1, strlen(p + 1) + 1);
	}
	strcat(save.special, line);
}

static int byId(const char *id) {
	for (int i = 0; i < CHAR_COUNT; i++) if (!strcmp(chars[i].id, id)) return i;
	return -1;
}

static double score(const char *id, int record) { return save.chars[recordOf(byId(id))][record]; }

int challengerAfter(Won mode, int character, bool lost, bool alllives, int difficulty) {
	const char *me = record_ids[recordOf(character)];
	bool all13 = true, targets = true; // the mode cleared with the 13 first, the targets with all but Mr. Game & Watch
	int record = mode == WON_ADVENTURE ? REC_ADVENTURE : REC_CLASSICMODE;
	for (int i = 0; i < RECORD_CHARS; i++) {
		if (i < FIRST_LOCKED && save.chars[i][record] <= 0) all13 = false;
		if (strcmp(record_ids[i], "gameandwatch") && save.chars[i][REC_TARGETS] <= 0) targets = false;
	}
	switch (mode) {
	case WON_MAN100: return won("cloud") ? -1 : byId("cloud");
	case WON_MINUTE3: return won("crono") ? -1 : byId("crono");
	case WON_TARGETS: return targets && !won("gameandwatch") ? byId("gameandwatch") : -1;
	case WON_CLASSIC:
		if (all13 && !won("mrincredible")) return byId("mrincredible");
		if (!won("younglink") && !strcmp(me, "link")) return byId("younglink");
		if (!lost && !won("supersonic") && !strcmp(me, "sonic")) return byId("supersonic");
		if (targets && !won("gameandwatch")) return byId("gameandwatch");
		return -1;
	case WON_ADVENTURE:
		if (!won("jigglypuff")) return byId("jigglypuff");
		if (all13 && !won("naruto")) return byId("naruto");
		if (targets && !won("gameandwatch")) return byId("gameandwatch");
		if (alllives && !lost && !won("inuyasha")) return byId("inuyasha");
		if (score("knuckles", REC_ADVENTURE) > 0 && score("sonic", REC_ADVENTURE) > 0 && score("tails", REC_ADVENTURE) > 0 && !won("shadow"))
			return byId("shadow");
		if (save.misc[MISC_PLAYTIME] >= 3600 && !won("lloyd")) return byId("lloyd");
		if (score("pikachu", REC_ADVENTURE) > 0 && score("jigglypuff", REC_ADVENTURE) > 0 && !won("mewtwo")) return byId("mewtwo");
		if (difficulty >= 2) {
			if (!strcmp(me, "mario") && !won("luigi")) return byId("luigi");
			if (!strcmp(me, "blade") && !won("blue")) return byId("blue");
			if (!strcmp(me, "megaman") && !won("zero") && !lost) return byId("zero");
		}
		return -1;
	}
	return -1;
}

const char *unlockName(int character) {
	static const char *const names[][2] = {
		{"blue", "Blue"}, {"cloud", "Cloud"}, {"crono", "Crono"}, {"gameandwatch", "Mr. G & W"}, {"inuyasha", "Inuyasha"},
		{"jigglypuff", "Jigglypuff"}, {"lloyd", "Lloyd"}, {"luigi", "Luigi"}, {"mewtwo", "Mewtwo"}, {"mrincredible", "Mr. Incred."},
		{"naruto", "Naruto"}, {"shadow", "Shadow"}, {"supersonic", "Super Sonic"}, {"younglink", "Young Link"}, {"zero", "Zero"},
	};
	for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(chars[character].id, names[i][0])) return names[i][1];
	return chars[character].name;
}

const char *earningsAfter(bool allstar) {
	const char *text = NULL;
	if (allstar) {
		if (!save.misc[MISC_BATTLEFIELD]) { save.misc[MISC_BATTLEFIELD] = 1; text = "Battlefield is unlocked!"; }
	} else if (opened() == RECORD_CHARS - FIRST_LOCKED) {
		if (!save.misc[MISC_FINALDESTINATION]) { save.misc[MISC_FINALDESTINATION] = 1; text = "Final Destination is unlocked!"; }
		else if (!save.misc[MISC_ALLSTAR]) { save.misc[MISC_ALLSTAR] = 1; text = "All-Star Mode is available!"; }
	}
	if (text) saveNote(text);
	return text;
}

// --- a match ---

static int last[MAX_PLAYERS]; // each player's place in the records
static bool versus;
// what each had done the frame before, as Multi-Man's fighters change
static struct { int ch, kills, deaths, suicides, given, taken, healed; } seen[MAX_PLAYERS];

void recordsStart(const Match *m, bool vs) {
	versus = vs;
	memset(seen, 0, sizeof seen);
	for (int i = 0; i < MAX_PLAYERS; i++) {
		if (!m->f[i].exist) continue;
		seen[i].ch = m->f[i].ch;
		last[i] = recordOf(m->f[i].ch);
		if (vs) save.chars[last[i]][REC_MATCHES]++;
	}
	if (!vs) return;
	save.misc[MISC_CONTESTS]++;
	if (m->uselives) save.misc[MISC_STOCKMATCHES]++;
	if (m->timer) save.misc[MISC_TIMEMATCHES]++;
}

void recordsStep(const Match *m) {
	save.misc[MISC_PLAYTIME] += 1 / 30.0;
	if (m->rule != RULE_HOWTO) save.misc[versus ? MISC_VSTIME : MISC_SINGLETIME] += 1 / 30.0;
	for (int i = 0; i < MAX_PLAYERS; i++) {
		const Fighter *f = &m->f[i];
		if (!f->exist) continue;
		double *r = save.chars[last[i]];
#define COUNT(field, rec) do { r[rec] += f->field - seen[i].field; seen[i].field = f->field; } while (0)
		COUNT(kills, REC_KOS);
		COUNT(deaths, REC_FALLS);
		COUNT(suicides, REC_SDS);
		COUNT(given, REC_GIVEN);
		COUNT(taken, REC_TAKEN);
		COUNT(healed, REC_RECOVERED);
		if (m->rule != RULE_CROWD && f->health > r[REC_PEAK]) r[REC_PEAK] = f->health;
		if (f->ch != seen[i].ch) { seen[i].ch = f->ch; last[i] = recordOf(f->ch); r = save.chars[last[i]]; }
		if (f->dead) continue;
		r[REC_TIME] += 1 / 30.0;
		r[REC_PLAYPERCENT] = floor(r[REC_TIME] / save.misc[MISC_PLAYTIME] * 100 + .5);
	}
}

void recordsEnd(const Match *m, int winner) {
	for (int i = 0; i < MAX_PLAYERS && versus; i++)
		if (m->f[i].exist && winner < WIN_DRAW && sameTeam(m, i, winner)) save.chars[last[i]][REC_VICTORIES]++;
	if (winner > WIN_DRAW) save.misc[MISC_RESETS]++;
	savePercent();
	saveWrite();
}

// SSFStatCalc.as
int resultsList(const Match *m, int player, Clear clear, char *text, int size) {
	const Fighter *f = &m->f[player];
	const Stats *s = &f->stats;
	int points = 0, n = 0;
#define LINE(...) do { if (n < size) n += snprintf(text + n, size - n, __VA_ARGS__); } while (0)
#define BONUS(cond, name, value) do { if (cond) { LINE("%s (%d)\n", name, value); points += value; } } while (0)
	text[0] = 0;
	LINE("Points: %d\n", f->points);
	if (m->uselives) LINE("Remaining Lives: %d\n", f->lives);
	LINE("KO's: %d\nKO Score: %d\n", f->kills, f->kills * 500);
	points += f->kills * 500;
	LINE("Falls: %d\nSD's: %d\n", f->deaths, f->suicides);
	BONUS(clear.level, "Level Clear", 5000);
	BONUS(clear.mode == 2, "Adventure Clear", 50000);
	BONUS(clear.mode == 1, "Classic Clear", 50000);
	BONUS(clear.veryhard, "Very Hard Clear", 200000);
	// (0 / 0 is nothing: no bonus)
	float aim = s->attacks ? (float)s->hits / s->attacks : s->hits ? INFINITY : NAN;
	float smash = s->attacks ? (float)s->smashes / s->attacks : s->smashes ? INFINITY : NAN;
	BONUS(s->airs > 0 && !s->smashes && !s->normals && !s->dashes, "Bird of Prey", 4000);
	BONUS(aim >= .75f && aim < 1, "Exceptional Aim", 4000);
	BONUS(aim == 1, "Perfect Aim", 10000);
	if (!s->airs) { LINE("All Ground (6000)\n"); points += 10000; } // (it says 6000 and counts 10000)
	BONUS(s->smashes >= 30 && s->normals >= 30 && s->dashes >= 25, "Lethal Weapon", 7000);
	BONUS(s->smashes >= 60 && s->normals >= 60 && s->dashes >= 25, "Berserker", 3500);
	BONUS(smash >= .85f && smash < 1, "Smash King", 3000);
	BONUS(smash == 1, "Smash Maniac", 3500);
	BONUS(!s->smashes, "Smash-less", 1500);
	int d = f->maxdamage;
	BONUS(d >= 150 && d < 200, "150% Damage", 1000);
	BONUS(d >= 200 && d < 250, "200% Damage", 3000);
	BONUS(d >= 250 && d < 300, "250% Damage", 7000);
	BONUS(d >= 300 && d < 350, "300% Damage", 10000);
	BONUS(d >= 350 && d < 400, "350% Damage", 15000);
	BONUS(d >= 400, "Heavy Damage", 20000);
	BONUS(s->turns <= 15 && s->turns > 0, "Statue", 500);
	BONUS(!s->crouches, "Stiff Knees", 300);
	BONUS(s->crouches >= 50, "Crouch Master", 500);
	BONUS(!s->jumps, "Cement Shoes", 4000);
	BONUS(s->jumps >= 100, "Airhog", 5000);
	BONUS(s->crowds >= 10, "Master of Suspense", 2500);
	BONUS(!s->hurts, "Impervious", 7000);
	BONUS(!s->hurts && !s->attacks, "Switzerland", 12000);
	BONUS(!f->health && !f->dead, "Full Power", 2000);
	if (m->timer) {
		BONUS(m->minutes == 3 && m->seconds == 33, "Lucky Threes", 3330);
		BONUS(m->minutes == 0 && m->seconds == 7, "Lucky Number Seven", 3000);
		BONUS(m->minutes == 0 && m->seconds == 1, "Last Second", 5000);
	}
	if (n > 0 && n < size && text[n - 1] == '\n') text[n - 1] = 0;
	return points - f->deaths * 500 - f->suicides * 500;
}
