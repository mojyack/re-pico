#pragma once
#include <coop/ext-event-pre.hpp>

// an event that is available while cond() is true
template <auto cond>
struct CondEvent : coop::ExtEvent {
    auto available() const -> bool override {
        return cond();
    }
};
