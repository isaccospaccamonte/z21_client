/**
 * @file net.c
 * @brief Implementazione dello strato di compatibilità socket (vedi net.h).
 */
#include "net.h"

#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#  ifdef _MSC_VER
#    pragma comment(lib, "ws2_32.lib")
#  endif
#else
#  include <errno.h>
#  include <fcntl.h>
#  include <unistd.h>
#endif

int net_init(void)
{
#ifdef _WIN32
    WSADATA wsa;
    return WSAStartup(MAKEWORD(2, 2), &wsa) == 0 ? 0 : -1;
#else
    return 0;
#endif
}

void net_shutdown(void)
{
#ifdef _WIN32
    WSACleanup();
#endif
}

void net_close(net_socket_t s)
{
    if (s == NET_INVALID_SOCKET)
        return;
#ifdef _WIN32
    closesocket(s);
#else
    close(s);
#endif
}

int net_set_nonblocking(net_socket_t s)
{
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(s, FIONBIO, &mode) == 0 ? 0 : -1;
#else
    int flags = fcntl(s, F_GETFL, 0);
    if (flags < 0)
        return -1;
    return fcntl(s, F_SETFL, flags | O_NONBLOCK) == 0 ? 0 : -1;
#endif
}

int net_would_block(void)
{
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
}

net_socket_t net_tcp_listen(const char *bind_addr, uint16_t port)
{
    net_socket_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == NET_INVALID_SOCKET)
        return NET_INVALID_SOCKET;

    int yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&yes, sizeof yes);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    if (inet_pton(AF_INET, bind_addr, &addr.sin_addr) != 1) {
        net_close(s);
        return NET_INVALID_SOCKET;
    }

    if (bind(s, (struct sockaddr *)&addr, sizeof addr) != 0 ||
        listen(s, 8) != 0 ||
        net_set_nonblocking(s) != 0) {
        net_close(s);
        return NET_INVALID_SOCKET;
    }
    return s;
}
