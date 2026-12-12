#include "p256.hpp"
#include "p256-comb.hpp"
#include "p256-field.hpp"

namespace crypto::p256 {
namespace {
// the field in the montgomery domain (p256-field.hpp)
struct Fp {
    static constexpr auto one = field::one;

    auto mul(const Bn256& a, const Bn256& b) const -> Bn256 {
        return field::mul(a, b);
    }

    auto sqr(const Bn256& a) const -> Bn256 {
        return field::sqr(a);
    }

    auto to_mont(const Bn256& a) const -> Bn256 {
        return field::to_mont(a);
    }

    auto from_mont(const Bn256& a) const -> Bn256 {
        return field::from_mont(a);
    }

    auto sqr_n(Bn256 a, const int n) const -> Bn256 {
        for(auto i = 0; i < n; i += 1) {
            a = sqr(a);
        }
        return a;
    }

    auto add(const Bn256& a, const Bn256& b) const -> Bn256 {
        return field::add(a, b);
    }

    auto sub(const Bn256& a, const Bn256& b) const -> Bn256 {
        return field::sub(a, b);
    }

    // a^e, square-and-always-multiply so the multiply pattern does not depend on e
    auto exp(const Bn256& a, const Bn256& e) const -> Bn256 {
        auto r = one;
        for(auto i = usize(256); i > 0; i -= 1) {
            r            = sqr(r);
            const auto t = mul(r, a);
            bn_cond_assign(r, t, u32(0) - e.bit(i - 1));
        }
        return r;
    }

