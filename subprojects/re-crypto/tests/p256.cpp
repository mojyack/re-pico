#include "crypto/p256.hpp"
#include "crypto/p256-comb.hpp"
#include "crypto/p256-field.hpp"
#include "util.hpp"

#include <noxx/assert.hpp>

namespace {
constexpr auto error_value = false;

namespace p256 = crypto::p256;
using crypto::Bn256;

auto bn(const char* const hex) -> Bn256 {
    auto bytes = noxx::Array<u8, 32>();
    if(test::from_hex(hex, bytes) != bytes.size()) {
        printf("bad test vector: %s\n", hex);
        return Bn256();
    }
    return Bn256::from_be_bytes(bytes.data);
}

auto bn_matches(const Bn256& v, const char* const hex) -> bool {
    auto bytes = noxx::Array<u8, 32>();
    v.to_be_bytes(bytes.data);
    ensure(test::matches(bytes, hex));
    return true;
}

auto bn_basics() -> bool {
    const auto a = bn("6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296");
    ensure(a == p256::gen_x);
    ensure(bn_matches(a, "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296"));
    // montgomery roundtrip and multiplication identity
    constexpr auto fp = crypto::Field::make(p256::prime);
    const auto     am = fp.to_mont(a);
    ensure(fp.from_mont(am) == a);
    ensure(fp.mul(am, fp.one_m) == am);
    // (x * x^-1) == 1
    ensure(fp.mul(am, fp.inv(am)) == fp.one_m);
    return true;
}

auto curve_basics() -> bool {
    ensure(p256::is_on_curve(p256::generator));
    auto off = p256::generator;
    off.y.w[0] ^= 1;
    ensure(!p256::is_on_curve(off));

    // 2G, known nist vector
    const auto g2 = p256::add(p256::generator, p256::generator);
    ensure(p256::is_on_curve(g2));
    ensure(bn_matches(g2.x, "7cf27b188d034f7e8a52380304b51ac3c08969e277f21b35a60b48fc47669978"));
    ensure(bn_matches(g2.y, "07775510db8ed040293d9ac69f7430dbba7dade63ce982299e04b79d227873d1"));
    ensure(p256::mul(p256::generator, Bn256::from_u32(2)) == g2);
    ensure(p256::mul(p256::generator, Bn256::from_u32(1)) == p256::generator);

    // G + (-G) == infinity; n * G == infinity
    ensure(p256::add(p256::generator, p256::negate(p256::generator)).inf);
    ensure(p256::mul(p256::generator, p256::order).inf);
    return true;
}

// rfc 5903 section 8.1 (256-bit random ecp group dh vectors)
auto ecdh_rfc5903() -> bool {
    const auto i_priv = bn("c88f01f510d9ac3f70a292daa2316de544e9aab8afe84049c62a9c57862d1433");
    const auto r_priv = bn("c6ef9c5d78ae012a011164acb397ce2088685d8f06bf9be0b283ab46476bee53");

    const auto i_pub = p256::mul(p256::generator, i_priv);
    ensure(bn_matches(i_pub.x, "dad0b65394221cf9b051e1feca5787d098dfe637fc90b9ef945d0c3772581180"));
    ensure(bn_matches(i_pub.y, "5271a0461cdb8252d61f1c456fa3e59ab1f45b33accf5f58389e0577b8990bb3"));

    const auto r_pub = p256::mul(p256::generator, r_priv);
    ensure(bn_matches(r_pub.x, "d12dfb5289c8d4f81208b70270398c342296970a0bccb74c736fc7554494bf63"));
    ensure(bn_matches(r_pub.y, "56fbf3ca366cc23e8157854c13c58d6aac23f046ada30f8353e74f33039872ab"));

    // both sides derive the same shared secret
    const auto s1 = p256::mul(r_pub, i_priv);
    const auto s2 = p256::mul(i_pub, r_priv);
    ensure(bn_matches(s1.x, "d6840f6b42f6edafd13116e0e12565202fef8e9ece7dce03812464d04b9442de"));
    ensure(s1 == s2);
    return true;
}

auto field_helpers() -> bool {
    // gy^2 is a qr and its roots are +-gy
    constexpr auto fp = crypto::Field::make(p256::prime);
    const auto     y2 = fp.from_mont(fp.sqr(fp.to_mont(p256::gen_y)));
    ensure(p256::is_quadratic_residue(y2));
    unwrap(root, p256::sqrt(y2));
    auto neg = Bn256();
    crypto::bn_sub(neg, p256::prime, root);
    ensure(root == p256::gen_y || neg == p256::gen_y);

    // p == 3 mod 4, so -1 is a non-residue
    auto minus1 = Bn256();
    crypto::bn_sub(minus1, p256::prime, Bn256::from_u32(1));
    ensure(!p256::is_quadratic_residue(minus1));
    ensure(!p256::sqrt(minus1));
    return true;
}

auto scalar_helpers() -> bool {
    // (order - 1) + 2 == 1 mod order
    auto nm1 = Bn256();
    crypto::bn_sub(nm1, p256::order, Bn256::from_u32(1));
    ensure(p256::scalar_add(nm1, Bn256::from_u32(2)) == Bn256::from_u32(1));
    ensure(p256::scalar_valid(Bn256::from_u32(2)));
    ensure(p256::scalar_valid(nm1));
    ensure(!p256::scalar_valid(Bn256::from_u32(0)));
    ensure(!p256::scalar_valid(Bn256::from_u32(1)));
    ensure(!p256::scalar_valid(p256::order));
    return true;
}

// xorshift64 for test values
auto rnd_state = u64(0x9e3779b97f4a7c15);

auto rnd32() -> u32 {
    rnd_state ^= rnd_state << 13;
    rnd_state ^= rnd_state >> 7;
    rnd_state ^= rnd_state << 17;
    return u32(rnd_state >> 16);
}

// random below m, with runs of all-ones and all-zero words now and then
auto rnd_below(const Bn256& m) -> Bn256 {
    while(true) {
        auto r = Bn256();
        for(auto i = 0; i < 8; i += 1) {
            const auto kind = rnd32() % 8;
            r.w[i]          = kind == 0 ? 0 : kind == 1 ? 0xffffffff
                                                        : rnd32();
        }
        if(crypto::bn_cmp(r, m) < 0) {
            return r;
        }
    }
}

constexpr auto fm = crypto::Field::make(p256::prime);

// the field against the generic montgomery one
auto field_ops() -> bool {
    auto pm1 = Bn256();
    crypto::bn_sub(pm1, p256::prime, Bn256::from_u32(1));
    auto pm2 = Bn256();
    crypto::bn_sub(pm2, p256::prime, Bn256::from_u32(2));
    const auto edges = noxx::to_array<Bn256>({Bn256(), Bn256::from_u32(1), Bn256::from_u32(2), pm1, pm2, p256::gen_x, p256::gen_y,
                                              Bn256{{0, 0, 0, 0, 0, 0, 0, 0x80000000}}, Bn256{{0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0, 0xffffffff}}});
    auto       check = [&](const Bn256& a, const Bn256& b) -> bool {
        // the same montgomery domain (r = 2^256)
        ensure(crypto::p256::field::mul(a, b) == fm.mul(a, b));
        ensure(crypto::p256::field::mul(b, a) == fm.mul(a, b));
        ensure(crypto::p256::field::sqr(a) == fm.sqr(a));
        ensure(crypto::p256::field::add(a, b) == fm.add(a, b));
        ensure(crypto::p256::field::sub(a, b) == fm.sub(a, b));
        ensure(crypto::p256::field::to_mont(a) == fm.to_mont(a));
        ensure(crypto::p256::field::from_mont(a) == fm.from_mont(a));
        if(!a.is_zero()) {
            ensure(crypto::p256::field::mul(a, p256::field_inv(a)) == crypto::p256::field::one);
        }
        return true;
    };
    for(auto i = usize(0); i < edges.size(); i += 1) {
        for(auto j = usize(0); j < edges.size(); j += 1) {
            ensure(check(edges[i], edges[j]));
        }
    }
    for(auto i = 0; i < 2000; i += 1) {
        ensure(check(rnd_below(p256::prime), rnd_below(p256::prime)));
    }
    return true;
}

// affine double-and-add over the montgomery field: the reference for the scalar multiplications
auto ref_add(const p256::Point& a, const p256::Point& b) -> p256::Point {
    if(a.inf) {
        return b;
    }
    if(b.inf) {
        return a;
    }
    const auto ax = fm.to_mont(a.x), ay = fm.to_mont(a.y), bx = fm.to_mont(b.x), by = fm.to_mont(b.y);
    auto       l = Bn256();
    if(a.x == b.x) {
        if(fm.add(ay, by).is_zero()) {
            return p256::infinity;
        }
        const auto x2 = fm.sqr(ax);
        const auto n  = fm.sub(fm.add(fm.add(x2, x2), x2), fm.to_mont(Bn256::from_u32(3)));
        l             = fm.mul(n, fm.inv(fm.add(ay, ay)));
    } else {
        l = fm.mul(fm.sub(by, ay), fm.inv(fm.sub(bx, ax)));
    }
    const auto x = fm.sub(fm.sub(fm.sqr(l), ax), bx);
    const auto y = fm.sub(fm.mul(l, fm.sub(ax, x)), ay);
    return p256::Point{fm.from_mont(x), fm.from_mont(y)};
}

auto ref_mul(const p256::Point& p, const Bn256& k) -> p256::Point {
    auto r = p256::infinity;
    for(auto i = usize(256); i > 0; i -= 1) {
        r = ref_add(r, r);
        if(k.bit(i - 1)) {
            r = ref_add(r, p);
        }
    }
    return r;
}

auto scalar_mul() -> bool {
    // the comb table
    for(auto i = 1; i < 16; i += 1) {
        auto e = Bn256();
        for(auto j = 0; j < 4; j += 1) {
            if(i >> j & 1) {
                e.w[2 * j] = 1;
            }
        }
        const auto q = ref_mul(p256::generator, e);
        ensure(q.x == fm.from_mont(crypto::p256::comb::table[i - 1].x) && q.y == fm.from_mont(crypto::p256::comb::table[i - 1].y));
    }
    auto nm1 = Bn256();
    crypto::bn_sub(nm1, p256::order, Bn256::from_u32(1));
    auto all = Bn256();
    crypto::bn_sub(all, Bn256(), Bn256::from_u32(1));
    const auto edges = noxx::to_array<Bn256>({Bn256::from_u32(1), Bn256::from_u32(2), Bn256::from_u32(3), Bn256::from_u32(15), Bn256::from_u32(16),
                                              Bn256::from_u32(17), nm1, all, Bn256{{0, 0, 1, 0, 0, 0, 0, 0}}, Bn256{{0, 0, 0, 0, 0, 0, 1, 0}},
                                              Bn256{{1, 0, 1, 0, 1, 0, 1, 0}}, Bn256{{0, 0, 0, 0, 0, 0, 0, 0x80000000}}});
    const auto other = p256::mul(p256::generator, Bn256::from_u32(0x12345));
    auto       check = [&](const Bn256& k) -> bool {
        const auto rg = ref_mul(p256::generator, k);
        ensure(p256::mul_base(k) == rg);
        ensure(p256::mul(p256::generator, k) == rg);
        ensure(p256::mul(other, k) == ref_mul(other, k));
        return true;
    };
    for(auto i = usize(0); i < edges.size(); i += 1) {
        ensure(check(edges[i]));
    }
    for(auto i = 0; i < 24; i += 1) {
        ensure(check(rnd_below(p256::order)));
    }
    ensure(p256::mul_base(Bn256()).inf);
    ensure(p256::mul_base(p256::order).inf);
    ensure(p256::mul(other, Bn256()).inf);
    ensure(p256::mul(other, p256::order).inf);

    // the slices
    const auto  k = rnd_below(p256::order);
    static auto m = p256::Mul();
    auto        n = 0;
    m.start(other, k);
    ensure(m.busy());
    while(!m.step()) {
        n += 1;
    }
    ensure(n + 1 == 18 && m.done() && m.result() == ref_mul(other, k));
    n = 0;
    m.start_base(k);
    while(!m.step()) {
        n += 1;
    }
    ensure(n + 1 == 5 && m.result() == ref_mul(p256::generator, k));
    m.clear();
    ensure(!m.busy() && !m.done());
    return true;
}
} // namespace

auto main() -> int {
    constexpr auto error_value = 1;
    ensure(bn_basics());
    ensure(curve_basics());
    ensure(ecdh_rfc5903());
    ensure(field_helpers());
    ensure(scalar_helpers());
    ensure(field_ops());
    ensure(scalar_mul());
    printf("pass\n");
    return 0;
}
