#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "esp_log.h"
#include "esp_netif.h"
#include "freertos/FreeRTOS.h"
#include "lwip/sockets.h"
#include "mock_net.h"

void at_dns_server_start(void);

/* softAP address the server answers with: 192.168.4.1 */
#define MOCK_AP_IP 0x0104a8c0u

enum { FD_NONE = -1 };
static int next_fd, localhost_fd, dns_fd, stage;
static const uint8_t no_data[1]; static const uint8_t *in_data = no_data; static size_t in_len;
static uint8_t *out_buf; static size_t out_cap, out_len;

int mock_socket(int domain, int type, int proto)
{
    (void)domain; (void)type;
    int fd = next_fd++;
    /* localhost_udp_create() asks for IPPROTO_UDP first, then the DNS socket uses IPPROTO_IP. */
    if (proto == IPPROTO_UDP) localhost_fd = fd; else dns_fd = fd;
    return fd;
}

int mock_bind(int fd, const struct sockaddr *a, socklen_t l) { (void)fd; (void)a; (void)l; return 0; }
int mock_close(int fd) { (void)fd; return 0; }

int mock_select(int n, fd_set *r, fd_set *w, fd_set *e, struct timeval *t)
{
    (void)n; (void)w; (void)e; (void)t;
    FD_ZERO(r);
    if (stage == 0) FD_SET(dns_fd, r);          /* the client's query is ready */
    else if (stage == 1) FD_SET(localhost_fd, r); /* then the stop request */
    else return -1;                               /* never reached: the task has exited */
    return 1;
}

ssize_t mock_recvfrom(int fd, void *buf, size_t len, int flags, struct sockaddr *sa, socklen_t *sl)
{
    (void)flags;
    if (fd == dns_fd && stage == 0) {
        size_t n = in_len < len ? in_len : len; /* UDP truncates to the caller's buffer */
        memcpy(buf, in_data, n);
        if (sa && sl && *sl >= sizeof(struct sockaddr_in)) {
            struct sockaddr_in *sin = (struct sockaddr_in *)sa;
            sin->sin_family = AF_INET;
            sin->sin_port = htons(40000);
            sin->sin_addr.s_addr = htonl(0xc0a80402u);
        }
        stage = 1;
        return (ssize_t)n;
    }
    if (fd == localhost_fd && stage == 1) {
        static const char ex[] = "exit";
        size_t n = sizeof(ex) - 1 < len ? sizeof(ex) - 1 : len;
        memcpy(buf, ex, n);
        stage = 2;
        return (ssize_t)n;
    }
    return -1;
}

ssize_t mock_sendto(int fd, const void *b, size_t len, int f, const struct sockaddr *sa, socklen_t sl)
{
    (void)f; (void)sa; (void)sl;
    if (fd == dns_fd) {
        /* Read every byte of the reply so ASan sees any over-read of the reply buffer. */
        uint8_t *copy = malloc(len ? len : 1);
        memcpy(copy, b, len);
        if (out_buf) memcpy(out_buf, copy, len < out_cap ? len : out_cap);
        out_len = len;
        free(copy);
    }
    return (ssize_t)len;
}

esp_netif_t *esp_netif_get_handle_from_ifkey(const char *k) { (void)k; return (esp_netif_t *)1; }
esp_err_t esp_netif_get_ip_info(esp_netif_t *n, esp_netif_ip_info_t *i)
{
    (void)n;
    memset(i, 0, sizeof(*i));
    i->ip.addr = MOCK_AP_IP;
    return ESP_OK;
}

static int event_group_obj;
EventGroupHandle_t xEventGroupCreate(void) { return &event_group_obj; }
EventBits_t xEventGroupSetBits(EventGroupHandle_t h, EventBits_t b) { (void)h; return b; }
EventBits_t xEventGroupWaitBits(EventGroupHandle_t h, EventBits_t b, int c, int d, uint32_t e)
{ (void)h; (void)c; (void)d; (void)e; return b; }

/* Tasks run to completion inline; vTaskDelete(NULL) is the task's last statement, so returning
 * from it ends the task function normally. */
int xTaskCreate(void (*fn)(void *), const char *name, int stack, void *arg, int prio, void *h)
{ (void)name; (void)stack; (void)prio; (void)h; fn(arg); return 1; }
void vTaskDelete(void *t) { (void)t; }

size_t mock_dns_serve(const uint8_t *dgram, size_t len, uint8_t *reply, size_t reply_cap)
{
    next_fd = 3; localhost_fd = dns_fd = FD_NONE; stage = 0;
    in_data = dgram; in_len = len;
    out_buf = reply; out_cap = reply_cap; out_len = 0;
    at_dns_server_start();
    return out_len;
}

void mock_net_reset(void)
{
    next_fd = 3; localhost_fd = dns_fd = FD_NONE; stage = 0;
    in_data = no_data; in_len = 0;
    out_buf = NULL; out_cap = 0; out_len = 0;
}
