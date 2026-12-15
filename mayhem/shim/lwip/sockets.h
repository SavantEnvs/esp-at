/* Host shim for lwip/sockets.h: POSIX types, with the socket calls the DNS server makes routed to
 * an in-memory mock (mayhem/harnesses/mock_net.c) that delivers datagrams from the fuzz input. */
#pragma once
#include <sys/socket.h>
#include <sys/select.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#define inet_ntoa_r(a,b,c) ((void)0)
#define inet6_ntoa_r(a,b,c) ((void)0)
int mock_socket(int,int,int);
int mock_bind(int,const struct sockaddr*,socklen_t);
int mock_select(int,fd_set*,fd_set*,fd_set*,struct timeval*);
ssize_t mock_recvfrom(int,void*,size_t,int,struct sockaddr*,socklen_t*);
ssize_t mock_sendto(int,const void*,size_t,int,const struct sockaddr*,socklen_t);
int mock_close(int);
#define socket mock_socket
#define bind mock_bind
#define select mock_select
#define recvfrom mock_recvfrom
#define sendto mock_sendto
#define shutdown(a,b) ((void)0)
#define close mock_close
