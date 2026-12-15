/* Fuzz the ESP-AT captive-portal DNS server (components/at/src/at_web_dns_server.c).
 * The input is one UDP datagram a Wi-Fi client sends to the softAP's port 53. It enters through the
 * server's public at_dns_server_start(): the task's recvfrom() gets the datagram, parses it
 * (parse_dns_request/parse_dns_name) and sendto()s the reply; then the control socket's "exit"
 * stops the task. Every input starts from the same state: mock_dns_serve() resets the mock sockets,
 * and the server closes and resets its own socket fds on exit. */
#include <stddef.h>
#include <stdint.h>
#include "mock_net.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    mock_dns_serve(data, size, NULL, 0);
    return 0;
}
