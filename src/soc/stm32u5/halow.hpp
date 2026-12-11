#pragma once
#include "hal/gpio.hpp"
#include "hw/nvic.hpp"

auto prepare_pins_for_halow() -> bool;

// mm8108 irq line interrupt, notifies halow::chip_irq_event
constexpr auto  halow_exti_irq = u32(hw::nvic::IRQ::Exti0) + CONFIG_HALOW_PIN_IRQ.pin;
extern "C" auto halow_irq_handler() -> void;
