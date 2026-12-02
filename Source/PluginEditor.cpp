#include "PluginEditor.h"
#include <map>
#include <cstring>
#include "PanelLayout.h"
#include "PresetBrowser.h"
#include "LedCentres.h"
#include "KnobGeom.h"
#include "SeqLayout.h"
namespace SQ = kd::seqlayout;

using namespace kd;
namespace L = kd::layout;

static constexpr int kBaseW = 1280, kBaseH = 720;
static const char* kVoiceNames[kNumVoices] = { "BASS", "SNARE", "SIDESTICK", "HIHAT", "TOM HI", "TOM MID", "TOM LO", "RIDE", "CRASH",
                                               "CABASA", "TAMB", "CONGA HI", "CONGA LO", "COWBELL", "CLAPS", "CLICK" };
static const char* kSwingName[6] = { "A", "B", "C", "D", "E", "F" };

void KnightDrumLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool over, bool dragging)
{
    // pull tab: three engraved grip lines (3x the standard size)
    const float s = (float) juce::jmin (w, h);
    for (int i = 0; i < 3; ++i)
    {
        const float o = s * (0.30f + 0.22f * i);
        // carved into the wood: dark groove + lighter wood highlight beside it
        g.setColour (juce::Colour (70, 36, 14).withAlpha (over || dragging ? 1.0f : 0.9f));
        g.drawLine (o, s, s, o, 2.4f);
        g.setColour (juce::Colour (214, 150, 92).withAlpha (over || dragging ? 0.95f : 0.75f));
        g.drawLine (o + 1.6f, s + 0.4f, s + 0.4f, o + 1.6f, 1.4f);
    }
}

KnightDrumEditor::KnightDrumEditor (KnightDrumProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    monoFace = juce::Typeface::createSystemTypefaceFor (BinaryData::ShareTechMono_ttf, BinaryData::ShareTechMono_ttfSize);
    bgFull = juce::ImageCache::getFromMemory (BinaryData::background_jpg, BinaryData::background_jpgSize);
    capPan = juce::ImageCache::getFromMemory (BinaryData::cap_pan_png, BinaryData::cap_pan_pngSize);
    capLevel = juce::ImageCache::getFromMemory (BinaryData::cap_level_png, BinaryData::cap_level_pngSize);
    ledOn = juce::ImageCache::getFromMemory (BinaryData::led_on_png, BinaryData::led_on_pngSize);
    knobStrip = juce::ImageCache::getFromMemory (BinaryData::knob_master_png, BinaryData::knob_master_pngSize);
    seqFull = juce::ImageCache::getFromMemory (BinaryData::seq_panel_jpg, BinaryData::seq_panel_jpgSize);
    nativeLit["song"]    = juce::ImageCache::getFromMemory (BinaryData::led_song_png, BinaryData::led_song_pngSize);
    nativeLit["pattern"] = juce::ImageCache::getFromMemory (BinaryData::led_pattern_png, BinaryData::led_pattern_pngSize);
    nativeLit["bpm"]     = juce::ImageCache::getFromMemory (BinaryData::led_bpm_png, BinaryData::led_bpm_pngSize);
    nativeLit["perc"]    = juce::ImageCache::getFromMemory (BinaryData::led_perc_png, BinaryData::led_perc_pngSize);
    nativeLit["play"]    = juce::ImageCache::getFromMemory (BinaryData::led_play_png, BinaryData::led_play_pngSize);
    {
        const char* nm = "abcdefg";
        for (int k = 0; k < 2; ++k)
            for (int i = 0; i < 7; ++i)
            {
                int sz = 0;
                const juce::String res = "seg" + juce::String (k) + juce::String::charToString (nm[i]) + "_png";
                if (auto* data = BinaryData::getNamedResource (res.toRawUTF8(), sz))
                    segMask[k][i] = juce::ImageFileFormat::loadFrom (data, (size_t) sz);
            }
    }

    const float sc = juce::jlimit (0.6f, 2.0f, proc.uiScale);   // read before the constrainer can resize us
    setLookAndFeel (&lnf);
    setResizable (true, true);
   #ifndef KD_MAX_SCALE
    #define KD_MAX_SCALE 2
   #endif
    setResizeLimits (kBaseW * 6 / 10, kBaseH * 6 / 10, kBaseW * KD_MAX_SCALE, kBaseH * 3 * KD_MAX_SCALE / 2);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) L::W / (double) L::H);
    setSize ((int) std::round (kBaseW * sc), (int) std::round (kBaseW * sc * L::H / (float) L::W));
    startTimerHz (30);
}

void KnightDrumEditor::buildLitLeds()
{
    if (! bgFull.isValid()) return;
    juce::Image::BitmapData src (bgFull, juce::Image::BitmapData::readOnly);
    for (const auto& l : L::leds)
    {
        const int half = juce::roundToInt (l.d * 0.95f);
        const int x0 = l.cx - half, y0 = l.cy - half, n = half * 2;
        juce::Image img (juce::Image::ARGB, n, n, true);
        juce::Image::BitmapData dst (img, juce::Image::BitmapData::writeOnly);
        double sx = 0, sy = 0, sw = 0;
        for (int yy = 0; yy < n; ++yy)
            for (int xx = 0; xx < n; ++xx)
            {
                const int px = x0 + xx, py = y0 + yy;
                if (px < 0 || py < 0 || px >= bgFull.getWidth() || py >= bgFull.getHeight()) continue;
                const auto c = src.getPixelColour (px, py);
                const float r = c.getRed(), gg = c.getGreen(), b = c.getBlue();
                const float redness = r - juce::jmax (gg, b);
                const float dist = std::hypot (xx - half + 0.5f, yy - half + 0.5f) / (float) half;
                const float inside = juce::jlimit (0.0f, 1.0f, (1.0f - dist) * 4.0f);
                float a = juce::jlimit (0.0f, 1.0f, (redness - 6.0f) / 16.0f);
                const float neutralBright = juce::jlimit (0.0f, 1.0f, (juce::jmin (r, gg, b) - 105.0f) / 50.0f) * (dist < 0.55f ? 1.0f : 0.0f);
                a = juce::jmax (a, neutralBright) * inside;
                if (a <= 0.002f) continue;
                // switched on: the dark red dome turns bright red, the highlight stays white-hot
                const float R = juce::jmin (255.0f, 95.0f + r * 2.5f);
                const float G = juce::jmin (255.0f, 14.0f + gg * 0.85f + juce::jmax (0.0f, r - 105.0f) * 0.75f);
                const float B = juce::jmin (255.0f, 18.0f + b * 0.85f + juce::jmax (0.0f, r - 125.0f) * 0.55f);
                const float mixW = neutralBright;
                const juce::Colour lit ((juce::uint8) (R * (1 - mixW) + 255 * mixW), (juce::uint8) (G * (1 - mixW) + 245 * mixW),
                                        (juce::uint8) (B * (1 - mixW) + 235 * mixW), a);
                dst.setPixelColour (xx, yy, lit);
                const float wgt = juce::jlimit (0.0f, 1.0f, (redness - 6.0f) / 16.0f) * inside;
                sx += px * wgt; sy += py * wgt; sw += wgt;
            }
        LitLed lt;
        lt.img = img; lt.x = (float) x0; lt.y = (float) y0;
        lt.cx = sw > 0 ? (float) (sx / sw) : (float) l.cx;
        lt.cy = sw > 0 ? (float) (sy / sw) : (float) l.cy;
        lt.r = std::sqrt ((float) sw / juce::MathConstants<float>::pi);
        litLeds[l.id] = lt;
    }
}

KnightDrumEditor::~KnightDrumEditor() { setLookAndFeel (nullptr); }

