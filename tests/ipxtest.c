/* ipxtest recv NET PORT | ipxtest send NET NODE(12 hex) PORT MSG
 * ipxtest hold NET COUNT SECONDS   (bind COUNT sockets, then sleep)
 * ipxtest chunk FILE SIZE          (read FILE in SIZE-byte read() calls, print line count) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <fcntl.h>
#include <netipx/ipx.h>

int main(int argc, char **argv)
{
	struct sockaddr_ipx a = { .sipx_family = AF_IPX };
	int s = socket(AF_IPX, SOCK_DGRAM, 0);
	char buf[600];

	if (s < 0) { perror("socket"); return 1; }
	if (argc == 4 && !strcmp(argv[1], "recv")) {
		socklen_t l = sizeof(a);
		a.sipx_network = htonl(strtoul(argv[2], 0, 16));
		a.sipx_port = htons(strtoul(argv[3], 0, 16));
		if (bind(s, (void *)&a, sizeof(a))) { perror("bind"); return 1; }
		alarm(10);
		ssize_t n = recvfrom(s, buf, sizeof(buf) - 1, 0, (void *)&a, &l);
		if (n < 0) { perror("recv"); return 1; }
		buf[n] = 0;
		printf("RECV '%s' from %08X:%02X%02X%02X%02X%02X%02X:%04X\n", buf, ntohl(a.sipx_network),
		       a.sipx_node[0], a.sipx_node[1], a.sipx_node[2], a.sipx_node[3], a.sipx_node[4], a.sipx_node[5],
		       ntohs(a.sipx_port));
		return 0;
	}
	if (argc == 6 && !strcmp(argv[1], "send")) {
		struct sockaddr_ipx b = { .sipx_family = AF_IPX };
		if (bind(s, (void *)&b, sizeof(b))) { perror("bind"); return 1; }
		a.sipx_network = htonl(strtoul(argv[2], 0, 16));
		for (int i = 0; i < 6; i++) sscanf(argv[3] + 2 * i, "%2hhx", &a.sipx_node[i]);
		a.sipx_port = htons(strtoul(argv[4], 0, 16));
		if (sendto(s, argv[5], strlen(argv[5]), 0, (void *)&a, sizeof(a)) < 0) { perror("send"); return 1; }
		printf("SENT\n");
		return 0;
	}
	if (argc == 5 && !strcmp(argv[1], "hold")) {
		int n = atoi(argv[3]);
		for (int i = 0; i < n; i++) {
			int t = socket(AF_IPX, SOCK_DGRAM, 0);
			struct sockaddr_ipx h = { .sipx_family = AF_IPX };
			h.sipx_network = htonl(strtoul(argv[2], 0, 16));
			if (t < 0 || bind(t, (void *)&h, sizeof(h))) { perror("hold bind"); return 1; }
		}
		printf("HOLD %d\n", n);
		fflush(stdout);
		sleep(atoi(argv[4]));
		return 0;
	}
	if (argc == 4 && !strcmp(argv[1], "chunk")) {
		int fd = open(argv[2], O_RDONLY), lines = 0;
		size_t sz = strtoul(argv[3], 0, 0);
		char *b = malloc(sz);
		ssize_t r;
		if (fd < 0 || !b) { perror("chunk"); return 1; }
		while ((r = read(fd, b, sz)) > 0)
			for (ssize_t k = 0; k < r; k++)
				lines += b[k] == '\n';
		printf("CHUNK %zu LINES %d\n", sz, lines);
		return r < 0;
	}
	if (argc == 2 && !strcmp(argv[1], "probe")) { printf("SOCKET OK\n"); return 0; }
	return 2;
}
