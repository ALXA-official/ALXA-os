/*
 * ALXA DE session supervisor. Runs one user session's shell or desktop as a
 * worker process and restarts it if it dies from a signal (a crash or a kill),
 * without a new login. A clean exit (logout, exit command) ends the session.
 * Original code, MIT licensed.
 */
#ifndef MG_SESSION_SUPERVISE_H
#define MG_SESSION_SUPERVISE_H

/* Runs body() in a worker process. Returns the worker's exit status on a clean
 * exit, or -1 when the worker kept crashing (the caller then returns to login). */
int session_supervise(void (*body)(void), const char *name);

#endif