void KnightDrumEditor::resized()
{
    proc.uiScale = (float) getWidth() / (float) kBaseW;
    juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<KnightDrumEditor> (this)] {   // after JUCE places it
        if (sp == nullptr) return;
        for (auto* c : sp->getChildren())                            // pull tab 3x the default 16 px
            if (dynamic_cast<juce::ResizableCornerComponent*> (c) != nullptr)
                c->setBounds (sp->getWidth() - 48, sp->getHeight() - 48, 48, 48);
    });
    // size % readout: only while the user is pulling the tab (never on open, host resizes or the sequencer drawer)
    if (! programmaticResize && juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        for (auto* c : getChildren())
            if (auto* rc = dynamic_cast<juce::ResizableCornerComponent*> (c); rc != nullptr && rc->isMouseButtonDown())
                resizeTime = juce::Time::getMillisecondCounter();
    firstResize = false;
    if (browser) browser->setBounds (getLocalBounds());
}

// ------------------------------------------------------------------ painting
void KnightDrumEditor::paint (juce::Graphics& g)
{
    // cache the 4K panel at the screen's PHYSICAL resolution (Retina = 2x), stepping down in halves for sharp text
    const float phys = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int pw = juce::roundToInt (getWidth() * phys), ph = juce::roundToInt (panelHeightPx() * phys);
    if ((bgScaledW != pw || bgScaled.getHeight() != ph) && bgFull.isValid())
    {
        juce::Image src = bgFull;
        while (src.getWidth() > pw * 2)
        {
            juce::Image half (juce::Image::RGB, src.getWidth() / 2, src.getHeight() / 2, false);
            juce::Graphics hg (half);
            hg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            hg.drawImage (src, half.getBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
            src = half;
        }
        bgScaled = juce::Image (juce::Image::RGB, pw, ph, false);
        juce::Graphics sg (bgScaled);
        sg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        sg.drawImage (src, bgScaled.getBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
        bgScaledW = pw;
    }
    g.drawImage (bgScaled, juce::Rectangle<float> (0, 0, (float) getWidth(), panelHeightPx()));
    if (seqOpen && seqFull.isValid())
    {
        const int sh = juce::roundToInt (getWidth() * (float) SQ::H / (float) L::W * phys);
        if (seqScaled.getWidth() != pw || seqScaled.getHeight() != sh)
        {
            seqScaled = juce::Image (juce::Image::RGB, pw, juce::jmax (1, sh), false);
            juce::Graphics sg (seqScaled);
            sg.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
            sg.drawImage (seqFull, seqScaled.getBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
        }
        g.drawImage (seqScaled, juce::Rectangle<float> (0, panelHeightPx(), (float) getWidth(), getWidth() * (float) SQ::H / (float) L::W));
    }

    g.saveState();
    g.addTransform (juce::AffineTransform::translation ((float) -L::OX, (float) -L::OY).scaled (scale()));
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    for (int i = 0; i < 9; ++i) drawKnob (g, i);
    drawFaders (g);
    drawLeds (g);
    drawPressed (g);
    {
        // STEP #/% MEM and PATTERN# displays, as on the original
        const auto now = juce::Time::getMillisecondCounter();
        const bool blinkOff = now < blinkUntil && ((now / 120) & 1);
        int s0 = -1, s1 = -1, p0, p1, stepNum = 0;
        const bool song = proc.songMode();
        int pat = proc.currentIsUser() ? -2 : proc.currentPresetIndex();
        if (song)
        {
            const int st = proc.playing.load() && proc.playingStep.load() >= 0 ? proc.playingStep.load() + 1 : proc.songCursor();
            s0 = (st / 10) % 10; s1 = st % 10;
            pat = proc.playing.load() && proc.playingPattern.load() >= 0 ? proc.playingPattern.load()
                                                                          : proc.songStepPattern (juce::jmax (0, proc.songCursor() - 1));
            if (proc.songCursor() == 0 && ! proc.playing.load()) pat = -1;
        }
        else if (proc.stepRec.load()) { const int st = proc.stepRecStep(); if (st > 99) { s0 = -1; s1 = st / 100; } else { s0 = st / 10; s1 = st % 10; } }
        else if (latch == "record") { const int m = proc.memoryFreePercent(); s0 = m / 10; s1 = m % 10; }
        else
        {   // stopped: how many steps the sequence has; running: the step it is on (1-based). Past 99 the
            // hundreds digit goes on the top display and the last two digits on the bottom one (128 = 1 / 28)
            const int bt = proc.beatTick.load();
            stepNum = proc.playing.load() && bt >= 0 ? (bt / (kd::kPPQ / 4)) % proc.seqTotalSteps() + 1 : proc.seqTotalSteps();
            if (stepNum > 99) { s0 = -1; s1 = stepNum / 100; } else { s0 = stepNum / 10; s1 = stepNum % 10; }
        }
        if (pat == -2) { p0 = 11; p1 = 10; }                  // user preset: "U-"
        else if (pat < 0) { p0 = 10; p1 = 10; }
        else { p0 = pat / 10; p1 = pat % 10; }
        if (stepNum > 99) { p0 = (stepNum / 10) % 10; p1 = stepNum % 10; }
        if (firstDigit > 0) { p0 = firstDigit; p1 = -1; }     // two-digit entry in progress
        if (now < tempoShowUntil)
        {   // BPM/TRIGGER: tempo across both displays (hundreds on STEP)
            const int bpm = (int) std::round (paramValue ("sync") > 0.5f ? proc.displayTempo.load() : paramValue ("tempo"));
            s0 = -1; s1 = bpm >= 100 ? bpm / 100 : -1; p0 = (bpm / 10) % 10; p1 = bpm % 10;
        }
        drawSevenSeg (g, L::seg_step, s0, s1);
        drawSevenSeg (g, L::seg_pattern, p0, p1, blinkOff);
    }
    drawScreen (g);
    drawSeqArrow (g);
    if (seqOpen) drawSequencer (g);
    g.restoreState();
    drawResizeReadout (g);
}

void KnightDrumEditor::drawKnob (juce::Graphics& g, int i)
{
    const auto& k = L::knobs[i];
    auto* prm = proc.apvts.getParameter (k.id);
    float norm = prm->getValue();
    if (juce::String (k.id) == "tempo" && paramValue ("sync") > 0.5f)
        norm = prm->convertTo0to1 (juce::jlimit (30.0f, 250.0f, proc.displayTempo.load()));
    const float angDeg = -150.0f + 300.0f * norm;
    const float ang = juce::degreesToRadians (angDeg);
    // the whole knob turns: ridges, face and wear rotate, lighting stays fixed (master knob scaled to this knob)
    if (knobStrip.isValid())
        for (const auto& kg : L::knobGeom)
            if (juce::String (kg.id) == k.id)
            {
                const int fr = ((int) std::lround (std::fmod (angDeg + 360.0f, 360.0f) / 360.0f * L::knobFrames)) % L::knobFrames;
                const int ms = L::knobMasterSize;
                const auto sub = knobStrip.getClippedImage ({ 0, fr * ms, ms, ms });
                const float sc = kg.R / L::knobMasterR;
                g.drawImageTransformed (sub, juce::AffineTransform::translation (-L::knobMasterCx, -L::knobMasterCy).scaled (sc).translated (kg.cx, kg.cy));
            }
    const float dx = k.cx + std::sin (ang) * k.dotDist, dy = k.cy - std::cos (ang) * k.dotDist;
    // soft shadow + white dot (perfect circle, same size on every knob)
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (dx - k.dotR + 1.5f, dy - k.dotR + 2.0f, k.dotR * 2, k.dotR * 2);
    juce::ColourGradient gr (juce::Colour (246, 246, 240), dx - k.dotR * 0.4f, dy - k.dotR * 0.5f,
                             juce::Colour (205, 205, 198), dx + k.dotR * 0.6f, dy + k.dotR * 0.7f, true);
    g.setGradientFill (gr);
    g.fillEllipse (dx - k.dotR, dy - k.dotR, k.dotR * 2, k.dotR * 2);
}

void KnightDrumEditor::drawFaders (juce::Graphics& g)
{
    for (int v = 0; v < kNumVoices; ++v)
    {
        {   // pan: LEFT at the top, RIGHT at the bottom
            const auto& f = L::panFaders[v];
            float pan = paramValue (KnightDrumProcessor::panID (v));
            const int end = f.y1 + f.capH, travel = end - (capPan.getHeight() - 14) - f.y0;
            float y = f.y0 - 7 + travel * (pan + 1.0f) * 0.5f;
            g.drawImage (capPan, juce::Rectangle<float> ((float) f.x + (f.w - capPan.getWidth()) * 0.5f, y, (float) capPan.getWidth(), (float) capPan.getHeight()));
        }
        {   // level: up = louder
            const auto& f = L::levelFaders[v];
            float lvl = paramValue (KnightDrumProcessor::lvlID (v));
            const int end = f.y1 + f.capH, travel = end - (capLevel.getHeight() - 14) - f.y0;
            float y = f.y0 - 7 + travel * (1.0f - lvl);
            g.drawImage (capLevel, juce::Rectangle<float> ((float) f.x + (f.w - capLevel.getWidth()) * 0.5f, y, (float) capLevel.getWidth(), (float) capLevel.getHeight()));
        }
    }
}

void KnightDrumEditor::drawLeds (juce::Graphics& g)
{
    const int year = proc.currentYear();
    const int swing = latch == "before" ? proc.recordSwing.load() : (int) paramValue ("swing");
    const int quant = (int) paramValue ("quant");
    const int bt = proc.beatTick.load();
    const auto now = juce::Time::getMillisecondCounter();
    for (const auto& l : L::leds)
    {
        juce::String id (l.id);
        bool on = false;
        if (id == "pattern") on = ! proc.songMode();
        else if (id == "song") on = proc.songMode();
        else if (id == "bpm") on = bt >= 0 ? (bt % kd::kPPQ) < 40 : false;            // tempo indicator
        else if (id == "perc") on = proc.percMode.load();
        else if (id == "play") on = proc.recording.load() || proc.lengthMode.load() ? (bt >= 0 && (bt % kd::kBarTicks) < 90) || ((now / 400) & 1)   // blinks on the downbeat
                                                                                    : proc.playing.load();
        else if (id.startsWith ("swing")) on = id.getTrailingIntValue() == swing;
        else if (id.startsWith ("quant")) on = id.getTrailingIntValue() == quant;
        else if (id == "midi") on = paramValue ("midi") > 0.5f;
        else if (id == "sync") on = paramValue ("sync") > 0.5f;
        else if (id == "y1980") on = year == 0;
        else if (id == "y1982") on = year == 1;
        else if (id == "y1984") on = year == 2;
        if (! on) continue;
        // lit lens exactly as in the approved UI (photo LED, same size as before) ...
        // drawn exactly as in the approved 4K render: no extra glow, native pixel size
        int cx = l.cx, cy = l.cy;
        for (const auto& lc : L::ledCentres) if (id == lc.id) { cx = lc.x; cy = lc.y; }
        auto ni = nativeLit.find (id);
        if (ni != nativeLit.end())
        {
            const float ns = id == "song" ? 0.8f : (id == "bpm" || id == "perc") ? 0.75f : 1.0f;                  // SONG bulb 25% smaller, matching the panel
            const float w = ni->second.getWidth() * ns, h = ni->second.getHeight() * ns;
            g.drawImage (ni->second, juce::Rectangle<float> (cx - w * 0.5f, cy - h * 0.5f, w, h));
            continue;
        }
        // same size as this LED's unlit bulb (measured on the panel; the lit bulb image measures 42.6 px)
        const float bulb = id.startsWith ("swing") || id.startsWith ("quant") ? 33.5f
                         : (id == "store" || id == "load") ? 35.7f : 35.4f;
        const float sc = bulb / 42.6f;                 // lit lens fills the bulb exactly, like MIDI / 1982
        const float w = ledOn.getWidth() * sc, h = ledOn.getHeight() * sc;
        g.drawImage (ledOn, juce::Rectangle<float> (cx - w * 0.5f, cy - h * 0.5f, w, h));
    }
}

static const juce::uint8 kSegMap[12] = { 0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F, 0x40, 0x3E };

void KnightDrumEditor::drawSevenSeg (juce::Graphics& g, const int* r, int d0, int d1, bool blinkOff)
{
    // bars cut from the photo's own lit 99 (real pixels), so every number looks like the original display
    static const char* kMap[12] = { "abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg", "acdefg", "abc", "abcdefg", "abcdfg", "g", "bcdef" };
    const auto& ref = segMask[0][0];
    if (! ref.isValid()) return;
    const int x0 = r[0], y0 = r[1] + (r[3] - ref.getHeight()) / 2;
    const int digits[2] = { d0, d1 };
    for (int k = 0; k < 2; ++k)
    {
        const int code = digits[k];
        const char* lit = (code >= 0 && code < 12 && ! blinkOff) ? kMap[code] : "";
        for (int i = 0; i < 7; ++i)
        {
            const bool on = std::strchr (lit, 'a' + i) != nullptr;
            g.setOpacity (on ? 1.0f : 0.10f);              // unlit bars faintly visible, as on the photo
            g.drawImageAt (segMask[k][i], x0, y0);
        }
    }
    g.setOpacity (1.0f);
}

void KnightDrumEditor::glowText (juce::Graphics& g, const juce::String& t, float x, float baseline, float size, juce::Justification j, float maxW)
{
    juce::Font f (juce::FontOptions (monoFace).withHeight (size));
    g.setFont (f);
    auto area = juce::Rectangle<float> (x, baseline - size * 0.82f, maxW, size);
    g.setColour (juce::Colour (255, 20, 40).withAlpha (0.16f));
    for (auto o : { juce::Point<float> (-2, 0), juce::Point<float> (2, 0), juce::Point<float> (0, -2), juce::Point<float> (0, 2) })
        g.drawText (t, area + o, j, false);
    g.setColour (juce::Colour (244, 30, 46));
    g.drawText (t, area, j, false);
}

void KnightDrumEditor::drawScreen (juce::Graphics& g)
{
    const float x = (float) L::screen[0], y = (float) L::screen[1], w = (float) L::screen[2];
    const float u = 3840.0f / 1672.0f * 1.15f;
    const float small = 11.5f * u, big = 19.0f * u, mx = 8.0f * u;
    const int year = proc.currentYear(), idx = proc.currentPresetIndex();
    const bool user = proc.currentIsUser();
    const juce::String num = user ? "U" + juce::String (proc.currentUserSlot()).paddedLeft ('0', 2) : "P" + juce::String (idx).paddedLeft ('0', 2);
    juce::String state = proc.lengthMode.load() ? "LENGTH" : proc.recording.load() ? "REC " : proc.playing.load() ? "PLAY" : "STOP";
    juce::String l1;
    if (proc.songMode())
    {
        const int st = proc.playing.load() && proc.playingStep.load() >= 0 ? proc.playingStep.load() + 1 : proc.songCursor();
        l1 = "SONG " + juce::String (proc.currentSong()) + "  " + state + "  STEP " + juce::String (st).paddedLeft ('0', 2) + "/" + juce::String (proc.songLength()).paddedLeft ('0', 2)
           + (proc.songStopsAtEnd() ? "  END" : "") + "  " + juce::String (1980 + 2 * year);
    }
    else l1 = "PTN " + state + "  " + juce::String (1980 + 2 * year) + "  " + num + (! user && proc.patternEdited (year, idx) ? " EDITED" : "");
    glowText (g, l1, x + mx, y + 14 * u, small, juce::Justification::left, w);
    juce::String l2 = num + " " + proc.currentName();
    if (proc.songMode())
    {   // song mode: name the pattern at the current step
        const int pp = proc.playing.load() && proc.playingPattern.load() >= 0 ? proc.playingPattern.load() : proc.songStepPattern (juce::jmax (0, proc.songCursor() - 1));
        l2 = (pp >= 0 && proc.songCursor() + (proc.playing.load() ? 1 : 0) > 0) ? "P" + juce::String (pp).paddedLeft ('0', 2) + " " + kd::kPresets[year][pp].name : juce::String ("-- EMPTY SONG --");
    }
    glowText (g, l2, x + mx + 15 * u, y + 36.5f * u, big, juce::Justification::left, w - 40 * u);
    const float ay = y + 30 * u, ah = 6.5f * u, aw = 7 * u;
    juce::Path la, ra;
    la.addTriangle (x + mx, ay, x + mx + aw, ay - ah, x + mx + aw, ay + ah);
    ra.addTriangle (x + w - mx, ay, x + w - mx - aw, ay - ah, x + w - mx - aw, ay + ah);
    g.setColour (juce::Colour (244, 30, 46)); g.fillPath (la); g.fillPath (ra);
    leftArrowHit = juce::Rectangle<float> (x, ay - ah * 2.2f, mx + aw * 2.2f, ah * 4.4f);
    rightArrowHit = juce::Rectangle<float> (x + w - mx - aw * 2.2f, ay - ah * 2.2f, mx + aw * 2.2f, ah * 4.4f);
    nameHit = juce::Rectangle<float> (leftArrowHit.getRight(), ay - ah * 2.2f, rightArrowHit.getX() - leftArrowHit.getRight(), ah * 4.4f);
    const bool msg = msgText.isNotEmpty() && juce::Time::getMillisecondCounter() - msgTime < 2000;
    const juce::String hint = hintText();
    const float bpm = paramValue ("sync") > 0.5f ? proc.displayTempo.load() : paramValue ("tempo");
    if (msg) glowText (g, msgText, x + mx, y + 54 * u, small, juce::Justification::left, w - 2 * mx);
    else if (hint.isNotEmpty()) glowText (g, hint, x + mx, y + 54 * u, small, juce::Justification::left, w - 2 * mx);
    else
    {
        const juce::String genre = proc.currentGenre();
        glowText (g, genre.isEmpty() ? juce::String ("INIT") : genre, x + mx, y + 54 * u, small, juce::Justification::left, w * 0.5f);
        glowText (g, juce::String ("SHUF ") + kSwingName[(int) paramValue ("swing")], x + mx + 70 * u, y + 54 * u, small, juce::Justification::left, w * 0.4f);
        glowText (g, juce::String (proc.seqTotalSteps()) + " STEPS", x + mx + 122 * u, y + 54 * u, small, juce::Justification::left, w * 0.4f);
        glowText (g, juce::String (bpm, 0) + " BPM", x + w * 0.5f, y + 54 * u, small, juce::Justification::right, w * 0.5f - mx);
    }
}

juce::String KnightDrumEditor::hintText() const
{
    static const char* q[7] = { "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T", "HI" };
    const juce::String dig = firstDigit > 0 ? juce::String (firstDigit) + "_" : juce::String ("__");
    if (proc.lengthMode.load()) return "LENGTH: PRESS PLAY/STOP WHERE THE LOOP ENDS";
    if (latch == "erase") return proc.recording.load() ? "ERASE: HOLD A DRUM AS IT PLAYS" : "ERASE: DRUM, PTN NO. " + dig + ", PLAY/STOP = THIS PATTERN, LOAD = ALL";
    if (proc.recording.load())
    {
        const int rs = proc.recordSwing.load();
        return juce::String ("REC  ") + q[(int) paramValue ("quant")] + "  TIMING " + kSwingName[rs >= 0 ? rs : (int) paramValue ("swing")] + "  PLAY/STOP ENDS";
    }
    if (proc.stepRec.load()) return "STEP REC " + juce::String (proc.stepRecStep()).paddedLeft ('0', 2) + "/" + juce::String (proc.stepRecSteps())
                                    + ": PAD = HIT+NEXT  EXT SYNC = REST  PLAY/STOP = DONE";
    if (latch == "record") return "RECORD: PLAY/STOP = REC   LENGTH = LOOP LENGTH   EXT SYNC = STEP REC";
    if (latch == "copy") return "COPY TO PATTERN: TYPE " + dig;
    if (latch == "errcorr") return "ERROR CORRECT: PRESS KEY 1-7";
    if (latch == "before") return "BEFORE: NEW NOTES TIMING - KEYS 2-7 = A-F";
    if (latch == "after") return "AFTER: WHOLE PATTERN TIMING - KEYS 2-7 = A-F";
    if (latch == "songnum") return "SONG#: TYPE SONG NUMBER " + dig;
    if (latch == "enter") return "ENTER STEP " + juce::String (proc.songCursor() + 1).paddedLeft ('0', 2) + ": TYPE PATTERN " + dig + "  END = FINISH";
    if (latch == "insert") return "INSERT: TYPE PATTERN " + dig + " OR PLAY/STOP = PLAY HERE";
    if (firstDigit > 0) return "PATTERN " + dig;
    return {};
}

void KnightDrumEditor::drawPressed (juce::Graphics& g)
{
    // the selected sequencer sound stays pushed in (only that pad); multi-key commands stay pushed in until done
    const bool selPad = seqOpen && seqPadId.isNotEmpty() && (! seqPadId.startsWith ("padTop") || seqPadPerc == proc.percMode.load());
    for (const auto& b : L::buttons)
        if (pressedButton == b.id || (latch.isNotEmpty() && keyFunction (b.id) == latch) || (selPad && seqPadId == b.id))
        {
            // pushed in: the cap sinks into its well - darker face, deep shadow under the top edge, no top highlight
            auto r = juce::Rectangle<float> ((float) (b.cx - b.half), (float) (b.cy - b.half), (float) b.half * 2, (float) b.half * 2);
            auto cap = r.reduced (b.half * 0.13f);
            g.setColour (juce::Colours::black.withAlpha (0.58f));
            g.fillRoundedRectangle (cap, 6);
            juce::ColourGradient sh (juce::Colours::black.withAlpha (0.75f), cap.getX(), cap.getY(),
                                     juce::Colours::transparentBlack, cap.getX(), cap.getY() + cap.getHeight() * 0.35f, false);
            g.setGradientFill (sh); g.fillRect (cap.withHeight (cap.getHeight() * 0.35f));
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.fillRect (cap.getX() + 6, cap.getBottom() - 4, cap.getWidth() - 12, 2.0f);
        }
}

void KnightDrumEditor::drawResizeReadout (juce::Graphics& g)
{
    const auto age = juce::Time::getMillisecondCounter() - resizeTime;
    if (resizeTime == 0 || age > 3600) return;
    const float alpha = age < 3000 ? 1.0f : 1.0f - (age - 3000) / 600.0f;   // visible 3 s, then fades
    const int pct = (int) std::round (100.0f * getWidth() / (float) kBaseW);
    auto r = juce::Rectangle<float> ((float) getWidth() - 110, (float) getHeight() - 52, 84, 30);
    g.setColour (juce::Colours::black.withAlpha (0.7f * alpha)); g.fillRoundedRectangle (r, 5);
    g.setColour (juce::Colour (244, 30, 46).withAlpha (alpha));
    g.setFont (juce::Font (juce::FontOptions (monoFace).withHeight (20.0f)));
    g.drawText (juce::String (pct) + "%", r, juce::Justification::centred, false);
}

// ------------------------------------------------------------------ parameters
void KnightDrumEditor::setParam (const juce::String& id, float plain)
{
    if (auto* prm = proc.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}
void KnightDrumEditor::beginGesture (const juce::String& id) { if (auto* p = proc.apvts.getParameter (id)) p->beginChangeGesture(); gestureID = id; }
void KnightDrumEditor::endGesture (const juce::String& id) { if (auto* p = proc.apvts.getParameter (id)) p->endChangeGesture(); gestureID = {}; }

void KnightDrumEditor::showMessage (const juce::String& id)
{
    msgTime = juce::Time::getMillisecondCounter();
    if (id.startsWith ("hint:")) { msgText = id.fromFirstOccurrenceOf ("hint:", false, false); return; }
    if (id.startsWith ("erase:")) { msgText = "ERASED " + id.fromFirstOccurrenceOf ("erase:", false, false); return; }
    const float v = paramValue (id);
    static const juce::StringArray tuneIds { "tuneSnare", "tuneTomHi", "tuneTomMid", "tuneTomLo", "tuneCongaHi", "tuneCongaLo" };
    static const char* tuneNames[6] = { "SNARE", "TOM HI", "TOM MID", "TOM LO", "CONGA HI", "CONGA LO" };
    int ti = tuneIds.indexOf (id);
    if (ti >= 0) msgText = juce::String (tuneNames[ti]) + " TUNE  " + (v >= 0.05f ? "+" : v <= -0.05f ? "-" : " ") + juce::String (std::abs (v), 1) + " ST";
    else if (id == "hhDecay") msgText = "HIHAT DECAY  " + juce::String ((int) std::round (v * 100)) + "%";
    else if (id == "tempo") msgText = "TEMPO  " + juce::String (v, 1) + " BPM";
    else if (id == "volume") msgText = "VOLUME  " + juce::String ((int) std::round (v * 100)) + "%";
    else if (id.startsWith ("lvl")) msgText = juce::String (kVoiceNames[id.getTrailingIntValue()]) + " LEVEL  " + juce::String ((int) std::round (v * 100)) + "%";
    else if (id.startsWith ("pan"))
    {
        int pv = (int) std::round (v * 100);
        msgText = juce::String (kVoiceNames[id.getTrailingIntValue()]) + " PAN  " + (pv == 0 ? juce::String ("CENTRE") : (pv < 0 ? "L" : "R") + juce::String (std::abs (pv)));
    }
    msgTime = juce::Time::getMillisecondCounter();
}

void KnightDrumEditor::stepPreset (int delta)
{
    const int year = proc.currentYear();
    int idx = proc.currentPresetIndex() + delta;
    if (idx > 99) idx = 1;           // wrap within the year (01..99; INIT is reached from the browser or by going back from 01)
    if (idx < 0) idx = 99;
    proc.loadPreset (year, idx);
}

// ------------------------------------------------------------------ mouse
void KnightDrumEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = toPanel (e.position);
    dragStart = e.position;
    drag = Drag::None;
#if KD_DEBUG_CLICKS
    { juce::File ("/tmp/kd_click.log").appendText (juce::String (e.position.x) + "," + juce::String (e.position.y) + " -> " + juce::String (p.x) + "," + juce::String (p.y) + "  L " + leftArrowHit.toString() + "  R " + rightArrowHit.toString() + "\n"); }
#endif
    if (seqMouseDown (p)) return;
    // screen
    if (leftArrowHit.contains (p)) { if (proc.songMode()) proc.songMoveCursor (-1); else stepPreset (-1); repaint(); return; }
    if (rightArrowHit.contains (p)) { if (proc.songMode()) proc.songMoveCursor (+1); else stepPreset (+1); repaint(); return; }
    if (nameHit.contains (p))
    {
        openBrowser (0, false);
        return;
    }
    // knobs
    for (int i = 0; i < 9; ++i)
    {
        const auto& k = L::knobs[i];
        if (p.getDistanceFrom ({ k.cx, k.cy }) <= k.r * 1.15f)
        {
            drag = Drag::Knob; dragIndex = i;
            dragStartValue = proc.apvts.getParameter (k.id)->getValue();
            beginGesture (k.id); showMessage (k.id); repaint();
            return;
        }
    }
    // faders
    for (int v = 0; v < kNumVoices; ++v)
    {
        const auto& fp = L::panFaders[v];
        if (p.x >= fp.x - 6 && p.x <= fp.x + fp.w + 6 && p.y >= fp.y0 - 10 && p.y <= fp.y1 + fp.capH + 10)
        { drag = Drag::Pan; dragIndex = v; dragStartValue = paramValue (KnightDrumProcessor::panID (v)); beginGesture (KnightDrumProcessor::panID (v)); showMessage (gestureID); repaint(); return; }
        const auto& fl = L::levelFaders[v];
        if (p.x >= fl.x - 6 && p.x <= fl.x + fl.w + 6 && p.y >= fl.y0 - 10 && p.y <= fl.y1 + fl.capH + 10)
        { drag = Drag::Level; dragIndex = v; dragStartValue = paramValue (KnightDrumProcessor::lvlID (v)); beginGesture (KnightDrumProcessor::lvlID (v)); showMessage (gestureID); repaint(); return; }
    }
    // LEDs that select timing / quantize
    for (const auto& l : L::leds)
    {
        juce::String id (l.id);
        if ((id.startsWith ("swing") || id.startsWith ("quant")) && p.getDistanceFrom ({ (float) l.cx, (float) l.cy }) < l.d * 1.4f)
        {
            setParam (id.startsWith ("swing") ? "swing" : "quant", (float) id.getTrailingIntValue());
            repaint(); return;
        }
    }
    // buttons
    for (const auto& b : L::buttons)
        if (std::abs (p.x - b.cx) <= b.half && std::abs (p.y - b.cy) <= b.half)
        {
            const juce::String id (b.id);
            pressedButton = id;
            if (id == "midi") { midiDragArmed = true; midiDragged = false; repaint(); return; }   // click = on/off, drag = export
            if (id.startsWith ("pad")) handlePad (id, true);
            else handleButton (id);
            repaint();
            return;
        }
}

juce::String KnightDrumEditor::keyFunction (const juce::String& id) const
{
    const bool song = proc.songMode();
    if (id == "songnum") return song ? "songnum" : "errcorr";
    if (id == "end")     return song ? "end" : "before";
    if (id == "delete")  return song ? "delete" : "after";
    if (id == "insert")  return song ? "insert" : "copy";
    if (id == "left")    return song ? "left" : "length";
    if (id == "right")   return song ? "right" : "erase";
    if (id == "enter")   return song ? "enter" : "record";
    return id;
}

void KnightDrumEditor::setLatch (const juce::String& key)
{
    latch = (latch == key) ? juce::String() : key;
    firstDigit = -1;
    proc.eraseLatched = latch == "erase";
}

void KnightDrumEditor::openBrowser (int tab, bool save)
{
    browser = std::make_unique<PresetBrowser> (proc, monoFace, [this] { closeBrowser(); }, (PresetBrowser::Tab) tab, save);
    addAndMakeVisible (*browser);
    browser->setBounds (getLocalBounds());
}

void KnightDrumEditor::handleDigit (int d)
{
    const bool wantsSwing = latch == "before" || latch == "after";
    if (latch == "errcorr") { proc.setErrorCorrect (d - 1); setLatch ({}); return; }
    if (wantsSwing)
    {
        if (d < 2) return;                                   // timing letters sit above keys 2-7
        if (latch == "before") proc.setTimingBefore (d - 2); else proc.setTimingAfter (d - 2);
        setLatch ({}); return;
    }
    if (firstDigit < 0) { firstDigit = d; digitTime = juce::Time::getMillisecondCounter(); return; }
    const int number = firstDigit * 10 + d;
    firstDigit = -1;
    if (latch == "copy") { proc.copyTo (number); setLatch ({}); return; }
    if (latch == "erase") { if (! proc.recording.load()) { proc.erasePattern (number); setLatch ({}); } return; }
    if (latch == "songnum") { proc.selectSong (number); setLatch ({}); return; }
    if (latch == "enter") { if (! proc.songEnterStep (number)) proc.beep(); return; }   // stays latched: type the whole song
    if (latch == "insert") { proc.songInsertStep (number); setLatch ({}); return; }
    if (! proc.songMode()) proc.loadPreset (proc.currentYear(), number);                // select pattern (two digits, like the original)
}

void KnightDrumEditor::handlePad (const juce::String& id, bool down)
{
    const bool perc = proc.percMode.load();
    int voice = -1, level = 2; bool open = false;
    if (id.startsWith ("padTop"))
    {
        const int i = id.getTrailingIntValue();
        if (perc) { static const int v[8] = { CABASA, CABASA, TAMB, TAMB, CONGAHI, CONGALO, COWBELL, CLAPS }; static const int lv[8] = { 0, 2, 0, 2, 2, 2, 2, 2 }; voice = v[i]; level = lv[i]; }
        else      { static const int v[8] = { HIHAT, HIHAT, HIHAT, TOMHI, TOMMID, TOMLO, RIDE, RIDE };   static const int lv[8] = { 0, 2, 2, 2, 2, 2, 0, 2 }; voice = v[i]; level = lv[i]; open = i == 2; }
    }
    else
    {
        const int i = id.getTrailingIntValue();
        if (i == 7)
        {   // PERCUSSION: switches the top row. If a top pad is the selected sound, the selection follows the
            // new label on that pad, so the pad shown pushed in and the sound the sequencer programs always match.
            if (! down) return;
            proc.percMode = ! perc;
            if (seqPadId.startsWith ("padTop"))
            {
                static const int vp[8] = { CABASA, CABASA, TAMB, TAMB, CONGAHI, CONGALO, COWBELL, CLAPS };
                static const int vd[8] = { HIHAT, HIHAT, HIHAT, TOMHI, TOMMID, TOMLO, RIDE, RIDE };
                const int k = seqPadId.getTrailingIntValue();
                seqVoice = (! perc) ? vp[k] : vd[k];
                seqPadPerc = ! perc; seqPressed = -1;
            }
            repaint();
            return;
        }
        static const int v[7] = { SIDESTICK, SNARE, SNARE, SNARE, BASS, BASS, CRASH };
        static const int lv[7] = { 2, 0, 1, 2, 0, 2, 2 };            // snare 3 dynamics, bass 2
        voice = v[i]; level = lv[i];
    }
    if (! down) { if (heldPadVoice >= 0) proc.setEraseHeld (heldPadVoice, false); heldPadVoice = -1; return; }
    if (proc.stepRec.load()) { seqVoice = voice; seqPadId = id; seqPadPerc = perc; seqPressed = -1; proc.stepRecHit (voice, level, open); repaint(); return; }
    if (latch == "erase")
    {
        if (proc.recording.load()) { heldPadVoice = voice; proc.setEraseHeld (voice, true); }
        else { proc.eraseVoice (voice); setLatch ({}); showMessage ("erase:" + juce::String (kVoiceNames[voice])); }
        return;
    }
    if (voice != seqVoice) seqPressed = -1;
    seqVoice = voice;                       // the sound the step sequencer programs (pick it on the pads, like an 808)
    seqPadId = id; seqPadPerc = perc;       // shown pushed in while the sequencer is open
    // while the sequencer runs, picking a sound only selects it (it sounds when you put it on a step);
    // live recording with RECORD still plays the pads as before
    if (seqOpen && proc.playing.load() && ! proc.recording.load()) { repaint(); return; }
    proc.triggerPad (voice, level, open);
}

void KnightDrumEditor::handleButton (const juce::String& id)
{
    const juce::String fn = keyFunction (id);
    if (proc.stepRec.load() && fn == "record") { proc.stopStepRecord(); showMessage ("hint:STEP RECORD DONE"); return; }
    if (proc.stepRec.load() && id == "play") proc.stopStepRecord();          // PLAY/STOP ends step record and plays what you stepped in
    if (proc.stepRec.load() && id == "extsync") { proc.stepRecRest(); return; }
    // hold-type keys latch
    static const juce::StringArray holdKeys { "record", "erase", "copy", "errcorr", "before", "after", "songnum", "enter", "insert" };
    if (holdKeys.contains (fn)) { setLatch (fn); return; }
    if (id.startsWith ("ptn")) { handleDigit (id.getTrailingIntValue()); return; }
    // STEP RECORD, the original's trick: RECORD + EXT SYNC = the machine moves one step at a time.
    // Pad = put that sound on this step and move on; EXT SYNC = a rest (move on); PLAY/STOP or RECORD = done
    if (proc.stepRec.load())
    {
        if (id == "extsync") { proc.stepRecRest(); return; }
        if (fn == "record") { proc.stopStepRecord(); showMessage ("hint:STEP RECORD DONE"); return; }
    }
    if (id == "extsync" && latch == "record") { setLatch ({}); proc.startStepRecord(); return; }
    if (id == "sync" || id == "extsync") { setParam ("sync", paramValue ("sync") > 0.5f ? 0.0f : 1.0f); return; }
    if (id == "y1980" || id == "y1982" || id == "y1984")
    {
        setLatch ({});
        proc.loadPreset (id == "y1980" ? 0 : id == "y1982" ? 1 : 2, 1);
        for (int v = 0; v < kNumVoices; ++v) setParam (KnightDrumProcessor::lvlID (v), 0.8f);   // new year: all level faders to 80 %
        return;
    }
    if (id == "song") { setLatch ({}); proc.setSongMode (! proc.songMode()); return; }
    if (id == "play")
    {
        if (paramValue ("sync") > 0.5f && latch.isEmpty() && ! proc.playing.load())
        {   // SYNC on: the DAW's transport starts and stops the machine
            showMessage ("hint:SYNC IS ON - PRESS PLAY IN YOUR DAW, OR TURN SYNC OFF");
            return;
        }
        if (latch == "record") { setLatch ({}); proc.startRecord(); return; }
        if (latch == "insert") { setLatch ({}); proc.songPlayFromCursor(); return; }
        if (latch == "erase" && ! proc.recording.load())
        {   // ERASE + PLAY/STOP: clear the pattern you are on (works for any number, 00 included)
            setLatch ({});
            proc.eraseCurrent();
            showMessage ("hint:PATTERN CLEARED");
            return;
        }
        const bool was = proc.playing.load() || proc.recording.load() || proc.lengthMode.load();
        if (proc.recording.load() && latch == "erase") setLatch ({});
        proc.togglePlay();
        if (! was && ! proc.playing.load() && paramValue ("sync") < 0.5f) blinkUntil = juce::Time::getMillisecondCounter() + 900;   // empty pattern
        return;
    }
    if (fn == "length") { if (latch == "record") { setLatch ({}); proc.startLengthMode(); } else showMessage ("hint:LENGTH: SELECT RECORD FIRST"); return; }
    if (fn == "end") { if (latch == "enter") { proc.songEnd(); setLatch ({}); } else proc.songToggleStopAtEnd(); return; }
    if (fn == "delete") { proc.songDeleteStep(); return; }
    if (fn == "left") { proc.songMoveCursor (-1); return; }
    if (fn == "right") { proc.songMoveCursor (+1); return; }
    if (id == "store") { setLatch ({}); openBrowser (1, true); return; }                        // cassette STORE -> save a user preset
    if (id == "load") { if (latch == "erase") { setLatch ({}); proc.restoreFactory(); showMessage ("hint:FACTORY PATTERNS RESTORED"); } else openBrowser (1, false); return; }
    if (id == "tempoKey")
    {   // hold BPM/TRIGGER = show tempo on the displays; tap repeatedly = tap tempo
        tempoShowUntil = juce::Time::getMillisecondCounter() + 2000;
        const double t = juce::Time::getMillisecondCounterHiRes();
        if (! tapTimes.isEmpty() && t - tapTimes.getLast() > 2000) tapTimes.clear();
        tapTimes.add (t);
        if (tapTimes.size() > 4) tapTimes.remove (0);
        if (tapTimes.size() >= 3)
        {
            const double avg = (tapTimes.getLast() - tapTimes.getFirst()) / (tapTimes.size() - 1);
            setParam ("tempo", (float) juce::jlimit (30.0, 250.0, 60000.0 / avg));
        }
        return;
    }
}

void KnightDrumEditor::mouseDrag (const juce::MouseEvent& e)
{
    if (midiDragArmed && ! midiDragged && e.getDistanceFromDragStart() > 6)
    {   // drag the MIDI key into the DAW: drops the current pattern (or song) as a .mid file
        midiDragged = true;
        auto f = proc.writeMidiFile();
        if (f.existsAsFile())
        {
            showMessage ("hint:MIDI: DROP ON A TRACK");
            juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        }
        return;
    }
    if (drag == Drag::None) return;
    const float dy = (dragStart.y - e.position.y);
    const float fine = e.mods.isShiftDown() ? 0.2f : 1.0f;
    if (drag == Drag::Knob)
    {
        const auto& k = L::knobs[dragIndex];
        auto* prm = proc.apvts.getParameter (k.id);
        float nv = juce::jlimit (0.0f, 1.0f, dragStartValue + dy / (220.0f * scale() * 3.0f) * fine);
        prm->setValueNotifyingHost (nv);
        showMessage (k.id);
    }
    else
    {
        const bool pan = drag == Drag::Pan;
        const auto& f = pan ? L::panFaders[dragIndex] : L::levelFaders[dragIndex];
        const float travel = (float) (f.y1 + f.capH - ((pan ? capPan.getHeight() : capLevel.getHeight()) - 14) - f.y0) * scale();
        const juce::String id = pan ? KnightDrumProcessor::panID (dragIndex) : KnightDrumProcessor::lvlID (dragIndex);
        if (pan) setParam (id, juce::jlimit (-1.0f, 1.0f, dragStartValue - 2.0f * dy / travel * fine));
        else setParam (id, juce::jlimit (0.0f, 1.0f, dragStartValue + dy / travel * fine));
        showMessage (id);
    }
    repaint();
}

void KnightDrumEditor::mouseUp (const juce::MouseEvent&)
{
    if (seqPressed >= 0) { seqPressed = -1; repaint(); }
    if (midiDragArmed && ! midiDragged) setParam ("midi", paramValue ("midi") > 0.5f ? 0.0f : 1.0f);
    midiDragArmed = false;
    if (pressedButton.startsWith ("pad")) handlePad (pressedButton, false);
    if (gestureID.isNotEmpty()) endGesture (gestureID);
    drag = Drag::None;
    pressedButton = {};
    repaint();
}

void KnightDrumEditor::mouseDoubleClick (const juce::MouseEvent& e)
{
    // double-click a knob or fader: back to the preset's own setting
    const auto p = toPanel (e.position);
    const auto& pr = proc.currentPreset();
    for (int i = 0; i < 9; ++i)
    {
        const auto& k = L::knobs[i];
        if (p.getDistanceFrom ({ k.cx, k.cy }) > k.r * 1.15f) continue;
        juce::String id (k.id);
        float v = id == "tempo" ? (float) pr.bpm : id == "volume" ? pr.volume : id == "hhDecay" ? pr.hhDecay : 0.0f;
        for (int t = 0; t < 6; ++t) if (id == KnightDrumProcessor::tuneIDs[t]) v = pr.tune[t];
        setParam (id, v); showMessage (id); return;
    }
    for (int v = 0; v < kNumVoices; ++v)
    {
        if (std::abs (p.x - (L::panFaders[v].x + L::panFaders[v].w * 0.5f)) < 30 && p.y > L::panFaders[v].y0 && p.y < L::panFaders[v].y1 + L::panFaders[v].capH)
        { setParam (KnightDrumProcessor::panID (v), pr.pan[v]); return; }
        if (std::abs (p.x - (L::levelFaders[v].x + L::levelFaders[v].w * 0.5f)) < 30 && p.y > L::levelFaders[v].y0 && p.y < L::levelFaders[v].y1 + L::levelFaders[v].capH)
        { setParam (KnightDrumProcessor::lvlID (v), pr.level[v]); return; }
    }
}

void KnightDrumEditor::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto p = toPanel (e.position);
    for (int i = 0; i < 9; ++i)
    {
        const auto& k = L::knobs[i];
        if (p.getDistanceFrom ({ k.cx, k.cy }) > k.r * 1.15f) continue;
        auto* prm = proc.apvts.getParameter (k.id);
        prm->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, prm->getValue() + w.deltaY * 0.05f));
        showMessage (k.id); repaint(); return;
    }
}

