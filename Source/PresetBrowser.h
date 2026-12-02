#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"

// Preset browser: FACTORY tab (1980 / 1982 / 1984 columns), USER tab (U01-U99 saved to disk) and
// PROMS tab (swap the sound chip in any kit slot, drawn as red hologram chips).
class PresetBrowser : public juce::Component
{
public:
    enum Tab { Factory = 0, User = 1, Proms = 2, Outputs = 3 };

    PresetBrowser (KnightDrumProcessor& p, juce::Typeface::Ptr face, std::function<void()> onClose, Tab startTab = Factory, bool startSaving = false)
        : proc (p), mono (face), close (std::move (onClose)), tab (startTab)
    {
        for (int c = 0; c < 3; ++c)
            scroll[c] = juce::jlimit (0.0f, 100.0f, (float) (proc.currentYear() == c && ! proc.currentIsUser() ? proc.currentPresetIndex() - 3 : 0));
        refreshUser();
        selUser = proc.currentIsUser() ? proc.currentUserSlot() : -1;
        nameBox.setFont (juce::Font (juce::FontOptions (mono).withHeight (20.0f)));
        nameBox.setColour (juce::TextEditor::backgroundColourId, juce::Colour (30, 4, 7));
        nameBox.setColour (juce::TextEditor::textColourId, juce::Colour (244, 30, 46));
        nameBox.setColour (juce::TextEditor::outlineColourId, juce::Colour (244, 30, 46));
        nameBox.setColour (juce::TextEditor::focusedOutlineColourId, juce::Colour (255, 60, 70));
        nameBox.setColour (juce::CaretComponent::caretColourId, juce::Colour (244, 30, 46));
        nameBox.setColour (juce::TextEditor::highlightColourId, juce::Colour (110, 10, 20));
        nameBox.setColour (juce::TextEditor::highlightedTextColourId, juce::Colour (255, 70, 80));
        nameBox.setJustification (juce::Justification::centredLeft);
        nameBox.setInputRestrictions (18);
        nameBox.onReturnKey = [this] { commitName(); };
        nameBox.onEscapeKey = [this] { nameMode = None; nameBox.setVisible (false); repaint(); };
        addChildComponent (nameBox);
        if (startSaving) juce::MessageManager::callAsync ([sp = juce::Component::SafePointer<PresetBrowser> (this)] { if (sp) sp->beginSave(); });
    }

    void resized() override { layoutNameBox(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.62f));
        auto win = windowRect();
        s = win.getHeight() / 1680.0f;
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (win.translated (18 * s, 26 * s).expanded (6 * s));
        const float bz = 14 * s;
        auto quad = [&] (juce::Point<float> a, juce::Point<float> b, juce::Point<float> c, juce::Point<float> d, juce::Colour col) {
            juce::Path p; p.startNewSubPath (a); p.lineTo (b); p.lineTo (c); p.lineTo (d); p.closeSubPath(); g.setColour (col); g.fillPath (p);
        };
        auto tl = win.getTopLeft(), tr = win.getTopRight(), bl = win.getBottomLeft(), br = win.getBottomRight();
        quad (tl, tr, tr + juce::Point<float> (-bz, bz), tl + juce::Point<float> (bz, bz), juce::Colour (62, 62, 64));
        quad (tl, tl + juce::Point<float> (bz, bz), bl + juce::Point<float> (bz, -bz), bl, juce::Colour (92, 92, 95));
        quad (bl, bl + juce::Point<float> (bz, -bz), br + juce::Point<float> (-bz, -bz), br, juce::Colour (104, 104, 107));
        quad (tr, br, br + juce::Point<float> (-bz, -bz), tr + juce::Point<float> (-bz, bz), juce::Colour (58, 58, 60));
        glass = win.reduced (bz);
        juce::ColourGradient gr (juce::Colour (17, 4, 5), glass.getX(), glass.getY(), juce::Colour (24, 5, 7), glass.getX(), glass.getBottom(), false);
        g.setGradientFill (gr); g.fillRect (glass);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRect (glass.withHeight (6 * s));

