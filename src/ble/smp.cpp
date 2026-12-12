#include <hal/rng.hpp>
#include <noxx/array.hpp>

#include "../crypto/p256.hpp"
#include "internal.hpp"
#include "link.hpp"
#include "sec.hpp"
#include "smp.hpp"

namespace ble::smp {
namespace {
using namespace host::detail;
using sec::Block;

constexpr auto cid = u16(6);

struct Op {
    enum : u8 {
        PairingRequest  = 0x01,
        PairingResponse = 0x02,
        PairingConfirm  = 0x03,
        PairingRandom   = 0x04,
        PairingFailed   = 0x05,
        IdentityInfo    = 0x08,
        IdentityAddress = 0x09,
        PublicKey       = 0x0c,
        SecurityRequest = 0x0b,
        DhkeyCheck      = 0x0d,
    };
};

struct Reason {
    enum : u8 {
        AuthRequirements = 0x03,
        ConfirmFailed    = 0x04,
        NotSupported     = 0x05,
        KeySize          = 0x06,
        Unspecified      = 0x08,
        InvalidParams    = 0x0a,
        DhkeyCheckFailed = 0x0b,
    };
};

struct Auth {
    enum : u8 {
        Bonding = 0x01,
        Sc      = 0x08,
    };
};

constexpr auto io_no_input_no_output = u8(0x03);
constexpr auto key_id                = u8(0x02); // IdKey in the key distribution

enum class Step : u8 {
    idle,
    public_key, // the response sent, waiting for the central's public key
    random,     // our confirm sent, waiting for na
    check,      // nb sent, waiting for the dhkey check
    encrypt,    // eb sent, waiting for the encryption with the ltk
    keys,       // encrypted, waiting for the central's identity keys
};

// big numbers in the pdus are lsb first
auto reversed(const u8* const src, u8* const dst, const usize n) -> void {
    for(auto i = usize(0); i < n; i += 1) {
        dst[i] = src[n - 1 - i];
    }
}

auto block_from_pdu(const u8* const src) -> Block {
    auto b = Block();
    reversed(src, b.data, 16);
    return b;
}

auto step     = Step::idle;
auto iocap_a  = noxx::Array<u8, 3>(); // auth, oob, io of the central's request
auto iocap_b  = noxx::Array<u8, 3>();
auto key_dist = u8(0); // what the central distributes
auto received = u8(0); // of key_dist
// p-256: our private key, our public key and the central's (x then y, msb first), the shared x
auto priv  = crypto::Bn256();
auto pkb   = noxx::Array<u8, 64>();
auto pka   = noxx::Array<u8, 64>();
auto dhkey = noxx::Array<u8, 32>();
// the scalar multiplications run in slices from work(): the key pair of the next pairing ahead of it, the
// dhkey after our public key and confirm are out (it is needed at the central's dhkey check)
enum class Job : u8 {
    none,
    key,
    dhkey,
};
auto mul       = crypto::p256::Mul();
auto job       = Job::none;
auto job_t0    = u32(0);
auto job_ms    = u32(0); // in the slices
auto job_max   = u32(0); // the longest slice
auto key_ready = false;  // priv and pkb, unused
auto dhkey_bad = false;  // the shared point was infinity
auto na        = Block();
auto nb        = Block();
auto ltk       = Block();
auto a1        = noxx::Array<u8, 7>(); // the central's address type then address (msb first), a2 ours
auto a2        = noxx::Array<u8, 7>();
auto bond      = host::Bond();

auto send(const u8* const data, const usize len) -> void {
    l2cap_send(cid, data, len);
}

// the pairing is over: no dhkey to compute
auto end_pairing() -> void {
    step = Step::idle;
    if(job == Job::dhkey) {
        mul.clear();
        job  = Job::none;
        priv = crypto::Bn256();
    }
}

auto fail(const u8 reason) -> void {
    log<"{} smp: failed {02x}\n">(now_ms(), reason);
    const auto pdu = noxx::to_array<u8>({Op::PairingFailed, reason});
    send(pdu.data, pdu.size());
    end_pairing();
}

auto random(u8* const out, const usize n) -> void {
    rng::fill({out, n});
}

auto address(u8 (&out)[7], const u8 type, const u8 (&addr)[6]) -> void {
    out[0] = type;
    reversed(addr, out + 1, 6);
}

auto start_key() -> void {
    while(true) {
        auto r = noxx::Array<u8, 32>::uninit();
        random(r.data, r.size());
        priv = crypto::Bn256::from_be_bytes(r.data);
        if(crypto::p256::scalar_valid(priv)) {
            break;
        }
    }
    mul.start_base(priv);
    job     = Job::key;
    job_t0  = now_ms();
    job_ms  = 0;
    job_max = 0;
}

auto slice() -> void {
    const auto t0   = now_ms();
    const auto done = mul.step();
    const auto ms   = now_ms() - t0;
    job_ms += ms;
    job_max = ms > job_max ? ms : job_max;
    if(!done) {
        return;
    }
    const auto& q = mul.result();
    if(job == Job::key) {
        q.x.to_be_bytes(pkb.data);
        q.y.to_be_bytes(pkb.data + 32);
        key_ready = true;
        log<"{} smp: key pair in {} ms ({} ms of work, slices up to {} ms)\n">(now_ms(), now_ms() - job_t0, job_ms, job_max);
    } else {
        dhkey_bad = q.inf;
        q.x.to_be_bytes(dhkey.data);
        priv = crypto::Bn256(); // used up
        log<"{} smp: dhkey in {} ms ({} ms of work, slices up to {} ms)\n">(now_ms(), now_ms() - job_t0, job_ms, job_max);
    }
    mul.clear();
    job = Job::none;
}

// the rest of the running job now
auto finish_job() -> void {
    while(job != Job::none) {
        slice();
    }
}

auto on_request(const u8* const d, const usize len) -> void {
    if(len != 6) {
        fail(Reason::InvalidParams);
        return;
    }
    end_pairing(); // a pairing request starts over
    if(config.allow_pairing != nullptr && !config.allow_pairing()) {
        fail(Reason::NotSupported);
        return;
    }
    // io, oob, auth, max key size, initiator keys, responder keys
    const auto auth = d[2];
    if(!(auth & Auth::Sc)) {
        fail(Reason::AuthRequirements);
        return;
    }
    if(d[3] < 16) {
        fail(Reason::KeySize);
        return;
    }
    iocap_a[0]        = auth;
    iocap_a[1]        = d[1];
    iocap_a[2]        = d[0];
    key_dist          = d[4] & key_id;
    received          = 0;
    const auto auth_b = u8(Auth::Sc | (auth & Auth::Bonding));
    iocap_b[0]        = auth_b;
    iocap_b[1]        = 0;
    iocap_b[2]        = io_no_input_no_output;
    const auto rsp    = noxx::to_array<u8>({Op::PairingResponse, io_no_input_no_output, 0, auth_b, 16, key_dist, 0});
    send(rsp.data, rsp.size());
    auto addr = noxx::Array<u8, 6>::uninit();
    auto type = peer(addr.data);
    address(a1.data, type, addr.data);
    __builtin_memcpy(bond.addr, addr.data, 6);
    bond.addr_type = type;
    __builtin_memset(bond.irk, 0, 16);
    type = local(addr.data);
    address(a2.data, type, addr.data);
    step = Step::public_key;
}

auto on_public_key(const u8* const d, const usize len) -> void {
    if(len != 64) {
        fail(Reason::InvalidParams);
        return;
    }
    reversed(d, pka.data, 32);
    reversed(d + 32, pka.data + 32, 32);
    const auto q =
        crypto::p256::Point{crypto::Bn256::from_be_bytes(pka.data), crypto::Bn256::from_be_bytes(pka.data + 32)};
    if(!crypto::p256::is_on_curve(q)) {
        fail(Reason::DhkeyCheckFailed);
        return;
    }
    // our key pair (made now if work() has not had the time)
    if(!key_ready && job == Job::none) {
        start_key();
    }
    finish_job();
    key_ready = false;
    auto pdu  = noxx::Array<u8, 65>::uninit();
    pdu[0]    = Op::PublicKey;
    reversed(pkb.data, pdu.data + 1, 32);
    reversed(pkb.data + 32, pdu.data + 33, 32);
    send(pdu.data, pdu.size());
    // just works: cb = f4(pkbx, pkax, nb, 0)
    random(nb.data, 16);
    auto pkbx = noxx::Array<u8, 32>::uninit();
    auto pkax = noxx::Array<u8, 32>::uninit();
    __builtin_memcpy(pkbx.data, pkb.data, 32);
    __builtin_memcpy(pkax.data, pka.data, 32);
    const auto cb      = sec::f4(pkbx.data, pkax.data, nb, 0);
    auto       confirm = noxx::Array<u8, 17>::uninit();
    confirm[0]         = Op::PairingConfirm;
    reversed(cb.data, confirm.data + 1, 16);
    send(confirm.data, confirm.size());
    mul.start(q, priv);
    job     = Job::dhkey;
    job_t0  = now_ms();
    job_ms  = 0;
    job_max = 0;
    step    = Step::random;
}

auto on_random(const u8* const d, const usize len) -> void {
    if(len != 16) {
        fail(Reason::InvalidParams);
        return;
    }
    na       = block_from_pdu(d);
    auto pdu = noxx::Array<u8, 17>::uninit();
    pdu[0]   = Op::PairingRandom;
    reversed(nb.data, pdu.data + 1, 16);
    send(pdu.data, pdu.size());
    step = Step::check;
}

auto on_check(const u8* const d, const usize len) -> void {
    if(len != 16) {
        fail(Reason::InvalidParams);
        return;
    }
    if(job == Job::dhkey) {
        log<"{} smp: dhkey not ready at the check\n">(now_ms());
        finish_job();
    }
    if(dhkey_bad) {
        fail(Reason::DhkeyCheckFailed);
        return;
    }
    auto mac_key = Block();
    sec::f5(dhkey.data, na, nb, a1.data, a2.data, mac_key, ltk);
    const auto zero = Block();
    const auto ea   = sec::f6(mac_key, na, nb, zero, iocap_a.data, a1.data, a2.data);
    const auto got  = block_from_pdu(d);
    if(__builtin_memcmp(ea.data, got.data, 16) != 0) {
        fail(Reason::DhkeyCheckFailed);
        return;
    }
    const auto eb  = sec::f6(mac_key, nb, na, zero, iocap_b.data, a2.data, a1.data);
    auto       pdu = noxx::Array<u8, 17>::uninit();
    pdu[0]         = Op::DhkeyCheck;
    reversed(eb.data, pdu.data + 1, 16);
    send(pdu.data, pdu.size());
    __builtin_memcpy(bond.ltk, ltk.data, 16);
    step = Step::encrypt;
}

auto finish() -> void {
    step = Step::idle;
    log<"{} smp: bonded, identity {}\n">(now_ms(), received == 3 ? 1 : 0);
    if(iocap_a[0] & Auth::Bonding && config.on_bond != nullptr) {
        config.on_bond(bond);
    }
}

auto on_identity(const u8 op, const u8* const d, const usize len) -> void {
    if(op == Op::IdentityInfo && len == 16) {
        reversed(d, bond.irk, 16);
        received |= 1;
    } else if(op == Op::IdentityAddress && len == 7) {
        bond.addr_type = d[0];
        __builtin_memcpy(bond.addr, d + 1, 6);
        received |= 2;
    } else {
        fail(Reason::InvalidParams);
        return;
    }
    if(received == 3) {
        finish();
    }
}
} // namespace

auto reset() -> void {
    end_pairing();
}

auto work() -> bool {
    if(job == Job::none && !key_ready) {
        start_key();
    }
    if(job != Job::none) {
        slice();
    }
    return busy();
}

auto busy() -> bool {
    return job != Job::none || !key_ready;
}

auto handle(const u8* const data, const usize len) -> void {
    if(len == 0) {
        return;
    }
    const auto op = data[0];
    const auto d  = data + 1;
    const auto n  = len - 1;
    log<"{} smp: op {02x} len {}\n">(now_ms(), op, len);
    if(op == Op::PairingFailed) {
        end_pairing();
        return;
    }
    if(op == Op::PairingRequest) {
        on_request(d, n);
        return;
    }
    switch(step) {
    case Step::public_key:
        if(op == Op::PublicKey) {
            on_public_key(d, n);
            return;
        }
        break;
    case Step::random:
        if(op == Op::PairingRandom) {
            on_random(d, n);
            return;
        }
        break;
    case Step::check:
        if(op == Op::DhkeyCheck) {
            on_check(d, n);
            return;
        }
        break;
    case Step::keys:
        if(op == Op::IdentityInfo || op == Op::IdentityAddress) {
            on_identity(op, d, n);
            return;
        }
        break;
    default:
        break;
    }
    if(step == Step::idle) {
        fail(Reason::NotSupported);
    } else {
        fail(Reason::Unspecified);
    }
}

auto pairing_ltk(u8 (&out)[16]) -> bool {
    if(step != Step::encrypt) {
        return false;
    }
    __builtin_memcpy(out, ltk.data, 16);
    return true;
}

auto security_request() -> bool {
    const auto pdu = noxx::to_array<u8>({Op::SecurityRequest, Auth::Bonding | Auth::Sc});
    return l2cap_send(cid, pdu.data, pdu.size());
}

auto encrypted() -> bool {
    if(step != Step::encrypt) {
        return false;
    }
    // we distribute no keys; the central's identity follows
    if(key_dist & key_id) {
        step = Step::keys;
    } else {
        finish();
    }
    return true;
}
} // namespace ble::smp
