#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>

#define BEAT() usleep(200000) /* pause so each syscall sound can be heard clearly */

int main(void) {
    printf("[TARGET: network_activity] Starting local network socket operations...\n");

    // Socketpair testing (socket, send, recv, close)
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0) {
        BEAT();
        const char *msg = "Network test packet";
        send(sv[0], msg, strlen(msg), 0);
        BEAT();

        char buf[64];
        recv(sv[1], buf, sizeof(buf), 0);
        BEAT();

        close(sv[0]);
        BEAT();
        close(sv[1]);
        BEAT();
    }

    // Local IPv4 socket creation test (socket, bind, listen, close)
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    BEAT();
    if (sock >= 0) {
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        addr.sin_port = 0; // OS assigns available ephemeral port

        bind(sock, (struct sockaddr *)&addr, sizeof(addr));
        BEAT();
        listen(sock, 1);
        BEAT();
        close(sock);
        BEAT();
    }

    printf("[TARGET: network_activity] Network operations completed.\n");
    return 0;
}