void KnightDrumEditor::closeBrowser()
{
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<KnightDrumEditor> (this)] {
        if (safe != nullptr) { safe->browser.reset(); safe->repaint(); }
    });
}

void KnightDrumEditor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (firstDigit > 0 && now - digitTime > 4000) firstDigit = -1;     // abandoned two-digit entry
    // repaint whenever anything the panel shows has changed (parameters, transport, step, messages, resize readout)
    juce::int64 h = 1469598103934665603LL;
    auto mix = [&h] (juce::int64 v) { h = (h ^ v) * 1099511628211LL; };
    for (auto* prm : proc.getParameters()) mix ((juce::int64) (static_cast<juce::AudioProcessorParameter*> (prm)->getValue() * 100000.0f));
    mix (proc.playing.load()); mix (proc.recording.load()); mix (proc.lengthMode.load()); mix (proc.songMode()); mix (proc.beatTick.load() / 24);
    mix (proc.playingStep.load()); mix (proc.songCursor()); mix (proc.songLength()); mix (proc.percMode.load()); mix (proc.currentPresetIndex());
    mix (proc.currentIsUser()); mix (proc.recordSwing.load()); mix (firstDigit); mix (latch.hashCode());
    {   // while the pattern plays, the sequencer page follows it (a page button holds that page for 10 s)
        const int bt = proc.beatTick.load();
        if (proc.stepRec.load()) seqPage = juce::jlimit (0, 7, proc.stepCursor.load() / (kd::kPPQ / 4) / 16);
        else if (proc.playing.load() && bt >= 0 && (seqPageShowTime == 0 || now - seqPageShowTime > 10000))
        {
            const int pages = proc.seqPages();
            const int pg = juce::jlimit (0, 7, ((bt / (kd::kPPQ / 4)) / 16) % juce::jmax (1, pages));
            if (pg != seqPage) seqPage = pg;
        }
        mix (seqPage);
    }
    {   // a new preset shows from its first page
        const int pid = proc.currentYear() * 1000 + (proc.currentIsUser() ? 500 + proc.currentUserSlot() : proc.currentPresetIndex());
        if (pid != seqPresetId) { seqPresetId = pid; seqPage = 0; seqLastStep = 0; seqPageShowTime = 0; seqPadId = {}; seqPressed = -1; }   // new preset: the selected pad pops back up
        for (int o = 0; o < KnightDrumProcessor::kNumOuts; ++o) mix ((proc.outputLive (o) ? 2 : 0) + (proc.outputRouted (o) ? 1 : 0) + 7 * o);
        mix (proc.stepRec.load() ? 1000 + proc.stepCursor.load() : 0);
        mix (pid); mix (proc.seqTotalSteps()); mix (seqVoice); mix (seqPadId.hashCode());
        if (seqOpen) for (int i = 0; i < 16; ++i) mix (proc.seqStepLevel (seqVoice, seqPage * 16 + i) + 3 * i);
        if (seqOpen) { mix (now - seqPageShowTime < 10100 ? 1 : 0); mix (now - seqStepShowTime < 3100 ? 1 : 0); }
    }
    if (now < blinkUntil + 200 || now < tempoShowUntil + 100) mix (now / 60);
    if (proc.recording.load() || proc.lengthMode.load()) mix (now / 200);
    mix ((juce::int64) (proc.displayTempo.load() * 10));
    mix (now - msgTime < 2100 ? 1 : 0);
    if (resizeTime != 0 && now - resizeTime < 3700) mix ((juce::int64) ((now - resizeTime) / 33));
    if (h != lastHash) { lastHash = h; repaint(); if (browser) browser->repaint(); }
}