        const float gx = glass.getX(), gy = glass.getY(), gw = glass.getWidth();
        text (g, "PRESETS", gx + 60 * s, gy + 82 * s, 46 * s, red, juce::Justification::left, 260 * s);
        // tabs
        for (int t = 0; t < 4; ++t)
        {
            tabHit[t] = juce::Rectangle<float> (gx + (300 + t * 260) * s, gy + 26 * s, 230 * s, 58 * s);
            const bool act = tab == t;
            if (act) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.8f)); g.fillRect (tabHit[t]); }
            g.setColour (act ? red : dim); g.drawRect (tabHit[t], 3 * s);
            text (g, t == 0 ? "FACTORY" : t == 1 ? "USER" : t == 2 ? "PROMS" : "OUTPUTS", tabHit[t].getX(), gy + 72 * s, 40 * s, act ? red : dim, juce::Justification::centred, tabHit[t].getWidth());
        }
        closeHit = juce::Rectangle<float> (gx + gw - 260 * s, gy + 30 * s, 220 * s, 70 * s);
        text (g, "X CLOSE", closeHit.getX(), gy + 78 * s, 30 * s, dim, juce::Justification::right, closeHit.getWidth());
        g.setColour (red.withAlpha (0.6f)); g.fillRect (gx + 60 * s, gy + 100 * s, gw - 120 * s, 2 * s);
        if (tab == Factory) paintFactory (g); else if (tab == User) paintUser (g); else if (tab == Proms) paintProms (g); else paintOutputs (g);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (tab == Outputs) return;
        if (tab == Proms)
        {
            if (selSlot >= 0 && gridRect.contains (e.position)) { promScroll -= w.deltaY * 700 * s; repaint(); }
            return;
        }
        const int cols = tab == Factory ? 3 : 1;
        for (int c = 0; c < cols; ++c)
            if (colRect[c].contains (e.position))
            {
                float& sc = tab == Factory ? scroll[c] : userScroll;
                sc = juce::jlimit (0.0f, (float) juce::jmax (0, (tab == Factory ? 100 : 99) - visibleRows), sc - w.deltaY * 12.0f);
                repaint();
            }
    }
    void mouseDown (const juce::MouseEvent& e) override
    {
        downPos = e.position; dragCol = -1; dragged = false;
        if (tab == Outputs) return;
        if (tab == Proms) { promDrag = selSlot >= 0 && gridRect.contains (e.position); promDragStart = promScroll; return; }
        const int cols = tab == Factory ? 3 : 1;
        for (int c = 0; c < cols; ++c) if (colRect[c].contains (e.position)) { dragCol = c; dragScroll = tab == Factory ? scroll[c] : userScroll; }
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (tab == Proms && promDrag)
        {
            if (std::abs (e.position.y - downPos.y) > 6) dragged = true;
            promScroll = promDragStart - (e.position.y - downPos.y);
            repaint(); return;
        }
        if (dragCol < 0) return;
        if (std::abs (e.position.y - downPos.y) > 6) dragged = true;
        float& sc = tab == Factory ? scroll[dragCol] : userScroll;
        sc = juce::jlimit (0.0f, (float) juce::jmax (0, (tab == Factory ? 100 : 99) - visibleRows), dragScroll - (e.position.y - downPos.y) / rowH);
        repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (dragged) return;
        if (closeHit.contains (e.position) || ! windowRect().contains (e.position)) { close(); return; }
        for (int t = 0; t < 4; ++t) if (tabHit[t].contains (e.position)) { tab = (Tab) t; nameMode = None; nameBox.setVisible (false); refreshUser(); repaint(); return; }
        if (tab == Proms) { clickProms (e.position); return; }
        if (tab == Outputs) { clickOutputs (e.position); return; }
        if (tab == Factory)
        {
            for (int c = 0; c < 3; ++c)
                if (colRect[c].contains (e.position))
                {
                    int idx = (int) scroll[c] + (int) ((e.position.y - rowTop) / rowH);
                    if (idx >= 0 && idx <= 99) { proc.loadPreset (c, idx); close(); }
                    return;
                }
            return;
        }
        // USER tab
        if (saveHit.contains (e.position)) { beginSave(); return; }
        if (renameHit.contains (e.position) && selUser > 0 && userNames[selUser - 1].isNotEmpty())
        { nameMode = Rename; nameBox.setText (userNames[selUser - 1], false); showNameBox(); return; }
        if (deleteHit.contains (e.position) && selUser > 0 && userNames[selUser - 1].isNotEmpty())
        {
            if (confirmDelete == selUser) { proc.deleteUserPreset (selUser); confirmDelete = -1; refreshUser(); }
            else confirmDelete = selUser;
            repaint(); return;
        }
        if (colRect[0].contains (e.position))
        {
            int slot = 1 + (int) userScroll + (int) ((e.position.y - rowTop) / rowH);
            if (slot < 1 || slot > 99) return;
            confirmDelete = -1;
            if (selUser == slot && userNames[slot - 1].isNotEmpty() && e.getNumberOfClicks() < 2) { proc.loadUserPreset (slot); close(); return; }
            selUser = slot;
            if (e.getNumberOfClicks() >= 2 && userNames[slot - 1].isNotEmpty()) { proc.loadUserPreset (slot); close(); return; }
            repaint();
        }
    }

    void beginSave()
    {
        tab = User; refreshUser();
        nameMode = Save;
        if (selUser < 1) selUser = proc.firstFreeUserSlot();
        if (selUser < 1) selUser = 99;
        nameBox.setText (proc.currentName(), false);
        showNameBox();
        repaint();
    }

