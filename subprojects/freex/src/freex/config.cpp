#include "config.hpp"
#include "proto.hpp"

namespace freex {
auto Config::use_default() -> void {
    blob_default_keymap(keymap);
    blob_default_settings(settings);
    size   = u16(blob_build(keymap, &settings, active));
    source = ConfigSource::Default;
}

auto Config::init(const u32 sector_a, const u32 sector_b) -> void {
    store.init(sector_a, sector_b);
    source       = ConfigSource::Default;
    size         = 0;
    const auto n = store.load(active.data, [](const noxx::Span<const u8> data) { return blob_parse(data, nullptr, nullptr, nullptr, nullptr); });
    if(n != 0 && blob_parse({active.data, n}, &keymap, steps.data, &settings, nullptr)) {
        size   = u16(n);
        source = ConfigSource::Stored;
    } else {
        use_default();
    }
}

auto Config::cmd_read(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    if(payload.buf.size != 4) {
        return Status::BadParameter;
    }
    const auto offset = noxx::load_le<u16>(payload.read(2));
    const auto length = noxx::load_le<u16>(payload.read(2));
    if(offset > size || out.buf.size < 2 || length > out.buf.size - 2) {
        return Status::BadParameter;
    }
    const auto n = usize(size - offset < length ? size - offset : length);
    out.append_obj<u16>(size);
    out.append_span({active.data + offset, n});
    return Status::Ok;
}

auto Config::cmd_write(noxx::SpanReader& payload) -> u8 {
    const auto p = payload.read(2);
    if(p == nullptr) {
        return Status::BadParameter;
    }
    const auto offset = noxx::load_le<u16>(p);
    if(offset > staging.size() || payload.buf.size > staging.size() - offset) {
        return Status::BadParameter;
    }
    noxx::memcpy(staging.data + offset, payload.buf.data, payload.buf.size);
    return Status::Ok;
}

auto Config::cmd_commit(noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    if(payload.buf.size != 2) {
        return Status::BadParameter;
    }
    const auto n      = noxx::load_le<u16>(payload.read(2));
    auto       result = BlobResult{BlobError::Length, 0};
    if(n > staging.size() || !blob_parse({staging.data, n}, nullptr, nullptr, nullptr, &result)) {
        out.append_obj<u8>(result.error);
        out.append_obj<u16>(result.offset);
        return Status::BadConfig;
    }
    if(!store.save({staging.data, n})) {
        return Status::StorageError;
    }
    platform::config_changing();
    noxx::memcpy(active.data, staging.data, n);
    size   = n;
    source = ConfigSource::Stored;
    blob_parse({active.data, n}, &keymap, steps.data, &settings, nullptr);
    out.append_obj<u32>(store.sequence);
    return Status::Ok;
}

auto Config::cmd_reset(noxx::SpanReader& payload) -> u8 {
    if(payload.buf.size != 0) {
        return Status::BadParameter;
    }
    const auto erased = store.erase();
    // whatever is left in the store is not loaded until the next boot: use the default now anyway
    platform::config_changing();
    use_default();
    return erased ? Status::Ok : Status::StorageError;
}

auto Config::command(const u8 cmd, noxx::SpanReader& payload, noxx::SpanWriter& out) -> u8 {
    switch(cmd) {
    case Command::ConfigRead:
        return cmd_read(payload, out);
    case Command::ConfigWrite:
        return cmd_write(payload);
    case Command::ConfigCommit:
        return cmd_commit(payload, out);
    case Command::ConfigReset:
        return cmd_reset(payload);
    default:
        return Status::UnknownCommand;
    }
}
} // namespace freex