// ------------------------------------------------------------------ 808-style step sequencer drawer
static juce::Point<float> seqPt (float x, float y) { return { x + (float) L::OX, y + (float) (L::OY + L::H) }; }   // drawer px -> panel coords

void KnightDrumEditor::drawSeqArrow (juce::Graphics& g)
{
    const float cx = SQ::arrowX + L::OX, cy = SQ::arrowY + L::OY, w = 58.0f, h = 30.0f;
    juce::Path tri;
    if (! seqOpen) tri.addTriangle (cx - w / 2, cy - h / 2, cx + w / 2, cy - h / 2, cx, cy + h / 2);   // points down: open the drawer
    else           tri.addTriangle (cx - w / 2, cy + h / 2, cx + w / 2, cy + h / 2, cx, cy - h / 2);   // flipped up: close it
    g.setColour (juce::Colour (255, 20, 40).withAlpha (0.18f));
    g.strokePath (tri, juce::PathStrokeType (10.0f, juce::PathStrokeType::curved));
    g.setColour (juce::Colour (255, 20, 40).withAlpha (0.35f));
    g.strokePath (tri, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved));
    g.setColour (juce::Colour (244, 30, 46));
    g.fillPath (tri);
}

void KnightDrumEditor::drawSequencer (juce::Graphics& g)
{
    auto lit = [&] (float dx, float dy, float bulb) {
        const auto c = seqPt (dx, dy);
        const float sc = bulb / 42.6f, w = ledOn.getWidth() * sc, h = ledOn.getHeight() * sc;
        g.drawImage (ledOn, juce::Rectangle<float> (c.x - w * 0.5f, c.y - h * 0.5f, w, h));
    };
    auto pressed = [&] (const float* b) {
        const auto c = seqPt (b[0], b[1]);
        auto r = juce::Rectangle<float> (c.x - b[2], c.y - b[2], b[2] * 2, b[2] * 2).reduced (b[2] * 0.12f);
        g.setColour (juce::Colours::black.withAlpha (0.42f)); g.fillRoundedRectangle (r, 5);
    };
    constexpr float kBulb = 35.4f;           // every sequencer bulb = the panel's LED size
    for (int i = 0; i < 16; ++i)
    {
        if (proc.seqStepLevel (seqVoice, seqPage * 16 + i) >= 0) lit (SQ::stepLeds[i][0], SQ::stepLeds[i][1], kBulb);
        if (seqPressed == i) pressed (SQ::steps[i]);
    }
    // running lights: chase along under the steps while the sequence plays
    const int bt = proc.beatTick.load();
    if (proc.stepRec.load())
    {   // STEP RECORD: the running light marks the step the next pad hit lands on
        const int abs = proc.stepCursor.load() / (kd::kPPQ / 4);
        if (abs / 16 == seqPage) lit (SQ::runLeds[abs % 16][0], SQ::runLeds[abs % 16][1], kBulb);
    }
    else if (proc.playing.load() && bt >= 0)
    {
        const int abs = bt / (kd::kPPQ / 4);
        if (abs / 16 == seqPage) lit (SQ::runLeds[abs % 16][0], SQ::runLeds[abs % 16][1], kBulb);
    }
    if (accentArmed) lit (SQ::accentLed[0], SQ::accentLed[1], kBulb);
    if (seqPressed == 101) { lit (SQ::tapLed[0], SQ::tapLed[1], kBulb); pressed (SQ::tap); }
    if (seqPressed == 100) pressed (SQ::accent);
    lit (SQ::pageLeds[seqPage][0], SQ::pageLeds[seqPage][1], kBulb);
    if (seqPressed >= 200) pressed (SQ::pages[seqPressed - 200]);
    // displays (same rule as the panel): top = how many steps the sequence has, past 99 the hundreds digit on the
    // top display and the last two digits on the bottom one (128 = 1 / 28). A page button shows its page on the
    // bottom display for 10 s; a programmed step shows its number for 3 s.
    const int r0[4] = { (int) seqPt ((float) SQ::seg0[0], 0).x, (int) seqPt (0, (float) SQ::seg0[1]).y, SQ::seg0[2], SQ::seg0[3] };
    const int r1[4] = { (int) seqPt ((float) SQ::seg1[0], 0).x, (int) seqPt (0, (float) SQ::seg1[1]).y, SQ::seg1[2], SQ::seg1[3] };
    const auto now = juce::Time::getMillisecondCounter();
    int n = proc.seqTotalSteps();
    if (seqLastStep > 0 && now - seqStepShowTime < 3000) n = seqLastStep;
    int t0 = -1, t1 = -1, b0 = -1, b1 = -1;
    if (n > 99) { t1 = n / 100; b0 = (n / 10) % 10; b1 = n % 10; } else { t0 = n >= 10 ? n / 10 : -1; t1 = n % 10; }
    if (seqPageShowTime != 0 && now - seqPageShowTime < 10000) { t0 = t1 = -1; b0 = -1; b1 = seqPage + 1; }   // page only, nothing above it
    drawSevenSeg (g, r0, t0, t1);
    drawSevenSeg (g, r1, b0, b1);
}

