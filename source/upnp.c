// Asks a home router to send a UDP port to this console, as consoles do
// (UPnP: an SSDP search, then the WANIPConnection service's SOAP calls).
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>
#include <3ds.h>
#include "net.h"

static struct sockaddr_in router;
static char control[132], service[72];

volatile bool upnp_stop;

static bool wait(int s, int events, int ms) {
	struct pollfd p = { .fd = s, .events = events };
	// (the console answers one call at a time: a poll that waits would hold the
	// game's own messages)
	for (; ms > 0 && !upnp_stop; ms -= 20) {
		if (poll(&p, 1, 0) > 0) return p.revents & events;
		svcSleepThread(20 * 1000 * 1000);
	}
	return false;
}

// a request, its whole answer
static int ask(const char *request, char *answer, int size) {
	int s = socket(AF_INET, SOCK_STREAM, 0), n = 0, len = strlen(request), out = 0;
	if (s < 0) return 0;
	fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
	if ((connect(s, (struct sockaddr *)&router, sizeof router) < 0 && errno != EINPROGRESS) || !wait(s, POLLOUT, 2000)) { close(s); return 0; }
	while (out < len && wait(s, POLLOUT, 2000)) {
		int k = send(s, request + out, len - out, 0);
		if (k <= 0) break;
		out += k;
	}
	while (n < size - 1 && wait(s, POLLIN, 2000)) {
		int k = recv(s, answer + n, size - 1 - n, 0);
		if (k <= 0) break;
		n += k;
	}
	close(s);
	answer[n] = 0;
	return n;
}

// <tag>...</tag> after p
static bool inside(const char *p, const char *tag, char *out, int size) {
	char open[48], shut[48];
	snprintf(open, sizeof open, "<%s>", tag);
	snprintf(shut, sizeof shut, "</%s>", tag);
	const char *a = p ? strstr(p, open) : NULL, *b = a ? strstr(a, shut) : NULL;
	if (!b) return false;
	a += strlen(open);
	if (b - a >= size) return false;
	memcpy(out, a, b - a);
	out[b - a] = 0;
	return true;
}

static bool call(const char *action, const char *arguments, char *answer, int size) {
	static char body[1024], request[2048];
	char host[24];
	snprintf(host, sizeof host, "%s", inet_ntoa(router.sin_addr));
	snprintf(body, sizeof body, "<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
		"s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>",
		action, service, arguments, action);
	snprintf(request, sizeof request, "POST %s HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
		"SOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
		control, host, ntohs(router.sin_port), service, action, (int)strlen(body), body);
	return ask(request, answer, size) > 12 && !strncmp(answer + 8, " 200", 4);
}

// "http://a.b.c.d:port/path": where, and the path
static bool address(const char *url, struct sockaddr_in *at, char *path, int size) {
	char host[24];
	int port = 80, n = 0;
	if (strncmp(url, "http://", 7)) return false;
	url += 7;
	n = strcspn(url, ":/\r\n");
	if (n >= (int)sizeof host) return false;
	memcpy(host, url, n);
	host[n] = 0;
	url += n;
	if (*url == ':') { port = atoi(url + 1); url += strcspn(url, "/\r\n"); }
	n = strcspn(url, "\r\n ");
	if (n >= size || !n) return false;
	memcpy(path, url, n);
	path[n] = 0;
	memset(at, 0, sizeof *at);
	at->sin_family = AF_INET;
	at->sin_port = htons(port);
	return inet_aton(host, &at->sin_addr);
}

#define ANSWER 16384 // the router's description

static bool describe(const char *path, char *answer) {
	static const char *const types[] = {
		"urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANPPPConnection:1" };
	char request[256], url[128];
	struct sockaddr_in at;
	snprintf(request, sizeof request, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n\r\n", path, inet_ntoa(router.sin_addr), ntohs(router.sin_port));
	if (!ask(request, answer, ANSWER)) return false;
	for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
		snprintf(service, sizeof service, "%s", types[i]);
		const char *p = strstr(answer, service);
		if (!p || !inside(p, "controlURL", url, sizeof url)) continue;
		if (address(url, &at, control, sizeof control)) router = at;
		else snprintf(control, sizeof control, "%s%s", url[0] == '/' ? "" : "/", url);
		return true;
	}
	return false;
}

