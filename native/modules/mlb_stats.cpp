// SPDX-FileCopyrightText: Copyright 2026 Fab
// SPDX-License-Identifier: GPL-3.0-or-later
#include "mlb_stats.h"

#include <algorithm>
#include <cstdio>

#if defined(__linux__)
#include <unistd.h>
#endif

#ifndef MLB_VERSION
#define MLB_VERSION "dev"
#endif

namespace MlbStats {
namespace {

constexpr double Interval = 30;
enum Where { Field, Battle, Loading, Title, Other, WhereCount };

Where Place(const MlbGame::State& game) {
    if (game.title || game.title_level)
        return Title;
    if (game.loading || game.battle_loading)
        return Loading;
    if (game.battle)
        return Battle;
    return game.field.map.empty() ? Other : Field;
}

// the whole emulator's resident memory in MB (0 where it cannot be read)
long ResidentMb() {
#if defined(__linux__)
    long pages[2]{};
    if (FILE* f = std::fopen("/proc/self/statm", "r")) {
        if (std::fscanf(f, "%ld %ld", &pages[0], &pages[1]) != 2)
            pages[1] = 0;
        std::fclose(f);
    }
    return pages[1] * sysconf(_SC_PAGESIZE) / (1024 * 1024);
#else
    return 0;
#endif
}

void AtomicMax(std::atomic<std::uint64_t>& v, std::uint64_t x) {
    for (std::uint64_t old = v.load(); x > old && !v.compare_exchange_weak(old, x);) {
    }
}

} // namespace

void Log::Image(double micros, bool chart) {
    const auto us = static_cast<std::uint64_t>(micros);
    ++(chart ? charts : images);
    (chart ? chart_us : image_us) += us;
    AtomicMax(chart ? chart_max_us : image_max_us, us);
}

void Log::Sample(const EdenDsmodHostApi& host, const MlbGame::State& state, const std::string& level_name, const Times& t, bool ocean,
                 std::int64_t hook) {
    const auto now = std::chrono::steady_clock::now();
    if (!started) {
        started = true, since = now;
        if (host.log) {
            const std::string line = std::string{"MLB DSMod stats: module "} + MLB_VERSION + ", a line every 30 s";
            host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line.c_str());
        }
    }
    const double sample = t.game + t.title + t.field;
    ++samples;
    total += sample, total_max = std::max(total_max, sample);
    game += t.game, probes += t.probes, map += t.map, title += t.title, field += t.field;
    ++where[Place(state)];
    ocean_samples += ocean;
    if (hook_start == -2)
        hook_start = hook;
    hook_now = hook;
    level = level_name;
    // nothing is published before the runtime's first half second of counts (and nothing before runtime 21)
    if (const double fps = host.get_f64 ? host.get_f64(host.userdata, "@perf.fps", -1) : -1; fps >= 0) {
        fps_min = perf_samples ? std::min(fps_min, fps) : fps;
        ++perf_samples;
        fps_sum += fps;
        speed_sum += host.get_f64(host.userdata, "@perf.speed_pct", 0);
        const double frame = host.get_f64(host.userdata, "@perf.frametime_ms", 0);
        frame_sum += frame, frame_max = std::max(frame_max, frame);
    }
    if (const double seconds = std::chrono::duration<double>(now - since).count(); seconds >= Interval) {
        Write(host, seconds);
        since = now;
    }
}

void Log::Write(const EdenDsmodHostApi& host, double seconds) {
    if (host.log && samples) {
        const double n = static_cast<double>(samples);
        char perf[160] = "fps n/a";
        if (perf_samples) {
            const double p = static_cast<double>(perf_samples);
            std::snprintf(perf, sizeof perf, "fps %.1f (min %.1f) speed %.0f%% frame %.1f ms (max %.1f)", fps_sum / p, fps_min,
                          speed_sum / p, frame_sum / p, frame_max);
        }
        const std::uint64_t pictures = images.exchange(0), picture_us = image_us.exchange(0), picture_max = image_max_us.exchange(0);
        const std::uint64_t chart_n = charts.exchange(0), chart_ms = chart_us.exchange(0), chart_max = chart_max_us.exchange(0);
        // the hook: off (no mailbox: the load plan was not applied), or its updates a second (0: the drift system idle)
        char hook[32] = "off";
        if (hook_now >= 0 && hook_start >= 0)
            std::snprintf(hook, sizeof hook, "%.0f/s", static_cast<double>(hook_now - hook_start) / seconds);
        const auto share = [&](Where w) { return static_cast<int>(100.0 * static_cast<double>(where[w]) / n + 0.5); };
        const std::int64_t battery = host.get_i64 ? host.get_i64(host.userdata, "@device.battery_pct", -1) : -1;
        const bool charging = host.get_i64 && host.get_i64(host.userdata, "@device.charging", 0) == 1;
        char line[768];
        std::snprintf(line, sizeof line,
                      "MLB DSMod stats %.0f s: %s | module %.0f us a sample (max %.0f): game %.0f (probes %.0f, map %.0f), title %.0f, "
                      "field %.0f | pictures %llu, %.0f ms (max %.0f) | chart %llu, %.0f ms (max %.0f) | field %d%% (ocean %d%%) "
                      "battle %d%% loading %d%% title %d%% other %d%%, level %s | hook %s | battery %lld%%%s | rss %ld MB",
                      seconds, perf, total / n, total_max, game / n, probes / n, map / n, title / n, field / n,
                      static_cast<unsigned long long>(pictures), static_cast<double>(picture_us) / 1000,
                      static_cast<double>(picture_max) / 1000, static_cast<unsigned long long>(chart_n), static_cast<double>(chart_ms) / 1000,
                      static_cast<double>(chart_max) / 1000, share(Field), static_cast<int>(100.0 * static_cast<double>(ocean_samples) / n + 0.5),
                      share(Battle), share(Loading), share(Title), share(Other), level.empty() ? "-" : level.c_str(), hook,
                      static_cast<long long>(battery), charging ? " charging" : "", ResidentMb());
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, line);
    }
    samples = perf_samples = ocean_samples = 0;
    hook_start = hook_now;
    total = total_max = game = probes = map = title = field = 0;
    fps_sum = fps_min = speed_sum = frame_sum = frame_max = 0;
    std::fill(std::begin(where), std::end(where), 0);
}

} // namespace MlbStats