bool KnightDrumEditor::seqMouseDown (juce::Point<float> p)
{
    const float ax = SQ::arrowX + L::OX, ay = SQ::arrowY + L::OY;
    if (std::abs (p.x - ax) < 70 && std::abs (p.y - ay) < 40) { setSeqOpen (! seqOpen); return true; }
    if (! seqOpen || p.y < (float) (L::OY + L::H)) return false;
    auto hit = [&] (const float* b) { const auto c = seqPt (b[0], b[1]); return std::abs (p.x - c.x) <= b[2] && std::abs (p.y - c.y) <= b[2]; };
    for (int i = 0; i < 16; ++i)
        if (hit (SQ::steps[i]))
        {   // like an 808: tap a step to put the selected sound on it, tap again to take it off
            proc.seqToggleStep (seqVoice, seqPage * 16 + i, accentArmed);
            seqLastStep = seqPage * 16 + i + 1; seqStepShowTime = juce::Time::getMillisecondCounter(); seqPressed = i;
            if (proc.seqStepLevel (seqVoice, seqPage * 16 + i) >= 0 && ! proc.playing.load()) proc.triggerPad (seqVoice, accentArmed ? 2 : 1);
            repaint(); return true;
        }
    if (hit (SQ::accent)) { accentArmed = ! accentArmed; seqPressed = 100; repaint(); return true; }
    if (hit (SQ::tap))
    {   // real-time entry: the selected sound lands on the step that is playing (nearest 16th); ACCENT = hard hit
        seqPressed = 101;
        const int bt = proc.beatTick.load();
        if (proc.playing.load() && bt >= 0)
        {
            const int pages = proc.seqPages();
            const int abs = ((bt + kd::kPPQ / 8) / (kd::kPPQ / 4)) % (pages * 16);
            proc.seqSetStep (seqVoice, abs, accentArmed);
            seqLastStep = abs + 1; seqStepShowTime = juce::Time::getMillisecondCounter();
            proc.triggerPad (seqVoice, accentArmed ? 2 : 1);
        }
        else proc.triggerPad (seqVoice, accentArmed ? 2 : 1);
        repaint(); return true;
    }
    for (int pg = 0; pg < 8; ++pg)
        if (hit (SQ::pages[pg])) { seqPage = pg; seqPressed = 200 + pg; seqPageShowTime = juce::Time::getMillisecondCounter(); seqStepShowTime = 0; repaint(); return true; }
    return true;   // clicks on the drawer face do nothing else
}

void KnightDrumEditor::setSeqOpen (bool open)
{
    seqOpen = open;
    const float totalH = (float) L::H + (open ? (float) SQ::H : 0.0f);
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) L::W / (double) totalH);
    programmaticResize = true;
    setSize (getWidth(), juce::roundToInt (getWidth() * totalH / (float) L::W));
    programmaticResize = false;
    repaint();
}
