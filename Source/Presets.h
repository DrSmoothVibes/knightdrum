#pragma once
namespace kd {

constexpr int kPresetSteps = 64;   // 2 bars of 1/32 steps
constexpr int kPresetsPerYear = 100;  // 00 = INIT, 01..99

struct PresetData {
    const char* name;
    const char* genre;
    int bpm;
    int swing;     // 0..5 = A..F (STRAIGHT -> SHUFFLE)
    int quant;     // 0..6 = 1/8 1/8T 1/16 1/16T 1/32 1/32T HI
    float tune[6]; // semitones: snare, tom hi, tom mid, tom lo, conga hi, conga lo
    float hhDecay; // 0..1
    float volume;  // 0..1
    float level[16];
    float pan[16];
    const char* pattern;  // 16 voices x 64 steps
};

extern const PresetData kPresets[3][100];
}  // namespace kd
