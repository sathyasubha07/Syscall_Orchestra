#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

#define BEAT() usleep(200000) /* pause so each syscall sound can be heard clearly */

int main(void) {
    printf("[TARGET: process_activity] Starting process creation operations...\n");

    for (int i = 0; i < 3; i++) {
        pid_t pid = fork();
        if (pid == 0) {
            // Child process calls execve on /bin/true or exits
            char *argv[] = { "/bin/true", NULL };
            execv("/bin/true", argv);
            _exit(0);
        } else if (pid > 0) {
            // Parent process waits
            int status;
            waitpid(pid, &status, 0);
        }
        BEAT();
        BEAT();
    }

    printf("[TARGET: process_activity] Process operations completed.\n");
    return 0;
}
