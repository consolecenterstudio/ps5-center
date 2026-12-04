#include "core/power_watch.hpp"

#include <atomic>
#include <cstdlib>
#include <string>

#include "core/fs.hpp"

#if defined(PBCK_PS5)
extern "C" {
int sceKernelOpenEventFlag(std::intptr_t* ef, const char* name) __attribute__((weak));
int sceKernelPollEventFlag(std::intptr_t ef, std::uint64_t bits, unsigned mode, std::uint64_t* out) __attribute__((weak));
}
#endif

namespace pbc::power {

#if defined(PBCK_PS5)
namespace {
std::uint64_t flag(const char* name, std::intptr_t& handle, bool& tried) {
    if (!sceKernelOpenEventFlag || !sceKernelPollEventFlag) return 0;
    if (!tried) { tried = true; if (sceKernelOpenEventFlag(&handle, name) < 0) handle = -1; }
    if (handle == -1) return 0;
    std::uint64_t out = 0;
    return sceKernelPollEventFlag(handle, UINT64_MAX, 2 /* au moins un bit */, &out) < 0 ? 0 : out;
}
}  // namespace
Now now() {  // un seul appelant : la boucle principale
    static std::intptr_t a = -1, b = -1;
    static bool ta = false, tb = false;
    return decide(flag("SceSystemStateMgrInfo", a, ta), flag("SceSystemStateMgrStatus", b, tb));
}
#else
Now now() {  // sur le Mac : simulé par les tests (<racine>/data/power-state : l'état, en nombre)
    std::string t;
    if (!fs::read(fs::host("/data/power-state"), t, 32)) return Now::run;
    return decide(std::strtoull(t.c_str(), nullptr, 10), 0);
}
#endif

}  // namespace pbc::power
