#pragma once
#include <JuceHeader.h>
#include <map>
#include "PluginProcessor.h"
#include "PanelLayout.h"
#include "SeqLayout.h"

class PresetBrowser;

class KnightDrumLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};

class KnightDrumEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KnightDrumEditor (KnightDrumProcessor&);
    ~KnightDrumEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    void closeBrowser();
    juce::Typeface::Ptr monoFace;

private:
    void timerCallback() override;
    float scale() const { return (float) getWidth() / (float) kd::layout::W; }
    juce::Point<float> toPanel (juce::Point<float> p) const { return p / scale() + juce::Point<float> ((float) kd::layout::OX, (float) kd::layout::OY); }

    void drawKnob (juce::Graphics&, int i);
    void drawFaders (juce::Graphics&);
    void drawLeds (juce::Graphics&);
    void drawSevenSeg (juce::Graphics&, const int* rect, int d0, int d1, bool blinkOff = false);   // digit codes: 0-9, -1 blank, 10 dash, 11 'U'
    void drawScreen (juce::Graphics&);
    void drawPressed (juce::Graphics&);
    void drawResizeReadout (juce::Graphics&);
    // 808-style step sequencer drawer (under the panel, opened by the red arrow)
    void drawSeqArrow (juce::Graphics&);
    void drawSequencer (juce::Graphics&);
    bool seqMouseDown (juce::Point<float> p);
    void setSeqOpen (bool open);
    float panelHeightPx() const { return getWidth() * (float) kd::layout::H / (float) kd::layout::W; }
    bool seqOpen = false, accentArmed = false;
    int seqPage = 0, seqVoice = 0, seqLastStep = 0, seqPressed = -1, seqPresetId = -1;
    juce::uint32 seqPageShowTime = 0, seqStepShowTime = 0;
    juce::String seqPadId;
    bool seqPadPerc = true;
    void glowText (juce::Graphics&, const juce::String&, float x, float baseline, float size, juce::Justification, float maxW);

    float paramValue (const juce::String& id) const { return proc.apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float plainValue);
    void beginGesture (const juce::String& id);
    void endGesture (const juce::String& id);
    void showMessage (const juce::String& id);
    void stepPreset (int delta);
    void handleButton (const juce::String& id);
    void handleDigit (int digit);
    void handlePad (const juce::String& id, bool down);
    void setLatch (const juce::String& key);
    juce::String hintText() const;
    void openBrowser (int tab, bool save);
    juce::String keyFunction (const juce::String& id) const;   // dual-function keys: song (upper) / pattern (lower) labels

    KnightDrumProcessor& proc;
    KnightDrumLookAndFeel lnf;
    juce::Image bgFull, bgScaled, capPan, capLevel, ledOn, knobStrip, seqFull, seqScaled;
    juce::Image segMask[2][7];                                  // photo-derived segments a..g per digit position
    struct LitLed { juce::Image img; float x = 0, y = 0, cx = 0, cy = 0, r = 0; };
    std::map<juce::String, LitLed> litLeds;
    std::map<juce::String, juce::Image> nativeLit;           // photo's own lit bulbs (SONG, PATTERN, BPM, PERC, PLAY)                     // each LED's own bulb, switched on
    void buildLitLeds();
    int bgScaledW = 0;

    // interaction state
    enum class Drag { None, Knob, Pan, Level } drag = Drag::None;
    int dragIndex = -1;
    float dragStartValue = 0.0f;
    juce::Point<float> dragStart;
    juce::String gestureID, pressedButton;

    juce::String msgText;
    juce::uint32 msgTime = 0;
    juce::uint32 resizeTime = 0;
    bool firstResize = true, programmaticResize = false;
    juce::Array<double> tapTimes;
    juce::String latch;               // latched "hold" key (mouse can't hold two keys at once)
    int firstDigit = -1;              // two-digit entry with keys 1-7
    juce::uint32 blinkUntil = 0, tempoShowUntil = 0, digitTime = 0;
    int heldPadVoice = -1;
    bool midiDragArmed = false, midiDragged = false;

    juce::Rectangle<float> leftArrowHit, rightArrowHit, nameHit;
    std::unique_ptr<PresetBrowser> browser;
    juce::int64 lastHash = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KnightDrumEditor)
};
