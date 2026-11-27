#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>

#define BEAT() usleep(200000) /* pause so each syscall sound can be heard clearly */

int main(void) {
    printf("[TARGET: file_activity] Starting file I/O operations...\n");

    const char *tmp_filename = "test_syscall_orchestra.tmp";

    for (int i = 0; i < 5; i++) {
        // Open/Openat
        int fd = open(tmp_filename, O_CREAT | O_RDWR | O_TRUNC, 0644);
        BEAT();
        if (fd >= 0) {
            // Write
            const char *msg = "Hello from Syscall Orchestra file activity!\n";
            write(fd, msg, strlen(msg));
            BEAT();

            // Seek & Read
            lseek(fd, 0, SEEK_SET);
            BEAT();
            char buf[128];
            read(fd, buf, sizeof(buf));
            BEAT();

            // Close
            close(fd);
            BEAT();
        }
    }

    // Clean up temporary file
    unlink(tmp_filename);

    printf("[TARGET: file_activity] File I/O operations completed.\n");
    return 0;
}