private:
    enum NameMode { None, Save, Rename };
    const juce::Colour red { 244, 30, 46 }, dim { 120, 14, 22 };

    void text (juce::Graphics& g, const juce::String& t, float x, float y, float size, juce::Colour c, juce::Justification j, float w)
    {
        g.setFont (juce::Font (juce::FontOptions (mono).withHeight (size)));
        if (c == red) { g.setColour (red.withAlpha (0.18f)); g.drawText (t, juce::Rectangle<float> (x - 2, y - size, w + 4, size * 1.3f), j, false); }
        g.setColour (c);
        g.drawText (t, juce::Rectangle<float> (x, y - size, w, size * 1.3f), j, false);
    }

    void paintFactory (juce::Graphics& g)
    {
        const float gx = glass.getX(), gy = glass.getY(), gw = glass.getWidth();
        const float cw = (gw - 120 * s) / 3.0f;
        const float row0 = gy + 300 * s, rh = 72 * s;
        visibleRows = (int) ((glass.getBottom() - 110 * s - (row0 - 50 * s)) / rh);
        const char* era[3] = { "LM-1 ERA", "LINNDRUM ERA", "9000 ERA" };
        for (int c = 0; c < 3; ++c)
        {
            const float cx0 = gx + 60 * s + c * cw;
            const bool active = proc.currentYear() == c && ! proc.currentIsUser();
            colRect[c] = juce::Rectangle<float> (cx0, row0 - 50 * s, cw, visibleRows * rh);
            text (g, juce::String (1980 + 2 * c), cx0 + 24 * s, gy + 190 * s, 58 * s, red, juce::Justification::left, 200 * s);
            text (g, era[c], cx0 + 210 * s, gy + 186 * s, 30 * s, dim, juce::Justification::left, 400 * s);
            if (proc.currentYear() == c) { g.setColour (red); g.fillRect (cx0 + 24 * s, gy + 204 * s, 156 * s, 4 * s); }
            if (c) { g.setColour (dim.withAlpha (0.8f)); g.fillRect (cx0, gy + 130 * s, 2 * s, glass.getHeight() - 190 * s); }
            const int first = (int) scroll[c];
            g.saveState();
            g.reduceClipRegion (colRect[c].toNearestInt());
            for (int r = 0; r <= visibleRows; ++r)
            {
                int idx = first + r;
                if (idx > 99) break;
                const float y = row0 + r * rh;
                const auto& p = kd::kPresets[c][idx];
                const bool sel = active && idx == proc.currentPresetIndex();
                if (sel) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.7f)); g.fillRect (cx0 + 12 * s, y - 50 * s, cw - 42 * s, 66 * s); }
                auto col = red;                                      // every year's list is shown at full brightness
                text (g, juce::String (idx).paddedLeft ('0', 2) + (proc.patternEdited (c, idx) ? "*" : ""), cx0 + 30 * s, y, 40 * s, col, juce::Justification::left, 90 * s);
                text (g, p.name, cx0 + 120 * s, y, 40 * s, col, juce::Justification::left, cw - 310 * s);
                text (g, p.genre, cx0 + cw - 330 * s, y - 2 * s, 28 * s, dim, juce::Justification::right, 280 * s);
            }
            g.restoreState();
            const float sx = cx0 + cw - 22 * s, top = row0 - 50 * s, h = visibleRows * rh;
            g.setColour (dim.withAlpha (0.6f)); g.fillRect (sx, top, 6 * s, h);
            const float th = h * visibleRows / 100.0f, ty = top + (h - th) * (scroll[c] / juce::jmax (1.0f, 100.0f - visibleRows));
            g.setColour (red.withAlpha (0.85f)); g.fillRect (sx, ty, 6 * s, th);
        }
        text (g, "SCROLL OR DRAG A COLUMN  -  CLICK A NAME TO LOAD  -  * = YOUR EDITS IN MEMORY", gx + 60 * s, glass.getBottom() - 40 * s, 28 * s, dim, juce::Justification::left, 2000 * s);
        rowH = rh; rowTop = row0 - 50 * s;
    }

    void paintUser (juce::Graphics& g)
    {
        const float gx = glass.getX(), gy = glass.getY(), gw = glass.getWidth();
        text (g, "USER PRESETS   U01-U99", gx + 60 * s, gy + 175 * s, 30 * s, dim, juce::Justification::left, 700 * s);
        // buttons
        float bx = gx + gw - 60 * s;
        auto button = [&] (const juce::String& t, juce::Rectangle<float>& hit, bool active) {
            const float w = (80 + 26 * t.length()) * s;
            hit = juce::Rectangle<float> (bx - w, gy + 128 * s, w, 68 * s);
            if (active) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.8f)); g.fillRect (hit); }
            g.setColour (active ? red : dim); g.drawRect (hit, 3 * s);
            text (g, t, hit.getX(), gy + 176 * s, 30 * s, active ? red : dim, juce::Justification::centred, hit.getWidth());
            bx -= w + 30 * s;
        };
        const bool hasSel = selUser > 0 && userNames[selUser - 1].isNotEmpty();
        button (confirmDelete == selUser && hasSel ? "CONFIRM DELETE" : "DELETE", deleteHit, confirmDelete == selUser && hasSel);
        button ("RENAME", renameHit, hasSel);
        button ("SAVE CURRENT", saveHit, true);

        float listTop = gy + 300 * s;
        if (nameMode != None)
        {
            text (g, nameMode == Save ? "SAVE TO U" + juce::String (selUser).paddedLeft ('0', 2) + "  NAME:" : "RENAME:", gx + 70 * s, gy + 270 * s, 36 * s, red, juce::Justification::left, 500 * s);
            text (g, "ENTER = OK   ESC = CANCEL", gx + gw - 700 * s, gy + 266 * s, 28 * s, dim, juce::Justification::right, 640 * s);
            listTop = gy + 360 * s;
        }
        text (g, "NO.   NAME", gx + 90 * s, listTop + 40 * s, 28 * s, dim, juce::Justification::left, 500 * s);
        text (g, "YEAR", gx + 1450 * s, listTop + 40 * s, 28 * s, dim, juce::Justification::left, 200 * s);
        text (g, "BASED ON", gx + 1700 * s, listTop + 40 * s, 28 * s, dim, juce::Justification::left, 400 * s);
        text (g, "BPM", gx + gw - 300 * s, listTop + 40 * s, 28 * s, dim, juce::Justification::left, 200 * s);
        g.setColour (dim); g.fillRect (gx + 60 * s, listTop + 56 * s, gw - 120 * s, 2 * s);
        const float row0 = listTop + 130 * s, rh = 72 * s;
        visibleRows = (int) ((glass.getBottom() - 70 * s - (row0 - 50 * s)) / rh);
        colRect[0] = juce::Rectangle<float> (gx + 60 * s, row0 - 50 * s, gw - 120 * s, visibleRows * rh);
        g.saveState();
        g.reduceClipRegion (colRect[0].toNearestInt());
        for (int r = 0; r <= visibleRows; ++r)
        {
            const int slot = 1 + (int) userScroll + r;
            if (slot > 99) break;
            const float y = row0 + r * rh;
            const bool used = userNames[slot - 1].isNotEmpty();
            const bool loaded = proc.currentIsUser() && proc.currentUserSlot() == slot;
            if (slot == selUser) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.7f)); g.fillRect (gx + 70 * s, y - 50 * s, gw - 140 * s, 66 * s); }
            text (g, "U" + juce::String (slot).paddedLeft ('0', 2), gx + 90 * s, y, 40 * s, used ? red : dim, juce::Justification::left, 140 * s);
            if (used)
            {
                const auto& info = userInfo[slot - 1];
                text (g, userNames[slot - 1] + (loaded ? "  <" : ""), gx + 250 * s, y, 40 * s, red, juce::Justification::left, 1150 * s);
                text (g, info["year"].toString(), gx + 1450 * s, y, 40 * s, red, juce::Justification::left, 200 * s);
                text (g, info["basedOn"].toString(), gx + 1700 * s, y - 2 * s, 28 * s, dim, juce::Justification::left, 600 * s);
                text (g, juce::String ((int) std::round ((double) info["bpm"])), gx + gw - 300 * s, y, 40 * s, red, juce::Justification::left, 200 * s);
            }
            else text (g, "-- EMPTY --", gx + 250 * s, y, 40 * s, dim, juce::Justification::left, 600 * s);
        }
        g.restoreState();
        rowH = rh; rowTop = row0 - 50 * s;
        layoutNameBox();
    }



    // ================================================================ OUTPUTS tab
    void paintOutputs (juce::Graphics& g)
    {
        const float gx = glass.getX(), gy = glass.getY(), gw = glass.getWidth();
        text (g, "OUTPUTS  -  MASTER = OUT 1/2.  OWN OUTPUT = THAT SOUND ALONE ON ITS OWN STEREO OUT (FADER + PAN INCLUDED)", gx + 60 * s, gy + 175 * s, 28 * s, dim, juce::Justification::left, 2200 * s);
        float bx = gx + gw - 60 * s;
        auto button = [&] (const juce::String& t, juce::Rectangle<float>& hit, bool active) {
            const float w = (80 + 26 * t.length()) * s;
            hit = juce::Rectangle<float> (bx - w, gy + 128 * s, w, 68 * s);
            if (active) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.8f)); g.fillRect (hit); }
            g.setColour (active ? red : dim); g.drawRect (hit, 3 * s);
            text (g, t, hit.getX(), gy + 176 * s, 30 * s, active ? red : dim, juce::Justification::centred, hit.getWidth());
            bx -= w + 30 * s;
        };
        int nOwn = 0; for (int v = 0; v < 15; ++v) nOwn += proc.outputRouted (v) ? 1 : 0;
        button ("ALL TO OWN OUTPUTS", allOwnHit, nOwn < 15);
        button ("ALL TO MASTER", allMasterHit, nOwn > 0);
        const float top = gy + 250 * s, colW = (gw - 180 * s) / 2, rh = 92 * s;
        for (int c = 0; c < 2; ++c)
        {
            const float x0 = gx + 60 * s + c * (colW + 60 * s);
            text (g, "SOUND", x0 + 20 * s, top - 12 * s, 26 * s, dim, juce::Justification::left, 300 * s);
            text (g, "ROUTING", x0 + 400 * s, top - 12 * s, 26 * s, dim, juce::Justification::left, 400 * s);
            text (g, "DAW OUTPUT", x0 + 990 * s, top - 12 * s, 26 * s, dim, juce::Justification::left, 400 * s);
            g.setColour (dim); g.fillRect (x0, top, colW, 2 * s);
        }
        for (int v = 0; v < 15; ++v)
        {
            const int c = v < 8 ? 0 : 1, r = v < 8 ? v : v - 8;
            const float x0 = gx + 60 * s + c * (colW + 60 * s), y = top + 16 * s + r * rh;
            const bool own = proc.outputRouted (v), live = proc.outputLive (v);
            text (g, KnightDrumProcessor::outName (v).toUpperCase(), x0 + 20 * s, y + 54 * s, 36 * s, own ? red : dim, juce::Justification::left, 360 * s);
            auto seg = [&] (juce::Rectangle<float>& hit, float x, float w, const juce::String& t, bool on) {
                hit = { x, y + 10 * s, w, 62 * s };
                if (on) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.85f)); g.fillRect (hit); }
                g.setColour (on ? red : dim); g.drawRect (hit, 2.5f * s);
                text (g, t, x, y + 52 * s, 28 * s, on ? red : dim, juce::Justification::centred, w);
            };
            seg (outMasterHit[v], x0 + 400 * s, 230 * s, "MASTER", ! own);
            seg (outOwnHit[v], x0 + 640 * s, 300 * s, "OWN OUTPUT", own);
            const int o = 3 + 2 * v;
            juce::String st = ! own ? "OUT 1/2" : live ? "OUT " + juce::String (o) + "/" + juce::String (o + 1)
                                                         : "OUT " + juce::String (o) + "/" + juce::String (o + 1) + " OFF IN DAW - ON MASTER";
            text (g, st, x0 + 990 * s, y + 52 * s, 26 * s, own && live ? red : dim, juce::Justification::left, colW - 1000 * s);
            g.setColour (dim.withAlpha (0.35f)); g.fillRect (x0, y + rh - 6 * s, colW, 1.2f * s);
        }
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        for (float y = gy + 110 * s; y < glass.getBottom(); y += 5 * s) g.fillRect (gx, y, gw, 1.6f * s);
        text (g, "SWITCH THE OUTPUT ON IN YOUR DAW TO HEAR A SOUND THERE - UNTIL THEN IT KEEPS PLAYING ON THE MASTER. CLICK STAYS ON THE MASTER. VOLUME KNOB = MASTER ONLY.",
              gx + 60 * s, glass.getBottom() - 40 * s, 26 * s, dim, juce::Justification::left, 3000 * s);
    }
    void clickOutputs (juce::Point<float> pos)
    {
        if (allMasterHit.contains (pos)) { proc.setAllOutputs (false); repaint(); return; }
        if (allOwnHit.contains (pos)) { proc.setAllOutputs (true); repaint(); return; }
        for (int v = 0; v < 15; ++v)
        {
            auto set = [&] (bool own) { if (auto* p = proc.apvts.getParameter (KnightDrumProcessor::outID (v))) p->setValueNotifyingHost (own ? 1.0f : 0.0f); repaint(); };
            if (outMasterHit[v].contains (pos)) { set (false); return; }
            if (outOwnHit[v].contains (pos)) { set (true); return; }
        }
    }

    // ================================================================ PROMS tab
    void paintProms (juce::Graphics& g)
    {
        const float gx = glass.getX(), gy = glass.getY(), gw = glass.getWidth();
        const int year = proc.currentYear();
        const char* mname[3] = { "LM-1", "LINNDRUM", "LINN 9000" };
        text (g, "SOUND CHIPS  -  " + juce::String (1980 + 2 * year) + " " + mname[year] + " VOICE BOARD", gx + 60 * s, gy + 175 * s, 30 * s, dim, juce::Justification::left, 1400 * s);
        float bx = gx + gw - 60 * s;
        auto button = [&] (const juce::String& t, juce::Rectangle<float>& hit, bool active) {
            const float w = (80 + 26 * t.length()) * s;
            hit = juce::Rectangle<float> (bx - w, gy + 128 * s, w, 68 * s);
            if (active) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.8f)); g.fillRect (hit); }
            g.setColour (active ? red : dim); g.drawRect (hit, 3 * s);
            text (g, t, hit.getX(), gy + 176 * s, 30 * s, active ? red : dim, juce::Justification::centred, hit.getWidth());
            bx -= w + 30 * s;
        };
        button ("RESET ALL SLOTS", resetAllHit, proc.nonFactoryChips (year) > 0);
        if (selSlot >= 0) button ("RESET TO FACTORY CHIP", resetHit, ! proc.chipIsFactory (year, selSlot));
        else resetHit = {};

        // left: KIT SETS + the 15 kit slots
        const float lx = gx + 60 * s, lw = 700 * s, top = gy + 250 * s, rh = 76 * s;
        text (g, "KIT SLOT", lx + 24 * s, top - 14 * s, 26 * s, dim, juce::Justification::left, 300 * s);
        text (g, "CHIP", lx + 290 * s, top - 14 * s, 26 * s, dim, juce::Justification::left, 300 * s);
        g.setColour (dim); g.fillRect (lx, top, lw, 2 * s);
        const auto& L = kd::chipLibrary();
        const auto& K = kd::kitLibrary();
        {
            const float y = top + 14 * s;
            kitRowHit = { lx, y, lw, rh - 8 * s };
            const bool sel = selSlot < 0;
            if (sel) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.7f)); g.fillRect (kitRowHit); }
            const int ik = proc.installedKit (year);
            text (g, "KIT SETS", lx + 24 * s, y + 52 * s, 36 * s, red, juce::Justification::left, 260 * s);
            text (g, ik == -1 ? juce::String ("FACTORY CHIPS") : ik >= 0 ? juce::String (K[(size_t) ik].name) : juce::String ("* MIXED CHIPS"),
                  lx + 290 * s, y + 48 * s, 26 * s, ik == -1 ? dim : red, juce::Justification::left, lw - 300 * s);
            g.setColour (dim.withAlpha (0.7f)); g.fillRect (lx, y + rh - 4 * s, lw, 1.5f * s);
        }
        for (int v = 0; v < kd::kNumSlots; ++v)
        {
            const float y = top + 14 * s + (v + 1) * rh;
            slotHit[v] = { lx, y, lw, rh - 8 * s };
            const bool sel = v == selSlot, fac = proc.chipIsFactory (year, v);
            if (sel) { g.setColour (juce::Colour (90, 8, 16).withAlpha (0.7f)); g.fillRect (slotHit[v]); }
            text (g, kd::slotName (v), lx + 24 * s, y + 52 * s, 34 * s, sel ? red : (fac ? dim : red), juce::Justification::left, 260 * s);
            const int c = proc.installedChip (year, v);
            juce::String cn = c >= 0 ? juce::String (L[(size_t) c].name) : juce::String();
            text (g, (fac ? cn : "* " + cn), lx + 290 * s, y + 48 * s, 25 * s, fac ? dim : red, juce::Justification::left, lw - 300 * s);
        }
        g.setColour (dim.withAlpha (0.8f)); g.fillRect (lx + lw + 40 * s, gy + 130 * s, 2 * s, glass.getHeight() - 190 * s);

        const float ax = lx + lw + 90 * s, aw = gx + gw - 60 * s - ax;
        const float gBot = glass.getBottom() - 90 * s;
        chipHit.clear(); kitHit.clear(); groupHit.clear();
        gridRect = {};
        if (selSlot < 0)
        {   // whole-kit PROM sets: one click swaps all 15 chips
            text (g, "KIT SETS", ax, gy + 290 * s, 44 * s, red, juce::Justification::left, 600 * s);
            text (g, "ONE CLICK REPLACES ALL 15 CHIPS  -  RECREATIONS, MADE FROM SCRATCH", ax + 330 * s, gy + 284 * s, 28 * s, dim, juce::Justification::left, aw - 330 * s);
            const int ik = proc.installedKit (year);
            const int cols = 5; const float cw = aw / cols;
            const float secH = (gBot - (gy + 320 * s)) / 2.0f, ch = (secH - 50 * s) / 2.0f;
            for (int sec = 0; sec < 2; ++sec)
            {
                const float sy = gy + 320 * s + sec * secH;
                text (g, sec == 0 ? "CLASSIC MACHINES" : "GENRES", ax, sy + 38 * s, 30 * s, red, juce::Justification::left, 600 * s);
                g.setColour (dim.withAlpha (0.6f)); g.fillRect (ax + 330 * s, sy + 26 * s, aw - 330 * s, 1.5f * s);
                int n = 0;
                for (int k = 0; k < (int) K.size(); ++k)
                {
                    if (K[(size_t) k].genre != (sec == 1)) continue;
                    auto cell = juce::Rectangle<float> (ax + (n % cols) * cw, sy + 50 * s + (n / cols) * ch, cw, ch);
                    kitHit.push_back ({ k, cell });
                    drawChip (g, cell.reduced (10 * s, 6 * s), K[(size_t) k].name, K[(size_t) k].line2, "15 CHIPS", k == ik, false);
                    ++n;
                }
            }
        }
        else
        {
            const int nChips = kd::chipsPerSlot (selSlot);
            text (g, juce::String (kd::slotName (selSlot)) + " SOCKET", ax, gy + 290 * s, 44 * s, red, juce::Justification::left, 900 * s);
            text (g, juce::String (nChips) + " x 2732  (" + juce::String (nChips * 4) + "K)   -   CLICK A CHIP TO INSTALL IT",
                  ax + 560 * s, gy + 284 * s, 28 * s, dim, juce::Justification::left, aw - 560 * s);
            // every chip for this socket on one scrolling page, in headed sections
            const char* gname[4] = { "MACHINES  -  STOCK LINN CHIPS", "ALTERNATES", "CLASSIC KITS", "GENRE KITS" };
            const int cols = 4;
            const float gTop = gy + 320 * s;
            gridRect = { ax, gTop, aw, gBot - gTop };
            const float cw = aw / cols, ch = 270 * s, hh = 70 * s;
            const int installed = proc.installedChip (year, selSlot), factory = kd::factoryChip (year, selSlot);
            float yy = 0;
            g.saveState();
            g.reduceClipRegion (gridRect.toNearestInt());
            for (int gi = 0; gi < 4; ++gi)
            {
                const auto list = kd::chipsForSlot (year, selSlot, gi);
                if (list.empty()) continue;
                const float hy = gTop + yy - promScroll;
                text (g, gname[gi], ax, hy + 44 * s, 30 * s, red, juce::Justification::left, 900 * s);
                text (g, juce::String ((int) list.size()) + " CHIPS", ax + aw - 330 * s, hy + 42 * s, 26 * s, dim, juce::Justification::right, 300 * s);
                g.setColour (dim.withAlpha (0.6f)); g.fillRect (ax, hy + 58 * s, aw, 1.5f * s);
                yy += hh;
                for (int i = 0; i < (int) list.size(); ++i)
                {
                    const auto& c = L[(size_t) list[(size_t) i]];
                    auto cell = juce::Rectangle<float> (ax + (i % cols) * cw, gTop + yy + (i / cols) * ch - promScroll, cw, ch);
                    if (cell.getBottom() > gTop && cell.getY() < gBot)
                    {
                        chipHit.push_back ({ list[(size_t) i], cell.getIntersection (gridRect) });
                        juce::String cnt = c.kit >= 0 ? juce::String (kd::kitLibrary()[(size_t) c.kit].st.chipRate / 1000.0, 1).replace (".0", "") + "K LINEAR"
                                                      : "2732 x" + juce::String (nChips);
                        drawChip (g, cell.reduced (14 * s, 8 * s), c.name, c.line2, cnt, list[(size_t) i] == installed, list[(size_t) i] == factory);
                    }
                }
                yy += ((int) list.size() + cols - 1) / cols * ch + 20 * s;
            }
            g.restoreState();
            contentH = yy;
            promScroll = juce::jlimit (0.0f, juce::jmax (0.0f, contentH - gridRect.getHeight()), promScroll);
            if (contentH > gridRect.getHeight())
            {   // scroll bar
                const float sx = gridRect.getRight() + 18 * s, h = gridRect.getHeight();
                g.setColour (dim.withAlpha (0.6f)); g.fillRect (sx, gTop, 6 * s, h);
                const float th = h * h / contentH, ty = gTop + (h - th) * promScroll / (contentH - h);
                g.setColour (red.withAlpha (0.85f)); g.fillRect (sx, ty, 6 * s, th);
            }
        }
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        for (float y = gy + 110 * s; y < glass.getBottom(); y += 5 * s) g.fillRect (gx, y, gw, 1.6f * s);
        text (g, "SAME PATTERN, TUNING AND MIXER - THE NEW CHIP PLAYS ON THE NEXT HIT  -  * = NOT THE FACTORY CHIP", gx + 60 * s, glass.getBottom() - 40 * s, 28 * s, dim, juce::Justification::left, 2600 * s);
    }

    void drawChip (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& nameIn, const juce::String& line2, const juce::String& count, bool installed, bool factory)
    {
        const juce::Colour holo = installed ? juce::Colour (255, 70, 78) : juce::Colour (225, 34, 46);
        const juce::Colour pin = installed ? juce::Colour (255, 56, 64) : juce::Colour (200, 26, 38);
        auto glow = [&] (const juce::Path& p, juce::Colour col, float w) {
            g.setColour (col.withAlpha (0.13f)); g.strokePath (p, juce::PathStrokeType (w * 5.5f));
            g.setColour (col.withAlpha (0.38f)); g.strokePath (p, juce::PathStrokeType (w * 2.2f));
            g.setColour (col);                   g.strokePath (p, juce::PathStrokeType (w));
        };
        const float bw = r.getWidth() * 0.86f, bh = r.getHeight() * 0.44f, depth = bh * 0.17f;
        const float bx = r.getCentreX() - bw / 2, by = r.getY() + r.getHeight() * 0.25f;
        const juce::Rectangle<float> face (bx, by, bw, bh);
        if (installed)
        {
            const auto ctr = face.getCentre();
            juce::Path ret;
            for (float rad : { bh * 0.95f, bh * 0.62f }) ret.addEllipse (ctr.x - rad, ctr.y - rad, rad * 2, rad * 2);
            ret.startNewSubPath (r.getX(), ctr.y); ret.lineTo (r.getRight(), ctr.y);
            ret.startNewSubPath (ctr.x, r.getY()); ret.lineTo (ctr.x, r.getBottom());
            glow (ret, juce::Colour (190, 24, 36).withAlpha (0.55f), 1.3f * s);
        }
        g.setColour (holo.withAlpha (installed ? 0.20f : 0.06f)); g.fillRect (face);
        juce::Path mesh;
        for (int k = 1; k < 8; ++k) { float x = bx + bw * k / 8.0f; mesh.startNewSubPath (x, by); mesh.lineTo (x, by + bh); }
        for (int k = 1; k < 3; ++k) { float y = by + bh * k / 3.0f; mesh.startNewSubPath (bx, y); mesh.lineTo (bx + bw, y); }
        g.setColour (holo.withAlpha (installed ? 0.22f : 0.12f)); g.strokePath (mesh, juce::PathStrokeType (1.0f * s));
        juce::Path body;
        body.addRectangle (face);
        body.startNewSubPath (bx, by + bh); body.lineTo (bx, by + bh + depth); body.lineTo (bx + bw, by + bh + depth); body.lineTo (bx + bw, by + bh);
        body.startNewSubPath (bx, by + bh * 0.32f);
        body.addCentredArc (bx, by + bh * 0.5f, bh * 0.18f, bh * 0.18f, 0.0f, 0.0f, juce::MathConstants<float>::pi, false);
        body.addEllipse (bx + bh * 0.32f, by + bh * 0.72f, bh * 0.1f, bh * 0.1f);
        glow (body, holo, (installed ? 2.4f : 1.7f) * s);
        const int np = 12;
        const float pitch = bw / np, pwid = pitch * 0.42f;
        for (int k = 0; k < np; ++k)
        {
            const float px = bx + pitch * (k + 0.5f) - pwid / 2;
            juce::Path leg;
            leg.startNewSubPath (px, by + bh + depth);
            leg.lineTo (px, by + bh + depth + bh * 0.20f); leg.lineTo (px + pwid * 0.3f, by + bh + depth + bh * 0.42f);
            leg.lineTo (px + pwid * 0.7f, by + bh + depth + bh * 0.42f); leg.lineTo (px + pwid, by + bh + depth + bh * 0.20f);
            leg.lineTo (px + pwid, by + bh + depth); leg.closeSubPath();
            g.setColour (pin.withAlpha (0.85f)); g.fillPath (leg);
            g.setColour (holo.withAlpha (0.25f)); g.strokePath (leg, juce::PathStrokeType (3.0f * s));
            juce::Rectangle<float> back (px + pwid * 0.1f, by - bh * 0.13f, pwid * 0.8f, bh * 0.13f);
            g.setColour (pin.withAlpha (0.55f)); g.fillRect (back);
        }
        const juce::Colour ink = installed ? juce::Colour (255, 120, 126) : juce::Colour (240, 48, 58);
        juce::String nm (nameIn);
        float fs = juce::jmin (38 * s, bh * 0.36f);
        g.setFont (juce::Font (juce::FontOptions (mono).withHeight (fs)));
        while (fs > 14 * s && juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), nm) > bw - bh * 0.6f)
        { fs -= 1.0f * s; g.setFont (juce::Font (juce::FontOptions (mono).withHeight (fs))); }
        const auto tr = face.withTrimmedLeft (bh * 0.3f);
        g.setColour (ink.withAlpha (0.25f)); g.drawText (nm, tr.translated (0, -bh * 0.1f).expanded (2, 0), juce::Justification::centred, false);
        g.setColour (ink); g.drawText (nm, tr.translated (0, -bh * 0.1f), juce::Justification::centred, false);
        g.setFont (juce::Font (juce::FontOptions (mono).withHeight (juce::jmin (23 * s, bh * 0.22f))));
        g.setColour (ink.withAlpha (0.85f));
        g.drawText (line2 + "   " + count, tr.withTrimmedTop (bh * 0.55f), juce::Justification::centred, false);
        g.setFont (juce::Font (juce::FontOptions (mono).withHeight (juce::jmin (22 * s, r.getHeight() * 0.1f))));
        if (installed) { g.setColour (juce::Colour (255, 70, 78)); g.drawText ("INSTALLED", juce::Rectangle<float> (bx, r.getY(), bw * 0.5f, by - bh * 0.15f - r.getY()), juce::Justification::bottomLeft, false); }
        if (factory)   { g.setColour (dim.brighter (0.6f)); g.drawText ("FACTORY", juce::Rectangle<float> (bx + bw * 0.5f, r.getY(), bw * 0.5f, by - bh * 0.15f - r.getY()), juce::Justification::bottomRight, false); }
    }

    void clickProms (juce::Point<float> pos)
    {
        const int year = proc.currentYear();
        if (selSlot >= 0 && resetHit.contains (pos)) { proc.resetChip (year, selSlot); audition(); repaint(); return; }
        if (resetAllHit.contains (pos)) { proc.resetAllChips (year); repaint(); return; }
        if (kitRowHit.contains (pos)) { selSlot = -1; promScroll = 0; repaint(); return; }
        for (int v = 0; v < kd::kNumSlots; ++v) if (slotHit[v].contains (pos)) { if (selSlot != v) promScroll = 0; selSlot = v; repaint(); return; }
        for (auto& [k, cell] : kitHit)
            if (cell.contains (pos)) { proc.installKit (year, k); if (! proc.playing.load()) proc.triggerPad (kd::SNARE, 2); repaint(); return; }
        for (auto& [chip, cell] : chipHit)
            if (gridRect.contains (pos) && cell.contains (pos)) { proc.installChip (year, selSlot, chip); audition(); repaint(); return; }
    }
    void audition()
    {
        if (selSlot >= 0 && ! proc.playing.load()) proc.triggerPad (selSlot, 2, selSlot == kd::HIHAT);
    }

    void showNameBox() { layoutNameBox(); nameBox.setVisible (true); nameBox.grabKeyboardFocus(); nameBox.selectAll(); }
    void layoutNameBox()
    {
        if (glass.isEmpty()) return;
        nameBox.setBounds (juce::Rectangle<float> (glass.getX() + 560 * s, glass.getY() + 222 * s, 1100 * s, 64 * s).toNearestInt());
        nameBox.setFont (juce::Font (juce::FontOptions (mono).withHeight (34 * s)));
        nameBox.setIndents ((int) (14 * s), 0);
        nameBox.applyFontToAllText (juce::Font (juce::FontOptions (mono).withHeight (34 * s)));
    }
    void commitName()
    {
        const auto t = nameBox.getText().trim();
        if (nameMode == Save && selUser > 0) proc.saveUserPreset (selUser, t);
        else if (nameMode == Rename && selUser > 0) proc.renameUserPreset (selUser, t);
        nameMode = None; nameBox.setVisible (false);
        refreshUser(); repaint();
    }
    void refreshUser()
    {
        userNames.clear(); userInfo.clear();
        for (int i = 1; i <= 99; ++i) { auto v = proc.userPresetInfo (i); userInfo.add (v); userNames.add (v.isObject() ? v["name"].toString() : juce::String()); }
    }
    juce::Rectangle<float> windowRect() const
    {
        auto b = getLocalBounds().toFloat();
        return b.withSizeKeepingCentre (b.getWidth() * 0.83f, b.getHeight() * 0.78f);
    }

    KnightDrumProcessor& proc;
    juce::Typeface::Ptr mono;
    std::function<void()> close;
    Tab tab;
    float s = 1.0f;
    juce::Rectangle<float> glass, colRect[3], closeHit, tabHit[4], outMasterHit[15], outOwnHit[15], allMasterHit, allOwnHit, saveHit, renameHit, deleteHit, resetHit, resetAllHit;
    juce::Rectangle<float> slotHit[kd::kNumSlots];
    std::vector<std::pair<int, juce::Rectangle<float>>> chipHit, kitHit, groupHit;
    juce::Rectangle<float> kitRowHit, gridRect;
    float promScroll = 0, contentH = 0, promDragStart = 0;
    bool promDrag = false;
    int selSlot = kd::SNARE, selGroup = kd::G_MACHINES;
    float scroll[3] {}, userScroll = 0;
    int visibleRows = 18, dragCol = -1, selUser = -1, confirmDelete = -1;
    float rowH = 20, rowTop = 0, dragScroll = 0;
    juce::Point<float> downPos;
    bool dragged = false;
    NameMode nameMode = None;
    juce::TextEditor nameBox;
    juce::StringArray userNames;
    juce::Array<juce::var> userInfo;
};
