// mode led patterns and keycap lights
#include <assert.h>
#include <noxx/array.hpp>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "freex/lights.hpp"

using namespace freex;

namespace {
auto m = ModeFrame();

auto lit(const int i) -> bool {
    return m[i].lit();
}

auto lit_count() -> int {
    return lit(0) + lit(1) + lit(2) + lit(3);
}

// the colours at the brightness, through patterns that show them at full / quarter intensity
auto test_scale() -> void {
    auto l = Lights();
    l.start_shot(LightsShot::ConfigOk, 0);                                       // white
    assert(l.frame(0, m) && m[0].r == 0x60 && m[0].g == 0x60 && m[0].b == 0x60); // no limit on r + g + b (session 22)
    l.start_shot(LightsShot::Connected, 0);                                      // blue
    assert(l.frame(0, m) && m[0].r == 0 && m[0].g == 0 && m[0].b == 0x60);
    l.shot      = LightsShot::None;
    l.momentary = true; // the profile led white at 1/4
    assert(l.frame(0, m) && m[0].b == 24);
    l.momentary  = false;
    l.brightness = 255;
    l.start_shot(LightsShot::ConfigBad, 0); // red
    assert(l.frame(0, m) && m[0].r == 255 && m[0].g == 0);
    l.battery_pct = 40;
    l.start_shot(LightsShot::Battery, 0); // two amber leds, the first full once filled
    assert(l.frame(400, m) && m[0].r == 255 && m[0].g == 153);
    l.start_shot(LightsShot::ConfigOk, 0);
    assert(l.frame(0, m) && m[0].r == 255 && m[0].g == 255 && m[0].b == 255);
}

auto test_profile_and_priority() -> void {
    auto l        = Lights();
    l.charge      = LightsCharge::Full;
    l.battery_pct = 100;
    assert(!l.frame(1000, m)); // full: dark (session 24)
    l.charge      = LightsCharge::Charging;
    l.battery_pct = 99;
    assert(l.frame(1000, m) && lit(0) && lit(1) && lit(2) && m[0].g && !m[0].r);
    l.show_profile(2, 1000);
    // white 150 / 150 x 3 on m3 only, the charge display paused
    assert(l.frame(1000, m) && lit_count() == 1 && lit(2) && m[2].r == m[2].g);
    assert(!l.frame(1200, m));
    assert(l.frame(1650, m) && lit(2));
    assert(!l.frame(1850, m));
    assert(l.frame(1900, m) && lit(0) && lit(1) && lit(2)); // back to charging
    // pairing wait above charging: blue 500 / 500 from its start
    l.pairing_wait = true;
    assert(l.frame(3000, m) && lit_count() == 4 && m[0].b && !m[0].g);
    assert(!l.frame(3600, m));
    // hold progress above everything below download / brightness mode
    l.set_hold(LightsHold::PowerOff, 4000);
    assert(!l.frame(4100, m));
    assert(l.frame(4750, m) && lit_count() == 1 && lit(0) && m[0].r);
    l.set_hold(LightsHold::PowerOff, 5000); // same kind: keeps its start
    assert(l.frame(6250, m) && lit_count() == 3);
    assert(l.frame(9000, m) && lit_count() == 4);
    l.set_hold(LightsHold::Pairing, 9000);
    assert(l.frame(9800, m) && lit_count() == 1 && m[0].b);
    l.set_hold(LightsHold::None, 9800);
    l.download = true;
    assert(l.frame(10000, m) && lit_count() == 4 && m[0].r && m[0].b);
    l.download = false;
    // momentary: the profile LED at 1/4, above pairing wait
    l.momentary = true;
    l.profile   = 1;
    assert(l.frame(10600, m) && lit_count() == 1 && lit(1) && m[1].r < 85);
}

auto test_shots() -> void {
    auto l        = Lights();
    l.battery_pct = 60;
    l.start_shot(LightsShot::Battery, 100);
    l.battery_pct = 10; // taken at the start
    assert(!l.frame(100, m));
    assert(l.frame(240, m) && lit_count() == 1);
    assert(l.frame(1100, m) && lit_count() == 3 && m[0].g == 0x60 && !m[0].r);
    assert(m[2].g > 0 && m[2].g < m[1].g);      // the top step at 15 % + 85 % * 10 / 25
    assert(l.frame(9000, m) && m[0].g == 0x60); // held: stays
    l.release_shot(9000);
    assert(l.frame(9299, m) && m[0].g == 0x60); // fade 300 ms after the release
    assert(l.frame(9500, m) && m[0].g < 0x60 / 2 && m[0].g > 0);
    assert(l.frame(9690, m) && m[0].g == 1); // rounded up to the end
    assert(!l.frame(9700, m) && l.shot == LightsShot::None);
    // released early: the fade starts 300 ms after the fill
    l.start_shot(LightsShot::Battery, 10000);
    l.release_shot(10100);
    assert(l.frame(10699, m) && lit_count() == 1 && m[0].r && !m[0].g); // 10 %: red
    const auto before = u8(m[0].r);
    assert(l.frame(10800, m) && m[0].r < before);
    assert(!l.frame(11100, m));
    // a new shot replaces the running one
    l.start_shot(LightsShot::ConfigOk, 3000);
    assert(l.frame(3000, m) && lit_count() == 4 && m[0].r == m[0].b);
    assert(!l.frame(3150, m));
    assert(l.frame(3300, m) && m[0].r == m[0].b);
    l.start_shot(LightsShot::ConfigBad, 3100);
    assert(l.frame(3100, m) && m[0].r && !m[0].g);
    assert(!l.frame(3250, m));
    assert(l.frame(3400, m) && m[0].r && !m[0].g);
    assert(!l.frame(3500, m) && l.shot == LightsShot::ConfigBad); // dark before the rest
    l.charge      = LightsCharge::Charging;
    l.battery_pct = 100;
    assert(l.frame(3740, m) && l.shot == LightsShot::None && m[0].g);
    l.charge = LightsCharge::None;
    // refused: dark 200 ms (after the red bar), then 2 x 100 ms
    l.start_shot(LightsShot::PowerOffRefused, 3500);
    assert(!l.frame(3600, m));
    assert(l.frame(3750, m) && m[0].r && !m[0].g);
    assert(!l.frame(3850, m));
    assert(l.frame(4000, m));
    assert(!l.frame(4200, m) && l.shot == LightsShot::PowerOffRefused);
    // power off: fades, then stays dark (the device goes off)
    l.charge = LightsCharge::Full;
    l.start_shot(LightsShot::PowerOff, 4000);
    assert(l.frame(4000, m) && m[3].r == 0x60);
    assert(l.frame(4150, m) && m[3].r < 0x60 / 2);
    assert(l.frame(4290, m) && m[3].r == 1);
    assert(!l.frame(4400, m));
    // the fade takes its whole time also at a low brightness
    l.brightness = 3;
    l.start_shot(LightsShot::PowerOff, 4400);
    assert(l.frame(4690, m) && m[3].r == 1);
    l.brightness = 0x60;
    // battery empty: m4 only
    l.start_shot(LightsShot::BatteryEmpty, 5000);
    assert(l.frame(5050, m) && lit_count() == 1 && m[3].r == 0x60);
    assert(l.frame(5350, m) && m[3].r == 68);
    assert(!l.frame(5700, m));
}

auto test_charging() -> void {
    auto l        = Lights();
    l.charge      = LightsCharge::Charging;
    l.battery_pct = 60; // m1, m2 steady, m3 pulses up to 15 % + 85 % * 10 / 25
    assert(l.frame(0, m) && lit_count() == 2);
    l.frame(1000, m);
    assert(lit_count() == 3 && m[2].g > 0x60 * 45 / 100 && m[2].g <= 0x60 * 50 / 100);
    l.battery_pct = 100;
    assert(l.frame(0, m) && lit_count() == 4);
    l.battery_pct = 0;
    l.frame(1000, m);
    assert(lit_count() == 1 && m[0].g == 15);
}

// USB rest (DESIGN.md §11): dark, but the level one-shot and the download mode show
auto test_rest() -> void {
    auto l        = Lights();
    l.charge      = LightsCharge::Charging;
    l.battery_pct = 60;
    l.rest        = true;
    l.show_profile(1, 0);
    l.pairing_wait = true;
    assert(!l.frame(1000, m));
    l.start_shot(LightsShot::Battery, 2000);
    assert(l.frame(2500, m) && lit_count() == 3);
    l.release_shot(2500);
    assert(l.frame(2700, m));
    assert(!l.frame(3300, m) && l.shot == LightsShot::None);
    l.download = true;
    assert(l.frame(3300, m) && lit_count() == 4);
    l.download     = false;
    l.rest         = false;
    l.pairing_wait = false;
    assert(l.frame(4000, m) && lit_count() >= 2 && m[0].g); // charging again
}

auto test_brightness() -> void {
    auto l = Lights();
    l.set_bright_mode(true);
    assert(l.frame(0, m) && lit_count() == 4 && m[0].r == 0x60);
    assert(l.bright_step(1, true, 100) && l.brightness == 112);
    assert(l.bright_step(-1, true, 100) && l.brightness == 91);
    assert(l.frame(100, m));
    while(l.bright_step(1, true, 200)) {
    }
    assert(l.brightness == 255);
    assert(!l.frame(250, m)); // dips at the top step
    assert(l.frame(300, m));
    assert(!l.frame(450, m));
    assert(l.frame(500, m) && l.bright_edge == 0);
    while(l.bright_step(-1, false, 600)) {
    }
    assert(l.brightness == 1);
    l.frame(1000, m);
    assert(!l.bright_step(-1, false, 1000) && l.bright_edge == 0);
    l.set_bright_mode(false);
}

auto test_keycaps() -> void {
    auto l           = Lights();
    l.key_brightness = 255;
    auto cfg         = noxx::Array<KeyLight, lights_keys>{{
        {{0, 0, 0}, {255, 0, 0}, 300}, // k1: red on press, 300 ms fade
        {{0, 0, 40}, {0, 0, 40}, 0},   // k2: steady dim blue
        {{0, 0, 0}, {0, 0, 0}, 0},     // k3: off
    }};
    auto k           = KeyFrame();
    l.note_activity(0);
    assert(l.keycaps(cfg.data, 0, 100, k) && !k[0].r && k[1].b == 40 && !k[2].b);
    l.key(0, true, 200);
    assert(l.keycaps(cfg.data, 0, 5000, k) && k[0].r == 255);
    l.key(0, false, 6000);
    l.keycaps(cfg.data, 0, 6000, k);
    assert(k[0].r == 255);
    l.keycaps(cfg.data, 0, 6150, k);
    assert(k[0].r > 30 && k[0].r < 120); // gamma: (1/2)^2.2 = 0.22
    l.keycaps(cfg.data, 0, 6300, k);
    assert(k[0].r == 0 && !(l.keys_fading & 1));
    // the brightness, r + g + b
    l.key_brightness = 0x60;
    l.keycaps(cfg.data, 0, 6300, k);
    assert(k[1].b == 16); // 40 * 96 / 255 rounded up
    // idle: dark after 30 s (default) without a key, a 1 s fade; any key wakes it
    l.keycaps(cfg.data, 0, 6000 + 29999, k);
    assert(k[1].b == 16);
    l.keycaps(cfg.data, 0, 6000 + 30500, k);
    assert(k[1].b > 0 && k[1].b < 16);
    assert(!l.keycaps(cfg.data, 0, 6000 + 31000, k));
    l.note_activity(40000);
    assert(l.keycaps(cfg.data, 0, 40000, k) && k[1].b == 16);
    // set timeout / never; a held key is activity
    assert(!l.keycaps(cfg.data, 5, 46000, k));
    assert(l.keycaps(cfg.data, lights_key_idle_never, 1000000, k));
    l.key(2, true, 1000000);
    assert(l.keycaps(cfg.data, 5, 1100000, k) && k[1].b == 16);
    l.key(2, false, 1100000);
    // idle -> press colour fading to a lit idle colour
    cfg[1]           = KeyLight{{0, 0, 255}, {255, 0, 0}, 100};
    l.key_brightness = 255;
    l.key(1, true, 1200000);
    l.keycaps(cfg.data, 0, 1200000, k);
    assert(k[1].r == 255 && k[1].b == 0);
    l.key(1, false, 1200010);
    l.keycaps(cfg.data, 0, 1200060, k);
    assert(k[1].r > 0 && k[1].b > 0);
    l.keycaps(cfg.data, 0, 1200110, k);
    assert(k[1].r == 0 && k[1].b == 255);
    // power-off: fades with the bar, then dark; download mode: dark
    l.note_activity(1300000);
    l.start_shot(LightsShot::PowerOff, 1300000);
    l.keycaps(cfg.data, 0, 1300150, k);
    assert(k[1].b > 0 && k[1].b < 255);
    assert(!l.keycaps(cfg.data, 0, 1300300, k));
    l.shot     = LightsShot::None;
    l.download = true;
    assert(!l.keycaps(cfg.data, 0, 1300300, k));
    l.download = false;
    // rest (USB, DESIGN.md §11): dark at once
    l.note_activity(2000000);
    assert(l.keycaps(cfg.data, 0, 2000000 + 29000, k));
    l.rest = true;
    assert(!l.keycaps(cfg.data, 0, 2000000 + 29000, k));
    l.rest = false;
    assert(!l.keycaps(cfg.data, 0, 2000000 + 31000, k));
    // K is separate from B
    l.note_activity(3000000);
    l.brightness     = 255;
    l.key_brightness = 0x60;
    l.keycaps(cfg.data, 0, 3000000, k);
    assert(k[1].b == 0x60);
}

auto test_bright_target() -> void {
    auto l   = Lights();
    auto cfg = noxx::Array<KeyLight, lights_keys>{{{{0, 0, 0}, {0, 0, 0}, 0}}};
    auto k   = KeyFrame();
    assert(l.key_brightness == lights_default_key_brightness);
    l.set_bright_mode(true);
    // the mode LEDs: white at B, the keycaps dark
    assert(l.frame(0, m) && lit_count() == 4);
    assert(!l.keycaps(cfg.data, 0, 0, k));
    assert(l.bright_step(1, true, 10) && l.brightness == 112 && l.key_brightness == 161);
    // the keycaps: white at K, the mode LEDs dark; steps change K only
    l.set_bright_target(LightsTarget::Keys);
    assert(!l.frame(20, m));
    assert(l.keycaps(cfg.data, 0, 20, k) && k[0].r == 161 && k[2].b == 161); // white at K
    assert(l.bright_step(-1, true, 30) && l.key_brightness == 135 && l.brightness == 112);
    while(l.bright_step(1, true, 100)) {
    }
    assert(l.key_brightness == 255);
    l.frame(150, m);
    assert(!l.keycaps(cfg.data, 0, 150, k)); // dip at the top step
    l.frame(220, m);
    assert(l.keycaps(cfg.data, 0, 220, k));
    // the end: back to the configured lights (none here); the next mode starts with B
    l.set_bright_mode(false);
    assert(!l.keycaps(cfg.data, 0, 400, k));
    l.set_bright_mode(true);
    assert(l.bright_target == LightsTarget::Mode);
}

// keycap light frames for tools/webui/lights.js (check_webui.js replays the same events): lines
// "cfg K IDLE_S  r g b r g b fade  ×3", "down|up|act K T" (key k / activity at T), "f T lit  r g b ×3"
auto dump_keycaps(const char* const dir) -> void {
    auto path = noxx::Array<char, 512>::uninit();
    snprintf(path.data, path.size(), "%s/keycaps.txt", dir);
    const auto f = fopen(path.data, "w");
    assert(f != nullptr);
    static const auto cfgs  = noxx::to_array<noxx::Array<KeyLight, lights_keys>>({
        {{{{0, 0, 0}, {255, 255, 255}, 300}, {{0, 0, 64}, {255, 153, 0}, 1000}, {{10, 200, 30}, {10, 200, 30}, 0}}},
        {{{{255, 0, 0}, {0, 0, 255}, 10000}, {{1, 2, 3}, {200, 100, 50}, 7}, {{0, 0, 0}, {128, 0, 255}, 250}}},
    });
    static const auto ks    = noxx::to_array<u8>({255, 161, 91, 1});
    static const auto idles = noxx::to_array<u16>({0, 5, lights_key_idle_never, 1});
    for(auto c = usize(0); c < sizeof(cfgs) / sizeof(cfgs[0]); c += 1) {
        for(auto i = usize(0); i < ks.size(); i += 1) {
            const auto idle  = idles[(c + i) % 4];
            auto       l     = Lights();
            l.key_brightness = ks[i];
            fprintf(f, "cfg %u %u", ks[i], idle);
            for(auto k = 0; k < lights_keys; k += 1) {
                const auto x = &cfgs[c][k];
                fprintf(f, "  %u %u %u %u %u %u %u", x->idle.r, x->idle.g, x->idle.b, x->press.r, x->press.g,
                        x->press.b, x->fade_ms);
            }
            fprintf(f, "\n");
            // events: (time, key, down); key 9 = activity only
            static const auto ev = noxx::to_array<noxx::Array<u32, 3>>({{100, 0, 1}, {350, 0, 0}, {400, 1, 1}, {420, 2, 1}, {900, 1, 0}, {905, 2, 0}, {1200, 1, 1}, {1210, 1, 0}, {1500, 9, 0}, {3000, 0, 1}, {3010, 0, 0}, {3015, 0, 1}, {3500, 0, 0}});
            auto              e  = usize(0);
            for(auto t = u32(0); t <= 40000; t += 10) {
                while(e < sizeof(ev) / sizeof(ev[0]) && ev[e][0] <= t) {
                    if(ev[e][1] == 9) {
                        l.note_activity(ev[e][0]);
                        fprintf(f, "act 0 %u\n", ev[e][0]);
                    } else {
                        l.key(u8(ev[e][1]), ev[e][2] != 0, ev[e][0]);
                        fprintf(f, "%s %u %u\n", ev[e][2] ? "down" : "up", ev[e][1], ev[e][0]);
                    }
                    e += 1;
                }
                auto       k   = KeyFrame();
                const auto lit = l.keycaps(cfgs[c].data, idle, t, k);
                if(t < 4000 || t % 250 == 0 || (t > 5000 && t < 7000) || (t > 30000 && t < 31600)) {
                    fprintf(f, "f %u %d  %u %u %u  %u %u %u  %u %u %u\n", t, lit, k[0].r, k[0].g, k[0].b, k[1].r,
                            k[1].g, k[1].b, k[2].r, k[2].g, k[2].b);
                }
            }
        }
    }
    fclose(f);
}

} // namespace

auto main() -> int {
    if(getenv("FREEX_DUMP_DIR") != nullptr) {
        dump_keycaps(getenv("FREEX_DUMP_DIR"));
    }
    test_scale();
    test_profile_and_priority();
    test_shots();
    test_charging();
    test_rest();
    test_brightness();
    test_keycaps();
    test_bright_target();
    printf("lights: ok\n");
    return 0;
}
