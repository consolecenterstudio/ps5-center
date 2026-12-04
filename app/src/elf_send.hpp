// SPDX-License-Identifier: GPL-3.0-or-later
// Envoyer un fichier à une socket par morceaux, sans jamais l'avoir en mémoire : le moteur dépasse 32 Mo, et le lire en entier
// dans une chaîne demandait près de 100 Mo (32 + 64) à une appli qui en a moins : elle plantait (3.2.24, 2026-11-25).
#pragma once
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstddef>

namespace app {
// Octets envoyés ; -1 si une lecture ou un envoi échoue (le chargeur refuse alors l'ELF incomplet).
inline long send_file(int from, int to) {
    static char buf[65536];  // un seul fil : celui de l'interface
    long total = 0;
    for (;;) {
        const ssize_t n = ::read(from, buf, sizeof buf);
        if (n == 0) return total;
        if (n < 0) { if (errno == EINTR) continue; return -1; }
        for (ssize_t sent = 0; sent < n;) {
            const ssize_t w = ::send(to, buf + sent, static_cast<std::size_t>(n - sent), 0);
            if (w < 0 && errno == EINTR) continue;
            if (w <= 0) return -1;
            sent += w;
        }
        total += n;
    }
}
}  // namespace app
