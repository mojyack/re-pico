#pragma once

inline auto __enable_irq() -> void {
    asm volatile("cpsie i" ::: "memory");
}

inline auto __disable_irq() -> void {
    asm volatile("cpsid i" ::: "memory");
}
