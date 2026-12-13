#include "p256.hpp"
#include "p256-comb.hpp"
#include "p256-field.hpp"

namespace crypto::p256 {
namespace {
auto sqr_n(Bn256 a, const int n) -> Bn256 {
    for(auto i = 0; i < n; i += 1) {
        a = field::sqr(a);
    }
    return a;
}

// a^e, square-and-always-multiply so the multiply pattern does not depend on e
auto exp(const Bn256& a, const Bn256& e) -> Bn256 {
    auto r = field::one;
    for(auto i = usize(256); i > 0; i -= 1) {
        r            = field::sqr(r);
        const auto t = field::mul(r, a);
        bn_cond_assign(r, t, u32(0) - e.bit(i - 1));
    }
    return r;
}

// a^(p - 2): p - 2 = ffffffff 00000001 00000000 00000000 00000000 ffffffff ffffffff fffffffd
auto inv(const Bn256& a) -> Bn256 {
    const auto x2  = field::mul(field::sqr(a), a);    // 2^2 - 1
    const auto x3  = field::mul(field::sqr(x2), a);   // 2^3 - 1
    const auto x6  = field::mul(sqr_n(x3, 3), x3);    // 2^6 - 1
    const auto x12 = field::mul(sqr_n(x6, 6), x6);    // 2^12 - 1
    const auto x15 = field::mul(sqr_n(x12, 3), x3);   // 2^15 - 1
    const auto x30 = field::mul(sqr_n(x15, 15), x15); // 2^30 - 1
    const auto x32 = field::mul(sqr_n(x30, 2), x2);   // 2^32 - 1
    auto       t   = field::mul(sqr_n(x32, 32), a);   // ffffffff 00000001
    t              = field::mul(sqr_n(t, 128), x32);  // 00000000 00000000 00000000 ffffffff
    t              = field::mul(sqr_n(t, 32), x32);   // ffffffff
    t              = field::mul(sqr_n(t, 30), x30);   // fffffffd: 30 ones
    return field::mul(sqr_n(t, 2), a);                // 01
}

auto is_inf(const JPoint& p) -> bool {
    return p.z.is_zero();
}

auto jcond_assign(JPoint& r, const JPoint& v, const u32 mask) -> void {
    bn_cond_assign(r.x, v.x, mask);
    bn_cond_assign(r.y, v.y, mask);
    bn_cond_assign(r.z, v.z, mask);
}

auto to_jacobian(const Point& p) -> JPoint {
    if(p.inf) {
        return JPoint();
    }
    return JPoint{field::to_mont(p.x), field::to_mont(p.y), field::one};
}

auto to_affine(const JPoint& p) -> Point {
    if(is_inf(p)) {
        return infinity;
    }
    const auto zi  = inv(p.z);
    const auto zi2 = field::sqr(zi);
    return Point{
        .x = field::from_mont(field::mul(p.x, zi2)),
        .y = field::from_mont(field::mul(p.y, field::mul(zi2, zi))),
    };
}

// dbl-2001-b for a = -3
auto jdbl(const JPoint& p) -> JPoint {
    const auto delta = field::sqr(p.z);
    const auto gamma = field::sqr(p.y);
    const auto beta  = field::mul(p.x, gamma);
    const auto t0    = field::mul(field::sub(p.x, delta), field::add(p.x, delta));
    const auto alpha = field::add(field::add(t0, t0), t0);
    const auto beta4 = field::add(field::add(beta, beta), field::add(beta, beta));
    const auto x3    = field::sub(field::sqr(alpha), field::add(beta4, beta4));
    const auto yz    = field::add(p.y, p.z);
    const auto z3    = field::sub(field::sub(field::sqr(yz), gamma), delta);
    const auto g2    = field::sqr(gamma);
    const auto g4    = field::add(g2, g2);
    const auto g8    = field::add(g4, g4);
    const auto y3    = field::sub(field::mul(alpha, field::sub(beta4, x3)), field::add(g8, g8));
    return JPoint{x3, y3, z3};
}

// add-2007-bl
auto jadd(const JPoint& a, const JPoint& b) -> JPoint {
    if(is_inf(a)) {
        return b;
    }
    if(is_inf(b)) {
        return a;
    }
    const auto z1z1 = field::sqr(a.z);
    const auto z2z2 = field::sqr(b.z);
    const auto u1   = field::mul(a.x, z2z2);
    const auto u2   = field::mul(b.x, z1z1);
    const auto s1   = field::mul(field::mul(a.y, b.z), z2z2);
    const auto s2   = field::mul(field::mul(b.y, a.z), z1z1);
    const auto h    = field::sub(u2, u1);
    const auto rr   = field::sub(s2, s1);
    if(h.is_zero()) {
        // same x: either the same point (double) or opposites (infinity)
        return rr.is_zero() ? jdbl(a) : JPoint();
    }
    const auto h2 = field::add(h, h);
    const auto i  = field::sqr(h2);
    const auto j  = field::mul(h, i);
    const auto r2 = field::add(rr, rr);
    const auto v  = field::mul(u1, i);
    const auto x3 = field::sub(field::sub(field::sqr(r2), j), field::add(v, v));
    const auto sj = field::mul(s1, j);
    const auto y3 = field::sub(field::mul(r2, field::sub(v, x3)), field::add(sj, sj));
    const auto zs = field::sub(field::sub(field::sqr(field::add(a.z, b.z)), z1z1), z2z2);
    const auto z3 = field::mul(zs, h);
    return JPoint{x3, y3, z3};
}

// madd-2007-bl: a + (bx, by, 1)
auto jadd_affine(const JPoint& a, const Bn256& bx, const Bn256& by) -> JPoint {
    if(is_inf(a)) {
        return JPoint{bx, by, field::one};
    }
    const auto z1z1 = field::sqr(a.z);
    const auto u2   = field::mul(bx, z1z1);
    const auto s2   = field::mul(by, field::mul(a.z, z1z1));
    const auto h    = field::sub(u2, a.x);
    const auto sy   = field::sub(s2, a.y);
    if(h.is_zero()) {
        return sy.is_zero() ? jdbl(a) : JPoint();
    }
    const auto hh = field::sqr(h);
    const auto i  = field::add(field::add(hh, hh), field::add(hh, hh));
    const auto j  = field::mul(h, i);
    const auto r  = field::add(sy, sy);
    const auto v  = field::mul(a.x, i);
    const auto x3 = field::sub(field::sub(field::sqr(r), j), field::add(v, v));
    const auto yj = field::mul(a.y, j);
    const auto y3 = field::sub(field::mul(r, field::sub(v, x3)), field::add(yj, yj));
    const auto z3 = field::sub(field::sub(field::sqr(field::add(a.z, h)), z1z1), hh);
    return JPoint{x3, y3, z3};
}

// 0 if a == b, 0xffffffff otherwise
auto mask_ne(const u32 a, const u32 b) -> u32 {
    const auto d = a ^ b;
    return u32(0) - ((d | (u32(0) - d)) >> 31);
}

constexpr auto slice = 16; // doublings per Mul::step()

// (p - 1) / 2 and (p + 1) / 4
constexpr auto qr_exp   = bn_rshift1(prime);
constexpr auto sqrt_exp = [] {
    auto r = Bn256();
    bn_add(r, bn_rshift1(bn_rshift1(prime)), Bn256::from_u32(1));
    return r;
}();
} // namespace

auto is_on_curve(const Point& p) -> bool {
    if(p.inf || bn_cmp(p.x, prime) >= 0 || bn_cmp(p.y, prime) >= 0) {
        return false;
    }
    const auto x   = field::to_mont(p.x);
    const auto y   = field::to_mont(p.y);
    const auto x3  = field::mul(field::sqr(x), x);
    const auto x3v = field::sub(x3, field::add(field::add(x, x), x)); // x^3 - 3x
    const auto rhs = field::add(x3v, field::to_mont(coeff_b));
    return field::sqr(y) == rhs;
}

auto add(const Point& a, const Point& b) -> Point {
    return to_affine(jadd(to_jacobian(a), to_jacobian(b)));
}

auto Mul::start(const Point& p, const Bn256& scalar) -> void {
    table[0] = to_jacobian(p);
    acc      = JPoint();
    k        = scalar;
    pos      = 0;
    phase    = Phase::table;
}

auto Mul::start_base(const Bn256& scalar) -> void {
    acc   = JPoint();
    k     = scalar;
    pos   = 0;
    phase = Phase::comb;
}

auto Mul::step() -> bool {
    switch(phase) {
    case Phase::table:
        for(auto i = 1; i < 15; i += 1) {
            // (i + 1) p
            table[i] = (i & 1) ? jdbl(table[i / 2]) : jadd(table[i - 1], table[0]);
        }
        phase = Phase::window;
        break;
    case Phase::window:
        for(auto n = 0; n < slice / 4; n += 1, pos += 1) {
            const auto bit = 252 - 4 * pos;
            const auto idx = k.w[bit / 32] >> (bit % 32) & 0xf;
            for(auto i = 0; i < 4; i += 1) {
                acc = jdbl(acc);
            }
            auto t = JPoint();
            for(auto i = 0; i < 15; i += 1) {
                jcond_assign(t, table[i], ~mask_ne(idx, u32(i + 1)));
            }
            jcond_assign(acc, jadd(acc, t), mask_ne(idx, 0));
        }
        if(pos == 64) {
            phase = Phase::affine;
        }
        break;
    case Phase::comb:
        for(auto n = 0; n < slice; n += 1, pos += 1) {
            const auto col = 63 - pos;
            const auto idx = k.bit(col) | k.bit(col + 64) << 1 | k.bit(col + 128) << 2 | k.bit(col + 192) << 3;
            acc            = jdbl(acc);
            auto tx        = Bn256();
            auto ty        = Bn256();
            for(auto i = 0; i < 15; i += 1) {
                const auto m = ~mask_ne(idx, u32(i + 1));
                bn_cond_assign(tx, comb::table[i].x, m);
                bn_cond_assign(ty, comb::table[i].y, m);
            }
            jcond_assign(acc, jadd_affine(acc, tx, ty), mask_ne(idx, 0));
        }
        if(pos == 64) {
            phase = Phase::affine;
        }
        break;
    case Phase::affine:
        out   = to_affine(acc);
        phase = Phase::done;
        break;
    case Phase::done:
        break;
    }
    return phase == Phase::done;
}

auto Mul::clear() -> void {
    __builtin_memset(table, 0, sizeof(table));
    acc   = JPoint();
    k     = Bn256();
    phase = Phase::done;
}

auto mul(const Point& p, const Bn256& scalar) -> Point {
    auto m = Mul();
    m.start(p, scalar);
    while(!m.step()) {
    }
    return m.result();
}

auto negate(const Point& p) -> Point {
    if(p.inf || p.y.is_zero()) {
        return p;
    }
    auto r = p;
    bn_sub(r.y, prime, p.y);
    return r;
}

auto sswu(const Bn256& u) -> Point {
    // all arithmetic in the montgomery domain; a = -3, z = -10
    const auto a  = field::sub(Bn256(), field::to_mont(Bn256::from_u32(3)));
    const auto b  = field::to_mont(coeff_b);
    const auto z  = field::sub(Bn256(), field::to_mont(Bn256::from_u32(10)));
    const auto um = field::to_mont(u);

    // m = z^2*u^4 + z*u^2 = t1 + t1^2 where t1 = z*u^2
    const auto u2 = field::sqr(um);
    const auto t1 = field::mul(z, u2);
    const auto m  = field::add(t1, field::sqr(t1));

    // t = 1/m (or 0 when m == 0)
    const auto m_is_zero = m.is_zero();
    const auto t         = m_is_zero ? Bn256() : inv(m);

    // x1 = CSEL(m==0, b/(z*a), (-b/a)*(1+t))
    const auto x1a = field::mul(b, inv(field::mul(z, a)));
    const auto x1b = field::mul(field::mul(field::sub(Bn256(), b), inv(a)), field::add(field::one, t));
    const auto x1  = m_is_zero ? x1a : x1b;

    const auto gx1 = field::add(field::add(field::mul(field::sqr(x1), x1), field::mul(a, x1)), b);
    const auto x2  = field::mul(field::mul(z, u2), x1);
    const auto gx2 = field::add(field::add(field::mul(field::sqr(x2), x2), field::mul(a, x2)), b);

    // gx1 is a QR iff gx1^((p-1)/2) is 0 or 1
    const auto legendre  = exp(gx1, qr_exp);
    const auto gx1_is_qr = legendre.is_zero() || legendre == field::one;

    const auto x = field::from_mont(gx1_is_qr ? x1 : x2);
    const auto v = gx1_is_qr ? gx1 : gx2;

    // y = sqrt(v) = v^((p+1)/4) since p == 3 mod 4
    auto y = field::from_mont(exp(v, sqrt_exp));

    // flip y so its parity matches u's
    if((y.w[0] & 1) != (u.w[0] & 1)) {
        bn_sub(y, prime, y);
    }
    return Point{x, y};
}

auto scalar_add(const Bn256& a, const Bn256& b) -> Bn256 {
    return bn_mod_add(a, b, order);
}

auto scalar_valid(const Bn256& s) -> bool {
    return bn_cmp(s, Bn256::from_u32(1)) > 0 && bn_cmp(s, order) < 0;
}
} // namespace crypto::p256
