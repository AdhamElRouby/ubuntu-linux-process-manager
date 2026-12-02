/* make_zombies COUNT [SECONDS]
 * Forks COUNT children that exit at once and never reaps them, so they stay
 * zombies (state Z) until this parent exits.
 */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char **argv) {
    const int count = argc > 1 ? atoi(argv[1]) : 100;
    const int seconds = argc > 2 ? atoi(argv[2]) : 120;
    printf("%d\n", (int)getpid());
    fflush(stdout);
    for (int i = 0; i < count; ++i) {
        const pid_t child = fork();
        if (child == 0) {
            _exit(0);
        }
        if (child < 0) {
            perror("fork");
            break;
        }
    }
    sleep(seconds);
    return 0;
}
