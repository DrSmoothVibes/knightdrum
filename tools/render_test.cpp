// Offline check: renders every voice of every engine through the playback model to WAV.
#include "../Source/DrumModel.h"
#include <cstdio>
#include <string>
using namespace kd;

static void writeWav(const std::string& path, const std::vector<float>& s, int sr) {
    FILE* f = fopen(path.c_str(), "wb"); if (!f) return;
    int n = (int)s.size(); int bytes = n * 2;
    auto w32 = [&](int v) { fwrite(&v, 4, 1, f); }; auto w16 = [&](short v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); w32(36 + bytes); fwrite("WAVEfmt ", 1, 8, f); w32(16); w16(1); w16(1); w32(sr); w32(sr * 2); w16(2); w16(16);
    fwrite("data", 1, 4, f); w32(bytes);
    for (float v : s) { int q = (int)std::lround(std::max(-1.f, std::min(1.f, v)) * 32767); w16((short)q); }
    fclose(f);
}

int main(int argc, char** argv) {
    const char* out = argc > 1 ? argv[1] : ".";
    const int sr = 48000, os = 4; const double osr = sr * os;
    const char* vn[kNumVoices] = {"bass","snare","sidestick","hihat","tomhi","tommid","tomlo","ride","crash","cabasa","tamb","congahi","congalo","cowbell","claps","click"};
    for (int e = 0; e < 3; ++e) {
        std::vector<float> all;
        for (int v = 0; v < kNumVoices; ++v) {
            Rom r = RomBuilder::build(e, v);
            for (int closed = 0; closed < (v == HIHAT ? 2 : 1); ++closed) {
                VoicePlayer p; float dm = closed ? (float)std::exp(-1.0 / (0.07 * osr)) : 1.0f;
                double tune = (e == E1980 && v == TOMMID) ? 0.0 : 0.0;
                p.trigger(&r, osr, tune, 0.9f, dm);
                Biquad d1, d2; d1.set(0, 20000, 0.54, osr); d2.set(0, 20000, 1.3, osr);
                std::vector<float> o;
                for (int i = 0; i < (int)(2.6 * sr); ++i) {
                    float acc = 0; for (int k = 0; k < os; ++k) { double y = d2.p(d1.p(p.tick())); if (k == 0) acc = (float)y; }
                    o.push_back(acc);
                }
                // trim trailing silence
                int last = (int)o.size() - 1; while (last > 0 && std::fabs(o[last]) < 1e-4) --last; o.resize(last + 1);
                std::string nm = std::string(out) + "/" + std::to_string(1980 + 2 * e) + "_" + vn[v] + (v == HIHAT ? (closed ? "_closed" : "_open") : "") + ".wav";
                writeWav(nm, o, sr);
                all.insert(all.end(), o.begin(), o.end()); all.insert(all.end(), sr / 5, 0.0f);
            }
        }
        writeWav(std::string(out) + "/" + std::to_string(1980 + 2 * e) + "_ALL.wav", all, sr);
    }
    printf("done\n");
}
