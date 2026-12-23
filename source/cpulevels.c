#include "chars.h"

// p2level 1 to 9, from the "Lvl" chip's enterFrame in VS Mode
const CpuLevel cpu_levels[10] = {
	{50, 150, 0, 0, 0, 0}, // Training's, with "CPU Attack" off
	{150, 10, .05f, .02f, .02f, .25f},
	{120, 20, .1f, .05f, .05f, .5f},
	{110, 30, .2f, .08f, .1f, .8f},
	{100, 50, .3f, .1f, .15f, .9f},
	{90, 70, .4f, .15f, .25f, 1},
	{80, 80, .5f, .18f, .2f, 1},
	{70, 100, .6f, .2f, .25f, 1},
	{60, 125, .8f, .23f, .3f, 1},
	{50, 150, 1, .25f, .35f, 1},
};
