/* Configuration de libnfs pour PS5 Backup Center (PS5 / FreeBSD et Mac) : sans Kerberos, TLS ni fils internes
 * (le moteur appelle libnfs depuis un seul fil par connexion, comme libsmb2). */
#define HAVE_UNISTD_H 1
#define HAVE_STRINGS_H 1
#define HAVE_STRING_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STDINT_H 1
#define HAVE_INTTYPES_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TIME_H 1
#define HAVE_SYS_SOCKET_H 1
#define HAVE_SYS_UIO_H 1
#define HAVE_SYS_IOCTL_H 1
#define HAVE_SYS_FILIO_H 1
#define HAVE_NETINET_IN_H 1
#define HAVE_NETINET_TCP_H 1
#define HAVE_ARPA_INET_H 1
#define HAVE_NETDB_H 1
#define HAVE_NET_IF_H 1
#define HAVE_POLL_H 1
#define HAVE_SIGNAL_H 1
#define HAVE_UTIME_H 1
#define HAVE_SOCKADDR_LEN 1
#define HAVE_SOCKADDR_STORAGE 1
#define HAVE_CLOCK_GETTIME 1
#include <stddef.h>
#define HAVE_SYS_STATVFS_H 1
#ifndef _U_
#define _U_ __attribute__((unused))
#endif
#include <time.h>
#ifndef CLOCK_MONOTONIC_COARSE
#define CLOCK_MONOTONIC_COARSE CLOCK_MONOTONIC  /* Linux seulement ; ailleurs l'horloge monotone ordinaire */
#endif
