/* fork_chain DEPTH [SECONDS]
 * Builds a chain of DEPTH processes, each the parent of the next (a very deep
 * process tree), then the last one sleeps. Kill the whole chain with
 *   kill -- -<pgid>   (all share the first process's process group)
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv) {
    const int depth = argc > 1 ? atoi(argv[1]) : 1000;
    const int seconds = argc > 2 ? atoi(argv[2]) : 120;
    setpgid(0, 0);
    printf("%d\n", (int)getpid());
    fflush(stdout);
    for (int level = 1; level < depth; ++level) {
        const pid_t child = fork();
        if (child < 0) {
            perror("fork");
            break;
        }
        if (child > 0) { /* parent: stay alive as long as the child */
            int status;
            waitpid(child, &status, 0);
            return 0;
        }
    }
    sleep(seconds);
    return 0;
}
