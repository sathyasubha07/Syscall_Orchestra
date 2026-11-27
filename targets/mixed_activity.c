#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <string.h>

#define BEAT() usleep(200000) /* pause so each syscall sound can be heard clearly */

int main(void) {
    printf("[TARGET: mixed_activity] Starting mixed workload (file, memory, process, network)...\n");

    // 1. Memory activity (mmap, brk, munmap)
    size_t mem_size = 4096 * 4;
    void *ptr = mmap(NULL, mem_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    BEAT();
    if (ptr != MAP_FAILED) {
        memset(ptr, 0xAB, mem_size);
        munmap(ptr, mem_size);
        BEAT();
    }
    void *b_ptr = malloc(1024);
    if (b_ptr) free(b_ptr);

    // 2. File activity (open, write, read, close)
    const char *fname = "mixed_test.tmp";
    int fd = open(fname, O_CREAT | O_RDWR | O_TRUNC, 0600);
    BEAT();
    if (fd >= 0) {
        write(fd, "Syscall Orchestra Mixed Test\n", 29);
        BEAT();
        lseek(fd, 0, SEEK_SET);
        BEAT();
        char buf[64];
        read(fd, buf, sizeof(buf));
        BEAT();
        close(fd);
        BEAT();
        unlink(fname);
        BEAT();
    }

    // 3. Network activity (socket, socketpair)
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0) {
        BEAT();
        write(sv[0], "ping", 4);
        BEAT();
        char nbuf[16];
        read(sv[1], nbuf, sizeof(nbuf));
        BEAT();
        close(sv[0]);
        BEAT();
        close(sv[1]);
        BEAT();
    }

    // 4. Process activity (fork, waitpid)
    pid_t pid = fork();
    if (pid == 0) {
        _exit(0);
    } else if (pid > 0) {
        int status;
        waitpid(pid, &status, 0);
        BEAT();
    }

    printf("[TARGET: mixed_activity] Mixed workload completed.\n");
    return 0;
}
