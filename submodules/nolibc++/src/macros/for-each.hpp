#pragma once

#define NOXX_EXPAND1(...) NOXX_EXPAND2(NOXX_EXPAND2(NOXX_EXPAND2(NOXX_EXPAND2(__VA_ARGS__))))
#define NOXX_EXPAND2(...) NOXX_EXPAND3(NOXX_EXPAND3(NOXX_EXPAND3(NOXX_EXPAND3(__VA_ARGS__))))
#define NOXX_EXPAND3(...) NOXX_EXPAND4(NOXX_EXPAND4(NOXX_EXPAND4(NOXX_EXPAND4(__VA_ARGS__))))
#define NOXX_EXPAND4(...) NOXX_EXPAND5(NOXX_EXPAND5(NOXX_EXPAND5(NOXX_EXPAND5(__VA_ARGS__))))
#define NOXX_EXPAND5(...) __VA_ARGS__

#define NOXX_PARENS ()

#define NOXX_FOR_EACH_HELPER(op, data, arg, ...) op(data, arg) __VA_OPT__(NOXX_FOR_EACH_AGAIN NOXX_PARENS(op, data, __VA_ARGS__))
#define NOXX_FOR_EACH_AGAIN()                    NOXX_FOR_EACH_HELPER
#define NOXX_FOR_EACH(op, data, ...)             NOXX_EXPAND1(NOXX_FOR_EACH_HELPER(op, data, __VA_ARGS__))

#define NOXX_FOR_EACH_PAIR_HELPER(op, data, arg1, arg2, ...) op(data, arg1, arg2) __VA_OPT__(NOXX_FOR_EACH_PAIR_AGAIN NOXX_PARENS(op, data, __VA_ARGS__))
#define NOXX_FOR_EACH_PAIR_AGAIN()                           NOXX_FOR_EACH_PAIR_HELPER
#define NOXX_FOR_EACH_PAIR(op, data, ...)                    NOXX_EXPAND1(NOXX_FOR_EACH_PAIR_HELPER(op, data, __VA_ARGS__))
