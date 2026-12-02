// KnightDrum — pattern memory model, following the LinnDrum workflow:
//  * events are stored on the error-correct grid they were recorded with (or raw, for HI)
//  * timing (A-F swing) is applied on playback: AFTER changes the whole pattern, BEFORE tags new entries only
//  * 192 PPQ ticks; default pattern = two 4/4 bars
#pragma once
#include <vector>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <array>
#include "Presets.h"
#include "DrumModel.h"

namespace kd {

constexpr int kPPQ = 192;
constexpr int kBarTicks = kPPQ * 4;
constexpr int kMaxEvents = 2048;            // per pattern ("memory full" beyond this)
constexpr int kMaxLengthTicks = kBarTicks * 16;
// error correct: 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T, HI
static const int kQuantTicks[7] = { 96, 64, 48, 32, 24, 16, 1 };
static const float kSwingPct[6] = { 50.0f, 54.0f, 58.0f, 62.0f, 66.0f, 71.0f };

struct Event {
    int32_t tick;      // straight grid position (or raw for HI)
    uint8_t voice;
    uint8_t level;     // 0 soft, 1 medium, 2 loud
    uint8_t flags;     // 1 = open hihat, 2 = second cymbal (1984)
    uint8_t unit;      // error-correct index it was recorded with
    int8_t swing;      // -1 = follow the pattern (AFTER), 0..5 = fixed by BEFORE
};

struct Pattern {
    int lengthTicks = kBarTicks * 2;
    int quant = 2;
    int swing = 0;
    bool edited = false;
    std::vector<Event> events;

    bool empty() const { return events.empty(); }
    static bool swingUnit (int unit) { return unit == 0 || unit == 2; }

    // playback position of an event, including timing (swing) on off-beat 8ths/16ths
    int playTick (const Event& e) const {
        if (! swingUnit (e.unit)) return e.tick;
        const int u = kQuantTicks[e.unit];
        if (((e.tick / u) & 1) == 0) return e.tick;
        const int s = e.swing >= 0 ? e.swing : swing;
        return e.tick + (int) std::lround (u * (kSwingPct[s] - 50.0f) / 50.0f);
    }

    // error correct a raw hit to the nearest (swung) grid position; returns straight grid tick
    int quantise (double rawTick, int unit, int swingSetting) const {
        if (unit == 6) return ((int) std::lround (rawTick)) % lengthTicks;
        const int u = kQuantTicks[unit];
        const double off = swingUnit (unit) ? u * (kSwingPct[swingSetting] - 50.0) / 50.0 : 0.0;
        long k0 = (long) std::floor (rawTick / u) - 1;
        double best = 1e18; long bestK = k0;
        for (long k = k0; k <= k0 + 3; ++k) {
            double pos = k * (double) u + ((k & 1) ? off : 0.0);
            double d = std::fabs (pos - rawTick);
            if (d < best) { best = d; bestK = k; }
        }
        long t = bestK * u;
        t %= lengthTicks; if (t < 0) t += lengthTicks;
        return (int) t;
    }

    bool addEvent (const Event& e) {   // replaces an identical hit (same voice/tick)
        for (auto& x : events)
            if (x.voice == e.voice && x.tick == e.tick) { x = e; edited = true; return true; }
        if ((int) events.size() >= kMaxEvents) return false;
        events.push_back (e); edited = true; return true;
    }

