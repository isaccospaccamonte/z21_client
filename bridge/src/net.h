/**
 * @file net.h
 * @brief Strato di compatibilità socket tra POSIX (Linux/macOS) e Winsock (Windows).
 *
 * Il socket UDP verso la Z21 è gestito dalla libreria z21; qui c'è solo ciò
 * che serve al server HTTP/WebSocket.
 *
 * Il ponte usa un solo thread e un solo event loop basato su select(), che è
 * disponibile identico su entrambe le piattaforme. Questo header nasconde le
 * piccole differenze (tipo del socket, chiusura, codici di errore, init di
 * Winsock) così che il resto del codice non contenga #ifdef.
 */
#ifndef Z21_BRIDGE_NET_H
#define Z21_BRIDGE_NET_H

#include <stddef.h>
#include <stdint.h>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h>
#  include <ws2tcpip.h>
typedef SOCKET net_socket_t;
#  define NET_INVALID_SOCKET INVALID_SOCKET
#else
#  include <sys/types.h>
#  include <sys/socket.h>
#  include <sys/select.h>
#  include <netinet/in.h>
#  include <arpa/inet.h>
typedef int net_socket_t;
#  define NET_INVALID_SOCKET (-1)
#endif

/** Inizializza lo stack di rete (WSAStartup su Windows, no-op altrove). */
int  net_init(void);
/** Rilascia lo stack di rete (WSACleanup su Windows, no-op altrove). */
void net_shutdown(void);

/** Chiude un socket in modo portabile. */
void net_close(net_socket_t s);

/** Imposta il socket in modalità non bloccante. Ritorna 0 se ok. */
int  net_set_nonblocking(net_socket_t s);

/** Vero se l'ultimo errore significa "riprova più tardi" (EAGAIN/WSAEWOULDBLOCK). */
int  net_would_block(void);

/**
 * Crea un socket TCP in ascolto su bind_addr:port (es. "0.0.0.0", 8080),
 * con SO_REUSEADDR e non bloccante. Ritorna NET_INVALID_SOCKET in caso di errore.
 */
net_socket_t net_tcp_listen(const char *bind_addr, uint16_t port);

#endif /* Z21_BRIDGE_NET_H */
