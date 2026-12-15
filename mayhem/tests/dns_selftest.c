/* Known-answer tests for the captive-portal DNS server (at_web_dns_server.c), built with normal
 * flags and run by mayhem/test.sh. Each case sends one datagram through at_dns_server_start() and
 * checks the exact reply bytes. Prints "RESULT passed=<n> failed=<n>". */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "mock_net.h"

static int passed, failed;

static void check(const char *name, const uint8_t *q, size_t ql, const uint8_t *want, size_t wl)
{
    uint8_t got[512];
    memset(got, 0xAA, sizeof got);
    size_t gl = mock_dns_serve(q, ql, got, sizeof got);
    if (gl == wl && (wl == 0 || memcmp(got, want, wl) == 0)) {
        passed++; printf("PASS %s\n", name);
    } else {
        failed++; printf("FAIL %s (reply len %zu, want %zu)\n", name, gl, wl);
    }
}

#define Q_EXAMPLE 7,'e','x','a','m','p','l','e',3,'c','o','m',0
#define ANSWER(off) 0xC0,(off),0x00,0x01,0x00,0x01,0x00,0x00,0x01,0x2C,0x00,0x04,0xC0,0xA8,0x04,0x01

int main(void)
{
    /* 1. Type A query for example.com -> echo + QR flag + one answer with 192.168.4.1 */
    const uint8_t a_q[] = {0x12,0x34,0x01,0x00,0,1,0,0,0,0,0,0, Q_EXAMPLE, 0,1,0,1};
    const uint8_t a_r[] = {0x12,0x34,0x81,0x00,0,1,0,1,0,0,0,0, Q_EXAMPLE, 0,1,0,1, ANSWER(0x0C)};
    check("a_record", a_q, sizeof a_q, a_r, sizeof a_r);

    /* 2. AAAA query -> answer count set, answer slot left zeroed */
    const uint8_t aaaa_q[] = {0xab,0xcd,0x01,0x00,0,1,0,0,0,0,0,0, Q_EXAMPLE, 0,28,0,1};
    const uint8_t aaaa_r[] = {0xab,0xcd,0x81,0x00,0,1,0,1,0,0,0,0, Q_EXAMPLE, 0,28,0,1,
                              0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    check("aaaa_record", aaaa_q, sizeof aaaa_q, aaaa_r, sizeof aaaa_r);

    /* 3. Two questions -> answer count 2 and room for two answers. Upstream never advances its
     *    question/answer cursors, so the one filled answer slot points at the first question and
     *    the second slot stays zeroed. */
    const uint8_t two_q[] = {0,7,0x01,0x00,0,2,0,0,0,0,0,0, Q_EXAMPLE,0,1,0,1, 1,'x',0,0,1,0,1};
    const uint8_t two_r[] = {0,7,0x81,0x00,0,2,0,2,0,0,0,0, Q_EXAMPLE,0,1,0,1, 1,'x',0,0,1,0,1,
                             ANSWER(0x0C), 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0};
    check("two_questions", two_q, sizeof two_q, two_r, sizeof two_r);

    /* 4. Flags hitting AT_WEB_OPCODE_MASK (tested on the raw, host-order flags word) -> no reply */
    const uint8_t iq[] = {0,1,0x00,0x08,0,1,0,0,0,0,0,0, Q_EXAMPLE, 0,1,0,1};
    check("masked_flags_ignored", iq, sizeof iq, NULL, 0);

    /* 5. Shorter than a DNS header -> no reply */
    const uint8_t shortq[] = {1,2,3,4,5};
    check("short_datagram", shortq, sizeof shortq, NULL, 0);

    /* 6. Compression pointer in a question name -> rejected */
    const uint8_t ptr_q[] = {0,9,0x01,0x00,0,1,0,0,0,0,0,0, 0xC0,0x0C, 0,1,0,1};
    check("compression_pointer_rejected", ptr_q, sizeof ptr_q, NULL, 0);

    /* 7. Label running past the end of the datagram -> rejected */
    const uint8_t over_q[] = {0,9,0x01,0x00,0,1,0,0,0,0,0,0, 40,'a','b','c'};
    check("label_overrun_rejected", over_q, sizeof over_q, NULL, 0);

    /* 8. More questions claimed than the 200-byte reply can hold -> rejected */
    const uint8_t many_q[] = {0,9,0x01,0x00,0,20,0,0,0,0,0,0, 1,'x',0,0,1,0,1};
    check("too_many_questions_rejected", many_q, sizeof many_q, NULL, 0);

    printf("RESULT passed=%d failed=%d\n", passed, failed);
    return failed ? 1 : 0;
}
