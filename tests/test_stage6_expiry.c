// Stage 6: SET with PX (expiry in milliseconds).
//
// Codecrafters' "Expiry" stage adds an optional argument to SET:
//
//     SET <key> <value> PX <milliseconds>
//
// What the grader checks:
//   1. SET ... PX ms          → returns +OK\r\n  (same reply as plain SET)
//   2. GET before ms elapses  → returns the value as a RESP bulk string
//   3. GET after  ms elapses  → returns the null bulk string $-1\r\n
//
// PX is case-insensitive (PX, px, Px). Values without PX never expire.
//
// We deliberately do NOT test:
//   - EX (seconds), EXAT, PXAT — Codecrafters only requires PX in this stage
//   - Negative or zero PX — undefined in the stage spec
//
// Timing notes:
//   We use a short PX (100 ms) and sleep ~150 ms before re-GETting. That
//   gives the server enough wall-clock margin without making the test slow.

#include "test_helpers.h"
#include <CUnit/Basic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// -----------------------------------------------------------------------------
// Helpers — RESP request builders + response asserters.

// Build "SET <key> <value>" (no PX) — for baseline / control tests.
static int build_set(const char *key, const char *val, char *out, int out_size) {
    return snprintf(out, out_size,
                    "*3\r\n$3\r\nSET\r\n$%zu\r\n%s\r\n$%zu\r\n%s\r\n",
                    strlen(key), key, strlen(val), val);
}

// Build "SET <key> <value> PX <ms>".
// RESP encodes it as a 5-element array: SET, key, value, PX, ms.
static int build_set_px(const char *key, const char *val, const char *ms,
                        char *out, int out_size) {
    return snprintf(out, out_size,
                    "*5\r\n$3\r\nSET\r\n$%zu\r\n%s\r\n$%zu\r\n%s\r\n"
                    "$2\r\nPX\r\n$%zu\r\n%s\r\n",
                    strlen(key), key, strlen(val), val, strlen(ms), ms);
}

static int build_get(const char *key, char *out, int out_size) {
    return snprintf(out, out_size,
                    "*2\r\n$3\r\nGET\r\n$%zu\r\n%s\r\n",
                    strlen(key), key);
}

static int send_cmd(int fd, const char *req, int req_len, char *reply, int reply_size) {
    send_all(fd, req, req_len);
    return recv_some(fd, reply, reply_size);
}

static void assert_ok(const char *reply, int reply_len) {
    CU_ASSERT_EQUAL(reply_len, 5);
    CU_ASSERT_NSTRING_EQUAL(reply, "+OK\r\n", 5);
}

static void assert_bulk(const char *reply, int reply_len, const char *expected) {
    char want[1024];
    int want_len = snprintf(want, sizeof(want),
                            "$%zu\r\n%s\r\n", strlen(expected), expected);
    CU_ASSERT_EQUAL(reply_len, want_len);
    CU_ASSERT_NSTRING_EQUAL(reply, want, want_len);
}

static void assert_nil(const char *reply, int reply_len) {
    CU_ASSERT_EQUAL(reply_len, 5);
    CU_ASSERT_NSTRING_EQUAL(reply, "$-1\r\n", 5);
}

// Sleep for `ms` milliseconds.
static void sleep_ms(int ms) {
    usleep(ms * 1000);
}

// -----------------------------------------------------------------------------
// Test cases.

// 1. Codecrafters: SET ... PX 100 returns +OK (same reply as plain SET).
static void test_set_px_returns_ok(void) {
    int fd = connect_to_server();
    char req[256], reply[64];

    int n = build_set_px("k", "v", "100", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));

    assert_ok(reply, reply_len);
    close(fd);
}

// 2. Codecrafters: GET before the key expires returns the value.
static void test_get_before_expiry(void) {
    int fd = connect_to_server();
    char req[256], reply[256];

    int n = build_set_px("alive", "yes", "500", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    // Read it back immediately — well within the 500 ms window.
    n = build_get("alive", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));

    assert_bulk(reply, reply_len, "yes");
    close(fd);
}

// 3. Codecrafters: GET after the key expires returns $-1\r\n.
static void test_get_after_expiry(void) {
    int fd = connect_to_server();
    char req[256], reply[256];

    int n = build_set_px("ephemeral", "gone", "100", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    // Wait past the 100 ms window with margin for scheduling jitter.
    sleep_ms(150);

    n = build_get("ephemeral", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));

    assert_nil(reply, reply_len);
    close(fd);
}

// 4. Hygiene: SET without PX never expires (regression — earlier stages still work).
static void test_set_without_px_never_expires(void) {
    int fd = connect_to_server();
    char req[256], reply[256];

    int n = build_set("forever", "stay", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    // Wait longer than any PX in this file would have used.
    sleep_ms(200);

    n = build_get("forever", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_bulk(reply, reply_len, "stay");

    close(fd);
}

// 5. Hygiene: lowercase 'px' must work — option arg is case-insensitive.
static void test_lowercase_px(void) {
    int fd = connect_to_server();
    char req[256], reply[256];

    // Hand-built so we can use lowercase "px".
    const char *cmd =
        "*5\r\n$3\r\nSET\r\n$3\r\nlow\r\n$2\r\nhi\r\n$2\r\npx\r\n$3\r\n100\r\n";
    int reply_len = send_cmd(fd, cmd, strlen(cmd), reply, sizeof(reply));
    assert_ok(reply, reply_len);

    // Before expiry — should be there.
    int n = build_get("low", req, sizeof(req));
    reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_bulk(reply, reply_len, "hi");

    // After expiry — should be gone.
    sleep_ms(150);
    reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_nil(reply, reply_len);

    close(fd);
}

// 6. Hygiene: distinct keys expire independently.
static void test_independent_expiries(void) {
    int fd = connect_to_server();
    char req[256], reply[256];

    // Short-lived key.
    int n = build_set_px("short", "s", "100", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    // Long-lived key.
    n = build_set_px("long", "l", "2000", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    sleep_ms(150);

    // short should be gone …
    n = build_get("short", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_nil(reply, reply_len);

    // … but long should still be alive.
    n = build_get("long", req, sizeof(req));
    reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_bulk(reply, reply_len, "l");

    close(fd);
}

// -----------------------------------------------------------------------------

int main(void) {
    if (CU_initialize_registry() != CUE_SUCCESS) return CU_get_error();

    CU_pSuite s = CU_add_suite("Stage 6 — SET with PX expiry", NULL, NULL);

    // Codecrafters core paths:
    CU_add_test(s, "SET ... PX returns +OK",            test_set_px_returns_ok);
    CU_add_test(s, "GET before expiry returns value",   test_get_before_expiry);
    CU_add_test(s, "GET after  expiry returns $-1\\r\\n", test_get_after_expiry);

    // Hygiene tests:
    CU_add_test(s, "SET without PX never expires",      test_set_without_px_never_expires);
    CU_add_test(s, "lowercase 'px' is accepted",        test_lowercase_px);
    CU_add_test(s, "distinct keys expire independently", test_independent_expiries);

    start_server();
    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();
    int failures = (int)CU_get_number_of_failures();
    stop_server();

    CU_cleanup_registry();
    return failures == 0 ? 0 : 1;
}