    // a^(p - 2): p - 2 = ffffffff 00000001 00000000 00000000 00000000 ffffffff ffffffff fffffffd
    auto inv(const Bn256& a) const -> Bn256 {
        const auto x2  = mul(sqr(a), a);           // 2^2 - 1
        const auto x3  = mul(sqr(x2), a);          // 2^3 - 1
        const auto x6  = mul(sqr_n(x3, 3), x3);    // 2^6 - 1
        const auto x12 = mul(sqr_n(x6, 6), x6);    // 2^12 - 1
        const auto x15 = mul(sqr_n(x12, 3), x3);   // 2^15 - 1
        const auto x30 = mul(sqr_n(x15, 15), x15); // 2^30 - 1
        const auto x32 = mul(sqr_n(x30, 2), x2);   // 2^32 - 1
        auto       t   = mul(sqr_n(x32, 32), a);   // ffffffff 00000001
        t              = mul(sqr_n(t, 128), x32);  // 00000000 00000000 00000000 ffffffff
        t              = mul(sqr_n(t, 32), x32);   // ffffffff
        t              = mul(sqr_n(t, 30), x30);   // fffffffd: 30 ones
        return mul(sqr_n(t, 2), a);                // 01
    }
};

constexpr auto fp = Fp();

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
    return JPoint{fp.to_mont(p.x), fp.to_mont(p.y), Fp::one};
}

auto to_affine(const JPoint& p) -> Point {
    if(is_inf(p)) {
        return infinity;
    }
    const auto zi  = fp.inv(p.z);
    const auto zi2 = fp.sqr(zi);
    return Point{
        .x = fp.from_mont(fp.mul(p.x, zi2)),
        .y = fp.from_mont(fp.mul(p.y, fp.mul(zi2, zi))),
    };
}

// dbl-2001-b for a = -3
auto jdbl(const JPoint& p) -> JPoint {
    const auto delta = fp.sqr(p.z);
    const auto gamma = fp.sqr(p.y);
    const auto beta  = fp.mul(p.x, gamma);
    const auto t0    = fp.mul(fp.sub(p.x, delta), fp.add(p.x, delta));
    const auto alpha = fp.add(fp.add(t0, t0), t0);
    const auto beta4 = fp.add(fp.add(beta, beta), fp.add(beta, beta));
    const auto x3    = fp.sub(fp.sqr(alpha), fp.add(beta4, beta4));
    const auto yz    = fp.add(p.y, p.z);
    const auto z3    = fp.sub(fp.sub(fp.sqr(yz), gamma), delta);
    const auto g2    = fp.sqr(gamma);
    const auto g4    = fp.add(g2, g2);
    const auto g8    = fp.add(g4, g4);
    const auto y3    = fp.sub(fp.mul(alpha, fp.sub(beta4, x3)), fp.add(g8, g8));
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
    const auto z1z1 = fp.sqr(a.z);
    const auto z2z2 = fp.sqr(b.z);
    const auto u1   = fp.mul(a.x, z2z2);
    const auto u2   = fp.mul(b.x, z1z1);
    const auto s1   = fp.mul(fp.mul(a.y, b.z), z2z2);
    const auto s2   = fp.mul(fp.mul(b.y, a.z), z1z1);
    const auto h    = fp.sub(u2, u1);
    const auto rr   = fp.sub(s2, s1);
    if(h.is_zero()) {
        // same x: either the same point (double) or opposites (infinity)
        return rr.is_zero() ? jdbl(a) : JPoint();
    }
    const auto h2 = fp.add(h, h);
    const auto i  = fp.sqr(h2);
    const auto j  = fp.mul(h, i);
    const auto r2 = fp.add(rr, rr);
    const auto v  = fp.mul(u1, i);
    const auto x3 = fp.sub(fp.sub(fp.sqr(r2), j), fp.add(v, v));
    const auto sj = fp.mul(s1, j);
    const auto y3 = fp.sub(fp.mul(r2, fp.sub(v, x3)), fp.add(sj, sj));
    const auto zs = fp.sub(fp.sub(fp.sqr(fp.add(a.z, b.z)), z1z1), z2z2);
    const auto z3 = fp.mul(zs, h);
    return JPoint{x3, y3, z3};
}

// madd-2007-bl: a + (bx, by, 1)
auto jadd_affine(const JPoint& a, const Bn256& bx, const Bn256& by) -> JPoint {
    if(is_inf(a)) {
        return JPoint{bx, by, Fp::one};
    }
    const auto z1z1 = fp.sqr(a.z);
    const auto u2   = fp.mul(bx, z1z1);
    const auto s2   = fp.mul(by, fp.mul(a.z, z1z1));
    const auto h    = fp.sub(u2, a.x);
    const auto sy   = fp.sub(s2, a.y);
    if(h.is_zero()) {
        return sy.is_zero() ? jdbl(a) : JPoint();
    }
    const auto hh = fp.sqr(h);
    const auto i  = fp.add(fp.add(hh, hh), fp.add(hh, hh));
    const auto j  = fp.mul(h, i);
    const auto r  = fp.add(sy, sy);
    const auto v  = fp.mul(a.x, i);
    const auto x3 = fp.sub(fp.sub(fp.sqr(r), j), fp.add(v, v));
    const auto yj = fp.mul(a.y, j);
    const auto y3 = fp.sub(fp.mul(r, fp.sub(v, x3)), fp.add(yj, yj));
    const auto z3 = fp.sub(fp.sub(fp.sqr(fp.add(a.z, h)), z1z1), hh);
    return JPoint{x3, y3, z3};
}

// 0 if a == b, 0xffffffff otherwise
auto mask_ne(const u32 a, const u32 b) -> u32 {
    const auto d = a ^ b;
    return u32(0) - ((d | (u32(0) - d)) >> 31);
}

constexpr auto slice = 16; // doublings per Mul::step()
} // namespace

auto field_inv(const Bn256& a) -> Bn256 {
    return fp.inv(a);
}

auto is_on_curve(const Point& p) -> bool {
    if(p.inf || bn_cmp(p.x, prime) >= 0 || bn_cmp(p.y, prime) >= 0) {
        return false;
    }
    const auto x   = fp.to_mont(p.x);
    const auto y   = fp.to_mont(p.y);
    const auto x3  = fp.mul(fp.sqr(x), x);
    const auto x3v = fp.sub(x3, fp.add(fp.add(x, x), x)); // x^3 - 3x
    const auto rhs = fp.add(x3v, fp.to_mont(coeff_b));
    return fp.sqr(y) == rhs;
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
    case Phase::idle:
    case Phase::done:
        break;
    }
    return phase == Phase::done;
}

