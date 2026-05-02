// Stage 3: Server handles multiple clients at the same time.
//
// What this checks:
//   - Open 5 TCP connections in parallel.
//   - Each one sends PING, expects PONG.
//   - Confirms the server is using threads (or fork/select), not a single
//     blocking accept loop. If it were single-threaded, only the first
//     client would get a reply; the others would time out.

#include "test_helpers.h"
#include <CUnit/Basic.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

#define NUM_CLIENTS 5

// Thread function: connect, PING, verify PONG, store result.
typedef struct {
    int  client_id;
    int  ok;          // set to 1 if reply was correct
} ClientResult;

static void *client_thread(void *arg) {
    ClientResult *r = (ClientResult *)arg;
    r->ok = 0;

    int fd = connect_to_server();
    const char *request = "*1\r\n$4\r\nPING\r\n";
    send_all(fd, request, strlen(request));

    char reply[64];
    int n = recv_some(fd, reply, sizeof(reply));
    close(fd);

    if (n == 7 && memcmp(reply, "+PONG\r\n", 7) == 0) {
        r->ok = 1;
    }
    return NULL;
}

static void test_concurrent_clients(void) {
    pthread_t threads[NUM_CLIENTS];
    ClientResult results[NUM_CLIENTS];

    // Spawn all clients at once.
    for (int i = 0; i < NUM_CLIENTS; i++) {
        results[i].client_id = i;
        pthread_create(&threads[i], NULL, client_thread, &results[i]);
    }

    // Wait for all of them.
    for (int i = 0; i < NUM_CLIENTS; i++) {
        pthread_join(threads[i], NULL);
    }

    // Every client should have gotten +PONG\r\n.
    for (int i = 0; i < NUM_CLIENTS; i++) {
        CU_ASSERT_EQUAL_FATAL(results[i].ok, 1);
    }
}

int main(void) {
    if (CU_initialize_registry() != CUE_SUCCESS) return CU_get_error();

    CU_pSuite s = CU_add_suite("Stage 3 — concurrent clients", NULL, NULL);
    CU_add_test(s, "5 clients in parallel each get PONG", test_concurrent_clients);

    start_server();
    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();
    int failures = (int)CU_get_number_of_failures();
    stop_server();

    CU_cleanup_registry();
    return failures == 0 ? 0 : 1;
}
