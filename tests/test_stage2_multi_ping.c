// Stage 2: Server handles multiple PINGs on the same connection.
//
// What this checks:
//   - One TCP connection.
//   - Send PING three times in a row, expect three PONGs.
//   - Server's recv/send loop must not hang up after the first reply.

#include "test_helpers.h"
#include <CUnit/Basic.h>
#include <string.h>
#include <unistd.h>

static void test_three_pings_one_connection(void) {
    int fd = connect_to_server();
    const char *request = "*1\r\n$4\r\nPING\r\n";
    char reply[64];

    for (int i = 0; i < 3; i++) {
        send_all(fd, request, strlen(request));
        int n = recv_some(fd, reply, sizeof(reply));
        CU_ASSERT_EQUAL(n, 7);
        CU_ASSERT_NSTRING_EQUAL(reply, "+PONG\r\n", 7);
    }

    close(fd);
}

int main(void) {
    if (CU_initialize_registry() != CUE_SUCCESS) return CU_get_error();

    CU_pSuite s = CU_add_suite("Stage 2 — multiple PINGs on one connection", NULL, NULL);
    CU_add_test(s, "3 PINGs on one connection -> 3 PONGs",
                test_three_pings_one_connection);

    start_server();
    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();
    int failures = (int)CU_get_number_of_failures();
    stop_server();

    CU_cleanup_registry();
    return failures == 0 ? 0 : 1;
}
