#include "rom.hpp"

namespace hw::rom {
// each pointer starts at a stub, which looks the function up in the rom and replaces the pointer
#define ROM_FUNC(name, Arg2)                                    \
    static auto lookup_##name(u8* a1, Arg2 a2, u32 a3) -> u8* { \
        name = (decltype(name))lookup_func(code::name);         \
        return name(a1, a2, a3);                                \
    }                                                           \
    auto name = &lookup_##name

ROM_FUNC(memset, u8);
ROM_FUNC(memset4, u8);
ROM_FUNC(memcpy, const u8*);
ROM_FUNC(memcpy44, const u8*);
} // namespace hw::rom