auto Mul::clear() -> void {
    __builtin_memset(table, 0, sizeof(table));
    acc   = JPoint();
    k     = Bn256();
    phase = Phase::idle;
}

auto mul(const Point& p, const Bn256& scalar) -> Point {
    auto m = Mul();
    m.start(p, scalar);
    while(!m.step()) {
    }
    return m.result();
}

auto mul_base(const Bn256& scalar) -> Point {
    auto m = Mul();
    m.start_base(scalar);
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

auto is_quadratic_residue(const Bn256& a) -> bool {
    // legendre symbol: a^((p-1)/2) == 1
    auto pm1 = Bn256();
    bn_sub(pm1, prime, Bn256::from_u32(1));
    return fp.exp(fp.to_mont(a), bn_rshift1(pm1)) == Fp::one;
}

auto sqrt(const Bn256& a) -> noxx::Optional<Bn256> {
    // p == 3 mod 4, so sqrt(a) = a^((p+1)/4) when a is a QR
    auto pp1 = Bn256();
    bn_add(pp1, prime, Bn256::from_u32(1));
    const auto e  = bn_rshift1(bn_rshift1(pp1));
    const auto am = fp.to_mont(a);
    const auto s  = fp.exp(am, e);
    if(fp.sqr(s) != am) {
        return noxx::nullopt;
    }
    return fp.from_mont(s);
}

auto sswu(const Bn256& u) -> Point {
    // all arithmetic in the montgomery domain; a = -3, z = -10
    const auto a  = fp.sub(Bn256(), fp.to_mont(Bn256::from_u32(3)));
    const auto b  = fp.to_mont(coeff_b);
    const auto z  = fp.sub(Bn256(), fp.to_mont(Bn256::from_u32(10)));
    const auto um = fp.to_mont(u);

    // m = z^2*u^4 + z*u^2 = t1 + t1^2 where t1 = z*u^2
    const auto u2 = fp.sqr(um);
    const auto t1 = fp.mul(z, u2);
    const auto m  = fp.add(t1, fp.sqr(t1));

    // t = 1/m (or 0 when m == 0)
    const auto m_is_zero = m.is_zero();
    const auto t         = m_is_zero ? Bn256() : fp.inv(m);

    // x1 = CSEL(m==0, b/(z*a), (-b/a)*(1+t))
    const auto x1a = fp.mul(b, fp.inv(fp.mul(z, a)));
    const auto x1b = fp.mul(fp.mul(fp.sub(Bn256(), b), fp.inv(a)), fp.add(Fp::one, t));
    const auto x1  = m_is_zero ? x1a : x1b;

    const auto gx1 = fp.add(fp.add(fp.mul(fp.sqr(x1), x1), fp.mul(a, x1)), b);
    const auto x2  = fp.mul(fp.mul(z, u2), x1);
    const auto gx2 = fp.add(fp.add(fp.mul(fp.sqr(x2), x2), fp.mul(a, x2)), b);

    // gx1 is a QR iff gx1^((p-1)/2) is 0 or 1
    auto pm1 = Bn256();
    bn_sub(pm1, prime, Bn256::from_u32(1));
    const auto legendre  = fp.exp(gx1, bn_rshift1(pm1));
    const auto gx1_is_qr = legendre.is_zero() || legendre == Fp::one;

    const auto x = fp.from_mont(gx1_is_qr ? x1 : x2);
    const auto v = gx1_is_qr ? gx1 : gx2;

    // y = sqrt(v) = v^((p+1)/4) since p == 3 mod 4
    auto pp1 = Bn256();
    bn_add(pp1, prime, Bn256::from_u32(1));
    auto y = fp.from_mont(fp.exp(v, bn_rshift1(bn_rshift1(pp1))));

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