static bool search(uint32_t local, char *answer) {
	static const char *const kinds[] = { "urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1", "upnp:rootdevice" };
	int s = socket(AF_INET, SOCK_DGRAM, 0);
	bool ok = false;
	if (s < 0) return false;
	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(1900) };
	inet_aton("239.255.255.250", &to.sin_addr);
	const char *test = getenv("UPNP_AT"); // the PC bench's router
	if (test) { to.sin_port = htons(atoi(test)); inet_aton("127.0.0.1", &to.sin_addr); }
	for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++) {
		char m[256];
		snprintf(m, sizeof m, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: %s\r\n\r\n", kinds[i]);
		sendto(s, m, strlen(m), 0, (struct sockaddr *)&to, sizeof to);
		// and to the usual addresses of a router, for when a search doesn't go through
		for (int k = 0; k < 2 && !test; k++) {
			struct sockaddr_in one = to;
			one.sin_addr.s_addr = htonl((ntohl(local) & 0xffffff00) | (k ? 254 : 1));
			sendto(s, m, strlen(m), 0, (struct sockaddr *)&one, sizeof one);
		}
	}
	for (int k = 0; k < 12 && !ok && wait(s, POLLIN, 2500); k++) {
		char m[1024], path[128];
		struct sockaddr_in from;
		socklen_t size = sizeof from;
		int n = recvfrom(s, m, sizeof m - 1, 0, (struct sockaddr *)&from, &size);
		if (n <= 0) break;
		m[n] = 0;
		for (char *l = m; l && !ok; l = strchr(l, '\n')) {
			while (*l == '\n') l++;
			if (strncasecmp(l, "location:", 9)) { if (!*l) break; continue; }
			l += 9;
			while (*l == ' ') l++;
			// (only what answers is asked, not an address it would give)
			ok = address(l, &router, path, sizeof path) && router.sin_addr.s_addr == from.sin_addr.s_addr && describe(path, answer);
			break;
		}
	}
	close(s);
	return ok;
}

static bool doors[NET_DOORS]; // opened, to be closed

static bool removeDoor(int i, char *answer) {
	char arguments[160];
	snprintf(arguments, sizeof arguments, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>UDP</NewProtocol>", NET_DOOR(i));
	return call("DeletePortMapping", arguments, answer, ANSWER);
}

int upnpOpen(uint32_t local, char *outside, int size) {
	char *answer = malloc(ANSWER), arguments[512];
	struct in_addr a = { .s_addr = local };
	int count = 0;
	outside[0] = 0;
	if (answer && search(local, answer)) {
		if (call("GetExternalIPAddress", "", answer, ANSWER)) inside(answer, "NewExternalIPAddress", outside, size);
		// for four hours; some routers only know "for ever" (0)
		int lease = 14400;
		for (int k = 0; k < NET_DOORS * 2 && !upnp_stop; k++) {
			int i = k / 2;
			if (k % 2 == 0) doors[i] = false;
			else if (doors[i]) continue;
			else if (strstr(answer, ">725<")) lease = 0; // (OnlyPermanentLeasesSupported)
			else removeDoor(i, answer); // (another console's, from before)
			snprintf(arguments, sizeof arguments, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>UDP</NewProtocol>"
				"<NewInternalPort>%d</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
				"<NewPortMappingDescription>ssf_3ds %d</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>", NET_DOOR(i), NET_PORT, inet_ntoa(a), i, lease);
			doors[i] = call("AddPortMapping", arguments, answer, ANSWER);
			count += doors[i];
		}
	}
	free(answer);
	return count;
}

void upnpClose(void) {
	char *answer = malloc(ANSWER);
	upnp_stop = false;
	for (int i = 0; answer && i < NET_DOORS; i++) if (doors[i] && !removeDoor(i, answer)) break;
	free(answer);
}