    void eraseVoice (int v) {
        events.erase (std::remove_if (events.begin(), events.end(), [v] (const Event& e) { return e.voice == v; }), events.end());
        edited = true;
    }
    // erase hits of a voice whose playback time falls in [t0, t1) (pattern-local, may wrap)
    void eraseVoiceRange (int v, int t0, int t1) {
        auto in = [&] (int t) { return t0 <= t1 ? (t >= t0 && t < t1) : (t >= t0 || t < t1); };
        size_t before = events.size();
        events.erase (std::remove_if (events.begin(), events.end(), [&] (const Event& e) { return e.voice == v && in (playTick (e)); }), events.end());
        if (events.size() != before) edited = true;
    }
    void setLength (int ticks) {
        lengthTicks = std::clamp (ticks, kPPQ / 2, kMaxLengthTicks);
        events.erase (std::remove_if (events.begin(), events.end(), [this] (const Event& e) { return e.tick >= lengthTicks; }), events.end());
        edited = true;
    }
    // LinnDrum COPY: source data is appended after the existing data of the destination
    bool append (const Pattern& src) {
        if (lengthTicks + src.lengthTicks > kMaxLengthTicks) return false;
        if (events.size() + src.events.size() > (size_t) kMaxEvents) return false;
        const int off = empty() && ! edited ? 0 : lengthTicks;
        if (off == 0) { *this = src; edited = true; return true; }
        for (auto e : src.events) { e.tick += off; if (e.swing < 0) e.swing = (int8_t) src.swing; events.push_back (e); }
        lengthTicks += src.lengthTicks; edited = true; return true;
    }
    void clear() { events.clear(); lengthTicks = kBarTicks * 2; edited = true; }
};

// factory preset lengths: in every year, presets 01-99 are a shuffled mix of 16 / 32 / 64 / 128 steps (1/16 each),
// a quarter of each, never more than two of the same length in a row. 00 INIT stays 32 steps.
inline int presetSteps (int year, int index)
{
    static const auto table = [] {
        std::array<std::array<int, 100>, 3> t {};
        for (int y = 0; y < 3; ++y)
        {
            std::vector<int> v;
            for (int i = 0; i < 99; ++i) v.push_back (i < 25 ? 128 : i < 50 ? 64 : i < 75 ? 32 : 16);
            uint32_t s = 2654435761u * (uint32_t) (y + 7);
            for (int i = 98; i > 0; --i) { s = s * 1664525u + 1013904223u; std::swap (v[(size_t) i], v[(size_t) ((s >> 8) % (uint32_t) (i + 1))]); }
            for (int pass = 0; pass < 20; ++pass)                    // break up runs of three
                for (int i = 2; i < 99; ++i)
                    if (v[(size_t) i] == v[(size_t) i - 1] && v[(size_t) i] == v[(size_t) i - 2])
                        for (int j = 0; j < 99; ++j)
                        {
                            const int k = (i + 7 + j * 5) % 99;
                            if (v[(size_t) k] != v[(size_t) i]) { std::swap (v[(size_t) i], v[(size_t) k]); break; }
                        }
            t[(size_t) y][0] = y == 0 ? 16 : y == 1 ? 32 : 64;      // 00 INIT: 16 steps (1980), 32 (1982), 64 (1984)
            for (int i = 0; i < 99; ++i) t[(size_t) y][(size_t) i + 1] = v[(size_t) i];
        }
        // 1982 P01 (NEON BOULEVARD) is the hand-programmed 64-step showcase: swap a 64 into slot 1, keeping the mix
        auto& r = t[1];
        auto runs = [&] { for (int i = 3; i < 100; ++i) if (r[(size_t) i] == r[(size_t) i - 1] && r[(size_t) i] == r[(size_t) i - 2]) return true; return false; };
        if (r[1] != 64)
            for (int j = 2; j < 100; ++j)
                if (r[(size_t) j] == 64)
                {
                    std::swap (r[1], r[(size_t) j]);
                    if (! runs()) break;
                    std::swap (r[1], r[(size_t) j]);
                }
        return t;
    }();
    return table[(size_t) std::clamp (year, 0, 2)][(size_t) std::clamp (index, 0, 99)];
}

// factory preset (16 voices x 64 1/32-steps = 2 bars) -> pattern of 'steps' 1/16 steps.
// Longer patterns repeat the groove and answer it with fills at the phrase ends.
inline Pattern patternFromPreset (const PresetData& p, int steps = 32) {
    Pattern base;
    base.lengthTicks = kBarTicks * 2;
    base.quant = p.quant;
    base.swing = p.swing;
    base.events.reserve (256);
    for (int v = 0; v < 16; ++v)
        for (int s = 0; s < kPresetSteps; ++s) {
            char c = p.pattern[v * kPresetSteps + s];
            if (c == '.') continue;
            Event e {};
            e.tick = s * 24;
            e.voice = (uint8_t) v;
            e.level = (uint8_t) (c == 'a' || c == 'p' ? 0 : c == 'b' ? 1 : 2);
            e.flags = (uint8_t) ((c == 'o' || c == 'p') ? 1 : c == 'd' ? 2 : 0);
            e.unit = (uint8_t) ((s & 1) ? 4 : 2);
            e.swing = -1;
            base.events.push_back (e);
        }
    if (base.events.empty()) { base.lengthTicks = steps * (kPPQ / 4); return base; }   // empty (INIT): just the length
    if (steps == 32) return base;
    Pattern pt = base;
    const int len = steps * (kPPQ / 4);
    pt.lengthTicks = len;
    pt.events.clear();
    pt.events.reserve ((size_t) kMaxEvents);
    for (int off = 0; off < len; off += base.lengthTicks)
        for (auto e : base.events) if (e.tick + off < len) { e.tick += off; pt.events.push_back (e); }
    // fills: replace the drums in the last steps of a phrase
    auto fill = [&] (int endTick, int nSteps, bool toms) {
        const int st = kPPQ / 4, t0 = endTick - nSteps * st;
        pt.events.erase (std::remove_if (pt.events.begin(), pt.events.end(), [&] (const Event& e) {
            return e.tick >= t0 && e.tick < endTick && (e.voice == SNARE || e.voice == HIHAT || (e.voice >= TOMHI && e.voice <= TOMLO) || e.voice == CLAPS); }), pt.events.end());
        for (int k = 0; k < nSteps; ++k) {
            Event e {}; e.tick = t0 + k * st; e.unit = 2; e.swing = -1;
            if (toms) { static const uint8_t tv[4] = { TOMHI, TOMHI, TOMMID, TOMLO }; e.voice = tv[(k * 4) / nSteps]; e.level = 2; }
            else      { e.voice = SNARE; e.level = (uint8_t) (k == nSteps - 1 ? 2 : 1); }
            pt.events.push_back (e);
        }
    };
    if (steps == 64) fill (len, 4, true);
    if (steps == 128) { fill (len / 2, 2, false); fill (len, 4, true); }
    pt.edited = false;
    return pt;
}


// 1982 P01 "NEON BOULEVARD": hand-programmed 4-bar LinnDrum pop groove (64 steps of 1/16) -
// syncopated kick, snare + claps layered on 2 and 4, 16th cabasa, congas talking back, open-hat lift,
// tambourine answers, and a classic Linn tom run into the top of the loop.
inline Pattern signature1982()
{
    Pattern pt;
    pt.lengthTicks = 4 * kBarTicks;
    pt.quant = 2;
    pt.swing = 1;
    pt.events.reserve ((size_t) kMaxEvents);
    auto hit = [&] (int bar, int step, int voice, int level, int flags = 0) {
        Event e {}; e.tick = (bar * 16 + step - 1) * (kPPQ / 4); e.voice = (uint8_t) voice; e.level = (uint8_t) level;
        e.flags = (uint8_t) flags; e.unit = 2; e.swing = -1; pt.events.push_back (e); };
    for (int bar = 0; bar < 4; ++bar)
    {
        const bool last = bar == 3;
        // kick
        for (int s : { 1, 7, 9 }) hit (bar, s, BASS, 2);
        if (bar == 1 || bar == 2) hit (bar, 11, BASS, 1);
        if (bar == 1) hit (bar, 16, BASS, 1);
        if (! last) hit (bar, 14, BASS, 1);
        // snare + claps on 2 and 4, ghost notes
        hit (bar, 5, SNARE, 2); hit (bar, 5, CLAPS, 2);
        if (! last) { hit (bar, 13, SNARE, 2); hit (bar, 13, CLAPS, 2); }
        if (bar == 1 || bar == 3) hit (bar, 10, SNARE, 0);
        if (bar == 2) hit (bar, 16, SNARE, 0);
        // hats: 8ths with a 16th push, open hat lift at the end of bar 3
        for (int s = 1; s <= 15; s += 2) if (! (last && s >= 13)) hit (bar, s, HIHAT, s == 1 || s == 9 ? 2 : 1, (bar == 2 && s == 15) ? 1 : 0);
        if (bar == 0 || bar == 2) hit (bar, 16, HIHAT, 0);
        // cabasa 16ths, offbeats leaning
        for (int s = 1; s <= 16; ++s) if (! (last && s >= 13)) hit (bar, s, CABASA, (s % 2 == 0) ? 1 : 0);
        // congas answering the snare
        if (! last) { hit (bar, 4, CONGAHI, 1); hit (bar, 12, CONGAHI, 2); hit (bar, 7, CONGALO, 1); hit (bar, 15, CONGALO, 2); }
        else { hit (bar, 4, CONGAHI, 1); hit (bar, 7, CONGALO, 1); }
        // tambourine on the backbeat in bars 2 and 4
        if (bar == 1) { hit (bar, 5, TAMB, 1); hit (bar, 13, TAMB, 1); }
        if (last) hit (bar, 5, TAMB, 1);
    }
    hit (0, 1, CRASH, 2);                                   // crash at the top
    // bar 4 fill: snare pickups then a Linn tom run
    hit (3, 11, SNARE, 1); hit (3, 12, SNARE, 1);
    hit (3, 13, TOMHI, 2); hit (3, 14, TOMHI, 1); hit (3, 15, TOMMID, 2); hit (3, 16, TOMLO, 2);
    hit (3, 13, BASS, 2); hit (3, 16, BASS, 1);
    std::sort (pt.events.begin(), pt.events.end(), [] (const Event& a, const Event& b) { return a.tick < b.tick; });
    pt.edited = false;
    return pt;
}

inline Pattern factoryPattern (int year, int index)
{
    if (year == 1 && index == 1) return signature1982();
    return patternFromPreset (kPresets[year][index], presetSteps (year, index));
}

struct Song {
    std::vector<int> steps;     // pattern numbers
    bool stopAtEnd = false;
};

}  // namespace kd
