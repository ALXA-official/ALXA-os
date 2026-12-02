/*
 * ALXA DE session supervisor (see supervise.h).
 * Restart policy: a worker killed by a signal is restarted after one second.
 * After SUP_MAX_CRASHES crashes in a row the supervisor gives up. A worker that
 * ran for SUP_STABLE_SECS before crashing resets the count, so occasional
 * crashes do not end the session.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "session/supervise.h"

#define SUP_MAX_CRASHES 5
#define SUP_STABLE_SECS 60

int session_supervise(void (*body)(void), const char *name) {
    int crashes = 0;
    for (;;) {
        time_t started = time(NULL);
        pid_t w = fork();
        if (w < 0) {
            fprintf(stderr, "%s: cannot start (fork failed)\n", name);
            return -1;
        }
        if (w == 0) {
            body();
            _exit(0);
        }
        int st = 0;
        while (waitpid(w, &st, 0) < 0) {
            if (errno != EINTR) return -1;
        }
        if (!WIFSIGNALED(st))
            return WIFEXITED(st) ? WEXITSTATUS(st) : 0;      /* clean exit: session over */

        if (time(NULL) - started >= SUP_STABLE_SECS) crashes = 0;
        crashes++;
        fprintf(stderr, "%s: worker stopped by signal %d (crash %d of %d), restarting\n",
                name, WTERMSIG(st), crashes, SUP_MAX_CRASHES);
        if (crashes >= SUP_MAX_CRASHES) {
            fprintf(stderr, "%s: too many crashes, returning to login\n", name);
            return -1;
        }
        sleep(1);
    }
}
