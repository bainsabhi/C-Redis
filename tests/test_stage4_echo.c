// Stage 4: Server parses ECHO and returns the value as a RESP bulk string.
//
// What this checks:
//   - ECHO of a short word.
//   - ECHO of a string whose length needs >1 digit (tests strtol parsing).
//   - Lowercase command name (ECHO must be case-insensitive).

#include "test_helpers.h"
#include <CUnit/Basic.h>
#include <stdio.h>
#include <string.h>

// Encode {"ECHO", value} as a RESP array, write it to req, return its length.
static int build_echo_request(const char *value, char *req, int req_size) {
    return snprintf(req, req_size,
                    "*2\r\n$4\r\nECHO\r\n$%zu\r\n%s\r\n",
                    strlen(value), value);
}

// Build the expected RESP bulk-string response: "$<len>\r\n<value>\r\n"
static int build_expected_reply(const char *value, char *out, int out_size) {
    return snprintf(out, out_size, "$%zu\r\n%s\r\n", strlen(value), value);
}

// Generic test runner for one ECHO value.
static void run_echo_case(const char *value) {
    char request[1024];
    int  request_len = build_echo_request(value, request, sizeof(request));

    char expected[1024];
    int  expected_len = build_expected_reply(value, expected, sizeof(expected));

    char reply[1024];
    int  reply_len;
    send_recv(request, request_len, reply, sizeof(reply), &reply_len);

    CU_ASSERT_EQUAL(reply_len, expected_len);
    CU_ASSERT_NSTRING_EQUAL(reply, expected, expected_len);
}

static void test_echo_short(void)        { run_echo_case("hello"); }
static void test_echo_multi_digit_len(void) { run_echo_case("hello world"); }
static void test_echo_long(void)         {
    run_echo_case("abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMN");
}

// Same idea but using a lowercase command name to confirm
// strncasecmp is being used in the parser.
static void test_echo_case_insensitive(void) {
    const char *request = "*2\r\n$4\r\necho\r\n$3\r\nhey\r\n";
    const char *expected = "$3\r\nhey\r\n";

    char reply[64];
    int reply_len;
    send_recv(request, strlen(request), reply, sizeof(reply), &reply_len);

    CU_ASSERT_EQUAL(reply_len, (int)strlen(expected));
    CU_ASSERT_NSTRING_EQUAL(reply, expected, strlen(expected));
}

int main(void) {
    if (CU_initialize_registry() != CUE_SUCCESS) return CU_get_error();

    CU_pSuite s = CU_add_suite("Stage 4 — ECHO command", NULL, NULL);
    CU_add_test(s, "ECHO 'hello'",                test_echo_short);
    CU_add_test(s, "ECHO 'hello world' (multi-digit length)",
                                                  test_echo_multi_digit_len);
    CU_add_test(s, "ECHO long string",            test_echo_long);
    CU_add_test(s, "ECHO is case-insensitive",    test_echo_case_insensitive);

    start_server();
    CU_basic_set_mode(CU_BRM_VERBOSE);
    CU_basic_run_tests();
    int failures = (int)CU_get_number_of_failures();
    stop_server();

    CU_cleanup_registry();
    return failures == 0 ? 0 : 1;
}
