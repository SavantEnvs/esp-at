/* In-memory stand-ins for the lwip sockets, FreeRTOS task/event APIs and esp_netif the captive-portal
 * DNS server (components/at/src/at_web_dns_server.c) runs on. One call of mock_dns_serve() starts
 * the server through its public at_dns_server_start(); the mocked UDP port 53 socket delivers the
 * given datagram, then the localhost control socket delivers "exit" - exactly what
 * at_dns_server_stop() sends - so the task leaves through its own exit path. */
#pragma once
#include <stddef.h>
#include <stdint.h>

/* Runs the server over one datagram. Returns the length of the reply it sent (0 = no reply) and
 * copies up to reply_cap reply bytes into reply. */
size_t mock_dns_serve(const uint8_t *dgram, size_t len, uint8_t *reply, size_t reply_cap);

/* Resets the mock sockets so a server started by other code (at_web_start) sees an empty datagram
 * and then the stop request. */
void mock_net_reset(void);
