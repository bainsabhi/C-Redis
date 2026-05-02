// Stage 5: SET and GET commands.
//
// Codecrafters' SET/GET stage tests three things:
//   1. SET <key> <value>   → returns +OK\r\n
//   2. GET <key>           → returns the value as a RESP bulk string
//   3. GET <missing>       → returns the null bulk string $-1\r\n
//
// The grader uses a single connection per test in this stage. We test the
// same paths plus a few correctness/hygiene checks that the grader doesn't
// always exercise but that catch real bugs early:
//   - SET overwrites a previous value
//   - Different keys are isolated
//   - Values persist across connection close+reopen
//
// We deliberately do NOT test:
//   - PX expiry (separate Codecrafters stage)
//   - Concurrent writes (the official tester doesn't probe this)
//   - Binary-safe values with embedded \0 (not in the official tester)
// Those tests live in optional/ if you want to add them as you harden.

#include "test_helpers.h"
#include <CUnit/Basic.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

// -----------------------------------------------------------------------------
// Helpers — build RESP requests and assert on RESP responses.

// Build "*3\r\n$3\r\nSET\r\n$<klen>\r\n<key>\r\n$<vlen>\r\n<value>\r\n".
static int build_set(const char *key, const char *val, char *out, int out_size) {
    return snprintf(out, out_size,
                    "*3\r\n$3\r\nSET\r\n$%zu\r\n%s\r\n$%zu\r\n%s\r\n",
                    strlen(key), key, strlen(val), val);
}

// Build "*2\r\n$3\r\nGET\r\n$<klen>\r\n<key>\r\n".
static int build_get(const char *key, char *out, int out_size) {
    return snprintf(out, out_size,
                    "*2\r\n$3\r\nGET\r\n$%zu\r\n%s\r\n",
                    strlen(key), key);
}

// Send a command on `fd` and read the reply into `reply` (returns reply length).
static int send_cmd(int fd, const char *req, int req_len, char *reply, int reply_size) {
    send_all(fd, req, req_len);
    return recv_some(fd, reply, reply_size);
}

// Assert reply is exactly "+OK\r\n".
static void assert_ok(const char *reply, int reply_len) {
    CU_ASSERT_EQUAL(reply_len, 5);
    CU_ASSERT_NSTRING_EQUAL(reply, "+OK\r\n", 5);
}

// Assert reply is the RESP bulk string for `expected`: "$<len>\r\n<expected>\r\n".
static void assert_bulk(const char *reply, int reply_len, const char *expected) {
    char want[1024];
    int want_len = snprintf(want, sizeof(want),
                            "$%zu\r\n%s\r\n", strlen(expected), expected);
    CU_ASSERT_EQUAL(reply_len, want_len);
    CU_ASSERT_NSTRING_EQUAL(reply, want, want_len);
}

// Assert reply is the null bulk string "$-1\r\n".
static void assert_nil(const char *reply, int reply_len) {
    CU_ASSERT_EQUAL(reply_len, 5);
    CU_ASSERT_NSTRING_EQUAL(reply, "$-1\r\n", 5);
}

// -----------------------------------------------------------------------------
// Test cases — these match what the Codecrafters grader checks.

// 1. Codecrafters: "Set a key, expect +OK back."
static void test_set_returns_ok(void) {
    int fd = connect_to_server();
    char req[256];
    char reply[64];

    int n = build_set("mykey", "myvalue", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));

    assert_ok(reply, reply_len);
    close(fd);
}

// 2. Codecrafters: "Set a key, then GET it back. Expect the value."
static void test_set_then_get(void) {
    int fd = connect_to_server();
    char req[256];
    char reply[256];

    // SET foo bar
    int n = build_set("foo", "bar", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_ok(reply, reply_len);

    // GET foo
    n = build_get("foo", req, sizeof(req));
    reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_bulk(reply, reply_len, "bar");

    close(fd);
}

// 3. Codecrafters: "GET on a key that doesn't exist returns the null bulk string."
static void test_get_missing_returns_nil(void) {
    int fd = connect_to_server();
    char req[256];
    char reply[64];

    int n = build_get("never_set_this_key", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));

    assert_nil(reply, reply_len);
    close(fd);
}

