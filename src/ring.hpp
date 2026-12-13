// a byte ring between an interrupt and the code it interrupts (one writer, one reader): the writer moves
// head, the reader tail. one byte stays unused, empty when head == tail
#pragma once
#include <noxx/array.hpp>
#include <noxx/span.hpp>

template <usize size>
struct Ring {
    volatile usize                 head = 0; // before buf: small load offsets
    volatile usize                 tail = 0;
    noxx::Array<volatile u8, size> buf;

    auto empty() const -> bool {
        return head == tail;
    }

    auto free() const -> usize {
        return (tail + size - 1 - head) % size;
    }

    // as much of data as fits
    auto write(const noxx::Span<const u8> data) -> usize {
        auto h = usize(head);
        auto n = usize(0);
        for(; n < data.size(); n += 1) {
            const auto next = (h + 1) % size;
            if(next == tail) {
                break;
            }
            buf[h] = data[n];
            h      = next;
        }
        head = h;
        return n;
    }

    // up to data.size() bytes
    auto read(const noxx::Span<u8> data) -> usize {
        auto t = usize(tail);
        auto n = usize(0);
        for(; n < data.size() && t != head; n += 1) {
            data[n] = buf[t];
            t       = (t + 1) % size;
        }
        tail = t;
        return n;
    }
};
