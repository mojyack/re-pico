#include "split.hpp"

#include <noxx/assert.hpp>

auto split(const noxx::StringView str, const noxx::StringView sep) -> noxx::Optional<noxx::Vector<noxx::StringView>> {
    constexpr auto error_value = noxx::nullopt;

    auto ret = noxx::Vector<noxx::StringView>();
    auto pos = 0;
    while(pos < int(str.size())) {
        auto end = str.find(sep, pos);
        if(end < 0) {
            end = str.size();
        }
        if(end > pos) {
            ensure(ret.append(str.substr(pos, end - pos)));
        }
        pos = end + sep.size();
    }
    return ret;
}
