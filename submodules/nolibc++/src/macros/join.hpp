#pragma once
#include "for-each.hpp"

#define COMBINE_OP(prefix, arg)     | +(prefix arg)
#define COMBINE(prefix, first, ...) +(prefix first)__VA_OPT__(NOXX_FOR_EACH(COMBINE_OP, prefix, __VA_ARGS__))

#define INTERSECT_OP(prefix, arg)     &+(prefix arg)
#define INTERSECT(prefix, first, ...) +(prefix first)__VA_OPT__(NOXX_FOR_EACH(INTERSECT_OP, prefix, __VA_ARGS__))
