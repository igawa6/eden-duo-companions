// SPDX-FileCopyrightText: Copyright 2026 blocker-3
// SPDX-License-Identifier: GPL-3.0-or-later
#include "fli_rt.h"

#include <chrono>
#include <cstdio>
#include <string>

namespace FliRt {
namespace {
std::int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::uint64_t Hash(const std::vector<std::uint8_t>& v) {
    std::uint64_t h = 1469598103934665603ull;
    for (std::size_t i = 0; i < v.size(); i += 61)
        h = (h ^ v[i]) * 1099511628211ull;
    return h;
}
} // namespace

void Readback::Configure(const EdenDsmodHostTextureApi* api) {
    if (!api || api->version != EDEN_DSMOD_TEXTURE_EXT_VERSION || api->struct_size < sizeof(*api) || api->abi_hash != EDEN_DSMOD_TEXTURE_EXT_HASH ||
        !api->request || !api->poll || !api->cancel)
        return;
    api_ = *api;
    configured_ = true;
}

std::uint32_t Readback::Key() const {
    std::lock_guard<std::mutex> lk(mu_);
    return key_;
}

bool Readback::Serve(void* receiver, EdenDsmodImageSink sink) {
    std::lock_guard<std::mutex> lk(mu_);
    if (shown_.size() != std::size_t{kSide} * kSide * 4)
        return false;
    // The render target holds the terrain layers (grass, raised grass, water as bright masks); the HUD material turns them into
    // its muted palette. A linear fit of the HUD's pixels over the render target's (grass, water, ocean) is within ~2 levels;
    // colours outside that range (sand, rock) are only toned down.
    std::vector<std::uint8_t> px(shown_.size());
    for (std::size_t i = 0; i + 3 < px.size(); i += 4) {
        const float r = shown_[i], g = shown_[i + 1], b = shown_[i + 2];
        const float lr = 0.199f * r + 0.211f * g - 0.108f * b + 42.3f, lg = 0.134f * r + 0.323f * g - 0.306f * b + 82.5f,
                    lb = -0.085f * r + 0.086f * g + 0.659f * b + 40.0f;
        const float gray = 0.3f * r + 0.59f * g + 0.11f * b;
        float t = (r - 70.0f) / 80.0f;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        const float er = r * 0.7f + gray * 0.3f + 10.0f, eg = g * 0.7f + gray * 0.3f + 10.0f, eb = b * 0.7f + gray * 0.3f + 10.0f;
        const float o[3] = {lr + (er - lr) * t, lg + (eg - lg) * t, lb + (eb - lb) * t};
        for (int k = 0; k < 3; ++k)
            px[i + k] = static_cast<std::uint8_t>(o[k] < 0 ? 0 : (o[k] > 255 ? 255 : o[k] + 0.5f));
        px[i + 3] = 255;
    }
    sink(receiver, kSide, kSide, px.data(), px.size());
    return true;
}

void Readback::Step(const EdenDsmodHostApi& host, bool want, const char* log_dir) {
    auto log = [&](const std::string& m) {
        if (host.log)
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, ("[fli] rt " + m).c_str());
    };
    if (!configured_) {
        state = 3;
        return;
    }
    const std::int64_t now = NowMs();
    constexpr std::size_t kBytes = std::size_t{kSide} * kSide * 4;
    EdenDsmodTextureInfo info{};
    info.struct_size = sizeof(info);
    if (ticket_) {
        if (buf_.size() != kBytes)
            buf_.assign(kBytes, 0);
        const int st = api_.poll(api_.userdata, ticket_, buf_.data(), buf_.size(), &info);
        if (st == EDEN_DSMOD_TEXTURE_PENDING)
            return;
        ticket_ = 0;
        if (st == EDEN_DSMOD_TEXTURE_READY && info.size == kBytes && info.width == kSide && info.height == kSide) {
            const std::uint64_t h = Hash(buf_);
            // texels that are not black: a never-drawn texture reads as all zero
            bool any = false;
            for (std::size_t i = 0; i < kBytes && !any; i += 1021)
                any = buf_[i] || buf_[i + 1] || buf_[i + 2];
            if (any && h != hash_) {
                hash_ = h;
                {
                    std::lock_guard<std::mutex> lk(mu_);
                    shown_ = buf_;
                    ++key_;
                }
                log("picture " + std::to_string(key_) + " (" + std::to_string(info.candidates) + " candidates, address 0x" +
                    ([&] { char b[24]; std::snprintf(b, sizeof b, "%llX", static_cast<unsigned long long>(info.gpu_address)); return std::string(b); })() + ")");
                if (log_dir && *log_dir && !dumped_) {
                    dumped_ = true;
                    if (FILE* f = std::fopen((std::string(log_dir) + "/fli-rt.rgba").c_str(), "wb")) {
                        std::fwrite(buf_.data(), 1, buf_.size(), f);
                        std::fclose(f);
                    }
                }
            }
            if (state != 2) {
                state = 2;
                log("ok");
            }
            next_ms_ = now + 6000;
        } else {
            if (st == EDEN_DSMOD_TEXTURE_UNSUPPORTED)
                state = 3;
            else if (st == EDEN_DSMOD_TEXTURE_NOT_FOUND || st == EDEN_DSMOD_TEXTURE_MISMATCH)
                state = state == 2 ? 2 : 4;
            if (logged_ < 6 && st != EDEN_DSMOD_TEXTURE_RATE_LIMITED && st != EDEN_DSMOD_TEXTURE_BUSY) {
                ++logged_;
                log("readback status " + std::to_string(st) + " (" + std::to_string(info.width) + "x" + std::to_string(info.height) + ", " +
                    std::to_string(info.candidates) + " candidates)");
            }
            next_ms_ = now + 1500;
        }
    }
    if (!want || ticket_ || now < next_ms_)
        return;
    next_ms_ = now + 1500;
    EdenDsmodTextureRequest rq{sizeof(rq), EDEN_DSMOD_TEXTURE_RGBA8, 0, kSide, kSide, EDEN_DSMOD_TEXTURE_REQUIRE_RENDER_TARGET, 0};
    int32_t st = 0;
    ticket_ = api_.request(api_.userdata, &rq, &st);
    if (!ticket_ && st == EDEN_DSMOD_TEXTURE_UNSUPPORTED)
        state = 3;
    else if (state == 0)
        state = 1;
}

} // namespace FliRt
