// test_helpers.c — implementation of test_helpers.h.
//
// All test files link against this so they can:
//   1. Spawn the server (via fork+exec of ../build_redis)
//   2. Open a TCP connection to it
//   3. Send/receive raw bytes
// without each test reinventing the wheel.

#include "test_helpers.h"

#include <CUnit/Basic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>

#define PORT 6379
#define HOST "127.0.0.1"
// Path to the server binary, relative to the tests/ directory where the
// test binaries are run from.
#define BIN_PATH "../redis"

static pid_t server_pid = -1;

// Kill anything currently bound to the port. Lets a test re-run cleanly
// even if a previous run left a process behind.
static void free_port(void) {
    char cmd[256];
    snprintf(cmd, sizeof(cmd),
             "lsof -nP -i :%d -t 2>/dev/null | xargs kill -9 2>/dev/null", PORT);
    system(cmd);
    usleep(200 * 1000);  // 200ms — let the kernel release the port
}

// Try to connect to the server. Returns fd, or -1 on failure.
// Used by start_server() to poll until the server is ready to accept.
static int try_connect(void) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) return -1;

    struct sockaddr_in addr = {
        .sin_family = AF_INET,
        .sin_port = htons(PORT),
    };
    inet_pton(AF_INET, HOST, &addr.sin_addr);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
        return fd;
    }
    close(fd);
    return -1;
}

void start_server(void) {
    free_port();

    server_pid = fork();
    if (server_pid == -1) {
        CU_FAIL_FATAL("fork() failed");
    }

    if (server_pid == 0) {
        // child: become the server
        // redirect stdout/stderr so server logs don't pollute test output
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull != -1) {
            dup2(devnull, 1);
            dup2(devnull, 2);
            close(devnull);
        }
        execl(BIN_PATH, BIN_PATH, (char *)NULL);
        // if exec fails:
        fprintf(stderr, "exec %s failed: %s\n", BIN_PATH, strerror(errno));
        _exit(127);
    }

    // parent: poll until the server starts accepting
    for (int i = 0; i < 30; i++) {
        int fd = try_connect();
        if (fd != -1) {
            close(fd);
            return;
        }
        usleep(100 * 1000);  // 100ms between attempts → up to 3s total
    }

    CU_FAIL_FATAL("server did not start within 3 seconds");
}

void stop_server(void) {
    if (server_pid > 0) {
        kill(server_pid, SIGTERM);
        // Reap so we don't leave a zombie behind.
        waitpid(server_pid, NULL, 0);
        server_pid = -1;
    }
    free_port();
}

int connect_to_server(void) {
    int fd = try_connect();
    if (fd == -1) {
        CU_FAIL_FATAL("could not connect to server");
    }
    return fd;
}

void send_all(int fd, const char *buf, int len) {
    int sent = 0;
    while (sent < len) {
        int n = send(fd, buf + sent, len - sent, 0);
        if (n <= 0) CU_FAIL_FATAL("send failed");
        sent += n;
    }
}

int recv_some(int fd, char *buf, int max_len) {
    // Set a 1-second receive timeout so a stuck server doesn't hang the test.
    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    int n = recv(fd, buf, max_len, 0);
    if (n < 0) return 0;
    return n;
}

void send_recv(const char *request, int request_len,
               char *reply_buf, int reply_buf_size, int *reply_len) {
    int fd = connect_to_server();
    send_all(fd, request, request_len);
    *reply_len = recv_some(fd, reply_buf, reply_buf_size);
    close(fd);
}