// 4. Hygiene: SET overwrites a previous value.
static void test_set_overwrites(void) {
    int fd = connect_to_server();
    char req[256];
    char reply[256];

    int n = build_set("k", "first", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    n = build_set("k", "second", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    n = build_get("k", req, sizeof(req));
    int reply_len = send_cmd(fd, req, n, reply, sizeof(reply));
    assert_bulk(reply, reply_len, "second");

    close(fd);
}

// 5. Hygiene: distinct keys are independent.
static void test_distinct_keys(void) {
    int fd = connect_to_server();
    char req[256];
    char reply[256];

    int n = build_set("k1", "v1", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));
    n = build_set("k2", "v2", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));
    n = build_set("k3", "v3", req, sizeof(req));
    send_cmd(fd, req, n, reply, sizeof(reply));

    n = build_get("k1", req, sizeof(req));
    assert_bulk(reply, send_cmd(fd, req, n, reply, sizeof(reply)), "v1");

    n = build_get("k2", req, sizeof(req));
    assert_bulk(reply, send_cmd(fd, req, n, reply, sizeof(reply)), "v2");

    n = build_get("k3", req, sizeof(req));
    assert_bulk(reply, send_cmd(fd, req, n, reply, sizeof(reply)), "v3");

    close(fd);
}

// 6. Codecrafters: store survives across connections — same process, new client.
static void test_persists_across_connections(void) {
    char req[256];
    char reply[256];

    // First connection: set the value
    int fd1 = connect_to_server();
    int n = build_set("persistent", "stillthere", req, sizeof(req));
    send_cmd(fd1, req, n, reply, sizeof(reply));
    close(fd1);

    // Second connection: get it back
    int fd2 = connect_to_server();
    n = build_get("persistent", req, sizeof(req));
    int reply_len = send_cmd(fd2, req, n, reply, sizeof(reply));
    assert_bulk(reply, reply_len, "stillthere");
    close(fd2);
}

// 7. Hygiene: lowercase command names work (case-insensitive).
static void test_lowercase_commands(void) {
    int fd = connect_to_server();
    char req[256];
    char reply[256];

    const char *set_lower = "*3\r\n$3\r\nset\r\n$5\r\nlower\r\n$5\r\ncased\r\n";
    int reply_len = send_cmd(fd, set_lower, strlen(set_lower), reply, sizeof(reply));
    assert_ok(reply, reply_len);

    const char *get_lower = "*2\r\n$3\r\nget\r\n$5\r\nlower\r\n";
    reply_len = send_cmd(fd, get_lower, strlen(get_lower), reply, sizeof(reply));
    assert_bulk(reply, reply_len, "cased");

    close(fd);
}

// -----------------------------------------------------------------------------

int main(void) {
    if (CU_initialize_registry() != CUE_SUCCESS) return CU_get_error();

    CU_pSuite s = CU_add_suite("Stage 5 — SET / GET", NULL, NULL);

    // Codecrafters core paths:
    CU_add_test(s, "SET returns +OK",                    test_set_returns_ok);
    CU_add_test(s, "SET then GET returns the value",     test_set_then_get);
    CU_add_test(s, "GET missing key returns $-1\\r\\n",   test_get_missing_returns_nil);
    CU_add_test(s, "value persists across connections",  test_persists_across_connections);

    // Hygiene tests (catch real bugs even if grader doesn't probe them):
    CU_add_test(s, "SET overwrites existing value",      test_set_overwrites);
    CU_add_test(s, "distinct keys are isolated",         test_distinct_keys);
    CU_add_test(s, "lowercase 'set'/'get' work",         test_lowercase_commands);

    start_server();
    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();
    int failures = (int)CU_get_number_of_failures();
    stop_server();

    CU_cleanup_registry();
    return failures == 0 ? 0 : 1;
}
