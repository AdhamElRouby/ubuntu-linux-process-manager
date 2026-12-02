/* spawn_many COUNT [SECONDS]
 * Forks COUNT small sleeping children (no exec, so each costs very little memory).
 * All share one process group: stop them with  kill -- -<pgid>
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
    const int count = argc > 1 ? atoi(argv[1]) : 1000;
    const int seconds = argc > 2 ? atoi(argv[2]) : 120;
    setpgid(0, 0);
    printf("%d\n", (int)getpid());
    fflush(stdout);
    int made = 0;
    for (int i = 0; i < count; ++i) {
        const pid_t child = fork();
        if (child == 0) {
            sleep(seconds);
            _exit(0);
        }
        if (child < 0) {
            perror("fork");
            break;
        }
        ++made;
    }
    fprintf(stderr, "spawned %d children\n", made);
    sleep(seconds);
    return 0;
}
