// Stage 1: Server responds to a single PING with +PONG\r\n.
//
// What this checks:
//   - Server binds and accepts a connection.
//   - Sends back exactly "+PONG\r\n" when given a RESP-encoded PING.

#include "test_helpers.h"
#include <CUnit/Basic.h>
#include <string.h>

// Helper: build a PING RESP request and verify the response is +PONG\r\n.
static void test_ping_returns_pong(void) {
    const char *request = "*1\r\n$4\r\nPING\r\n";
    char reply[64];
    int reply_len;

    send_recv(request, strlen(request), reply, sizeof(reply), &reply_len);

    // Expected: "+PONG\r\n" (7 bytes)
    CU_ASSERT_EQUAL(reply_len, 7);
    CU_ASSERT_NSTRING_EQUAL(reply, "+PONG\r\n", 7);
}

int main(void) {
    if (CU_initialize_registry() != CUE_SUCCESS) return CU_get_error();

    CU_pSuite s = CU_add_suite("Stage 1 — PING", NULL, NULL);
    CU_add_test(s, "PING returns +PONG\\r\\n", test_ping_returns_pong);

    start_server();
    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();
    int failures = (int)CU_get_number_of_failures();
    stop_server();

    CU_cleanup_registry();
    return failures == 0 ? 0 : 1;
}
