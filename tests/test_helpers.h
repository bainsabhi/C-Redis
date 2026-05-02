// test_helpers.h
//
// Shared utilities for the per-stage CUnit test files.
// Hides the boilerplate of starting/stopping the server and talking to it
// over TCP, so each stage's test file can just focus on what it's testing.

#ifndef TEST_HELPERS_H
#define TEST_HELPERS_H

#include <sys/types.h>

// ---------- server lifecycle ----------

// Compile and launch ./build_redis as a child process. Waits until the
// server is listening on PORT (or times out and aborts the test).
// Stores the child pid for stop_server() to kill later.
void start_server(void);

// Kill the server child process started by start_server().
void stop_server(void);

// ---------- TCP / RESP helpers ----------

// Open a TCP connection to localhost:PORT. Returns the connected fd, or
// aborts the test on failure.
int connect_to_server(void);

// Send raw bytes on fd. Aborts on failure.
void send_all(int fd, const char *buf, int len);

// Read up to max_len bytes into buf. Returns number read.
// Sets a small timeout so the test doesn't hang forever if the server
// never replies.
int recv_some(int fd, char *buf, int max_len);

// Convenience: send a RESP request, read one response, return both.
// `request` must be a complete RESP-encoded command (e.g. "*1\r\n$4\r\nPING\r\n").
// `request_len` is its byte length (NOT strlen — RESP can contain \0).
// `reply_buf` is filled with the server's response; *reply_len is set to
// the number of bytes actually received.
void send_recv(const char *request, int request_len,
               char *reply_buf, int reply_buf_size, int *reply_len);

#endif
