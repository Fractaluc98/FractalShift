#pragma once
// FractalShift - custom controls. One consistent behaviour everywhere:
//   drag up/down, Shift = fine, double-click or Ctrl/Cmd-click = default,
//   mouse wheel works on every knob and menu, right-click = menu,
//   value appears while dragging, hover text goes to the info bar.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "Params.h"

namespace ui
{
namespace col
{
    const juce::Colour bg       { 0xff0a0c11 };
    const juce::Colour panel    { 0xff121620 };
    const juce::Colour panelHi  { 0xff181d2a };
    const juce::Colour border   { 0xff232a3b };
    const juce::Colour text     { 0xffd3dae8 };
    const juce::Colour textDim  { 0xff6b7489 };
    const juce::Colour up       { 0xff35e3cf };   // rising chunks
    const juce::Colour down     { 0xffff5aa8 };   // falling chunks
    const juce::Colour flat     { 0xffa58bff };   // repeats at same pitch
    const juce::Colour live     { 0xffeef3ff };
    const juce::Colour hot      { 0xffffb547 };   // playing / active
}

inline juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

inline void drawPanel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title)
{
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    if (title.isNotEmpty())
    {
        g.setColour (col::textDim);
        g.setFont (font (11.0f, true));
        g.drawText (title, r.reduced (14.0f, 0).withHeight (28.0f), juce::Justification::centredLeft);
    }
}

// Shared hook so every gesture starts a fresh undo step.
struct GestureHook { std::function<void()> onGestureStart; };

// ============================================================ Knob
class Knob : public juce::Component, private juce::Timer
{
public:
    Knob (juce::RangedAudioParameter& p, const juce::String& labelText, GestureHook& hook, bool bipolar = false)
        : param (p), label (labelText), gestures (hook), isBipolar (bipolar),
          attachment (p, [this] (float) { repaint(); }, nullptr)
    {
        attachment.sendInitialUpdate();
        setRepaintsOnMouseActivity (true);
    }

    bool alwaysShowValue = false;
    std::function<bool()> isDimmed;

    void paint (juce::Graphics& g) override
    {
        const bool dim = isDimmed && isDimmed();
        auto r = getLocalBounds().toFloat();
        auto textArea = r.removeFromBottom (30.0f);
        const float size = juce::jmin (r.getWidth(), r.getHeight()) - 4.0f;
        auto knob = juce::Rectangle<float> (size, size).withCentre (r.getCentre());
        const auto c = knob.getCentre();
        const float rad = size * 0.5f;
        const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
        const float v = param.getValue();
        const float av = a0 + v * (a1 - a0);
        const auto accent = dim ? col::textDim : (hoverOrDrag() ? col::hot : col::up);

        // track
        juce::Path track; track.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, a0, a1, true);
        g.setColour (col::border.brighter (0.15f));
        g.strokePath (track, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        // value arc
        const float from = isBipolar ? (a0 + a1) * 0.5f : a0;
        if (std::abs (av - from) > 0.001f)
        {
            juce::Path arc; arc.addCentredArc (c.x, c.y, rad - 3, rad - 3, 0, juce::jmin (from, av), juce::jmax (from, av), true);
            g.setColour (accent.withAlpha (0.25f));
            g.strokePath (arc, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (accent);
            g.strokePath (arc, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        // body
        auto body = knob.reduced (size * 0.2f);
        g.setGradientFill (juce::ColourGradient (col::panelHi.brighter (0.25f), body.getX(), body.getY(),
                                                 col::bg, body.getRight(), body.getBottom(), false));
        g.fillEllipse (body);
        g.setColour (col::border.brighter (0.3f));
        g.drawEllipse (body, 1.0f);
        // pointer
        const float pr = body.getWidth() * 0.5f;
        const juce::Point<float> p1 (c.x + std::sin (av) * pr * 0.35f, c.y - std::cos (av) * pr * 0.35f);
        const juce::Point<float> p2 (c.x + std::sin (av) * pr * 0.85f, c.y - std::cos (av) * pr * 0.85f);
        g.setColour (dim ? col::textDim : col::text);
        g.drawLine ({ p1, p2 }, 2.2f);

        // label / value
        g.setFont (font (11.5f, true));
        g.setColour (dim ? col::textDim.withAlpha (0.6f) : col::textDim.brighter (0.4f));
        g.drawText (label.toUpperCase(), textArea.removeFromTop (15.0f), juce::Justification::centred);
        if (alwaysShowValue || dragging || wheelShow > 0)
        {
            g.setFont (font (11.5f));
            g.setColour (dragging || wheelShow > 0 ? col::hot : col::text);
            g.drawText (param.getCurrentValueAsText(), textArea, juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu()) { showMenu(); return; }
        if (e.mods.isCommandDown() || e.mods.isCtrlDown()) { resetToDefault(); return; }
        begin();
        dragging = true;
        lastY = e.position.y;
        accum = param.getValue();
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging) return;
        const float sens = e.mods.isShiftDown() ? 1200.0f : 220.0f;   // pixels for full range
        accum = juce::jlimit (0.0f, 1.0f, accum + (lastY - e.position.y) / sens);
        lastY = e.position.y;
        setNorm (accum);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (dragging) { dragging = false; end(); repaint(); }
    }

    void mouseDoubleClick (const juce::MouseEvent&) override { resetToDefault(); }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const int steps = param.getNumSteps();
        const bool discrete = steps > 1 && steps < 200;
        float delta = (w.deltaY != 0 ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
        if (delta == 0) return;
        float nv;
        if (discrete) nv = param.getValue() + (delta > 0 ? 1.0f : -1.0f) / (float) (steps - 1);
        else          nv = param.getValue() + delta * (e.mods.isShiftDown() ? 0.01f : 0.06f);
        begin(); setNorm (juce::jlimit (0.0f, 1.0f, nv)); end();
        wheelShow = 25; startTimerHz (30);
    }

private:
    bool hoverOrDrag() const { return dragging || isMouseOver(); }
    void begin() { if (gestures.onGestureStart) gestures.onGestureStart(); param.beginChangeGesture(); }
    void end()   { param.endChangeGesture(); }
    void setNorm (float n)
    {
        const float snapped = param.convertTo0to1 (param.convertFrom0to1 (n));
        if (snapped != param.getValue()) param.setValueNotifyingHost (snapped);
        repaint();
    }
    void resetToDefault() { begin(); param.setValueNotifyingHost (param.getDefaultValue()); end(); repaint(); }
    void timerCallback() override { if (--wheelShow <= 0) { stopTimer(); repaint(); } }

    void showMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader (param.getName (40) + ": " + param.getCurrentValueAsText());
        m.addItem (1, "Reset to default");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                         [safe = juce::Component::SafePointer<Knob> (this)] (int r) { if (safe && r == 1) safe->resetToDefault(); });
    }

    juce::RangedAudioParameter& param;
    juce::String label;
    GestureHook& gestures;
    bool isBipolar;
    juce::ParameterAttachment attachment;
    bool dragging = false;
    float lastY = 0, accum = 0;
    int wheelShow = 0;
};

// ============================================================ ChoiceBox  ( < value > )
class ChoiceBox : public juce::Component
{
public:
    ChoiceBox (juce::RangedAudioParameter& p, const juce::String& title, GestureHook& hook)
        : param (p), caption (title), gestures (hook), attachment (p, [this] (float) { repaint(); }, nullptr)
    {
        attachment.sendInitialUpdate();
        setRepaintsOnMouseActivity (true);
    }

    std::function<bool()> isDimmed;

    void paint (juce::Graphics& g) override
    {
        const bool dim = isDimmed && isDimmed();
        auto r = getLocalBounds().toFloat();
        if (caption.isNotEmpty())
        {
            g.setFont (font (10.5f, true));
            g.setColour (col::textDim);
            g.drawText (caption.toUpperCase(), r.removeFromTop (14.0f), juce::Justification::centredLeft);
            r.removeFromTop (2.0f);
        }
        g.setColour (isMouseOver() ? col::panelHi.brighter (0.08f) : col::panelHi);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (isMouseOver() ? col::hot.withAlpha (0.6f) : col::border.brighter (0.2f));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);

        auto arrows = [&] (juce::Rectangle<float> a, bool left)
        {
            juce::Path t;
            const auto c = a.getCentre();
            if (left) t.addTriangle (c.x + 3, c.y - 4.5f, c.x + 3, c.y + 4.5f, c.x - 3, c.y);
            else      t.addTriangle (c.x - 3, c.y - 4.5f, c.x - 3, c.y + 4.5f, c.x + 3, c.y);
            g.setColour (col::textDim.brighter (0.2f));
            g.fillPath (t);
        };
        arrows (r.withWidth (20.0f), true);
        arrows (r.withLeft (r.getRight() - 20.0f), false);
        g.setColour (dim ? col::textDim : col::text);
        g.setFont (font (13.0f, true));
        g.drawText (param.getCurrentValueAsText(), r.reduced (20.0f, 0), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto r = getLocalBounds();
        if (caption.isNotEmpty()) r.removeFromTop (16);
        if (e.x < r.getX() + 22)            step (-1);
        else if (e.x > r.getRight() - 22)   step (1);
        else                                showMenu();
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const float d = (w.deltaY != 0 ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
        if (d != 0) step (d > 0 ? -1 : 1);   // wheel up = previous entry, like scrolling a list
    }

private:
    int count() const { return juce::jmax (2, param.getNumSteps()); }
    int index() const { return juce::roundToInt (param.getValue() * (float) (count() - 1)); }
    void set (int i)
    {
        i = juce::jlimit (0, count() - 1, i);
        if (gestures.onGestureStart) gestures.onGestureStart();
        param.beginChangeGesture();
        param.setValueNotifyingHost ((float) i / (float) (count() - 1));
        param.endChangeGesture();
    }
    void step (int d) { set (index() + d); }
    void showMenu()
    {
        juce::PopupMenu m;
        const int cur = index();
        for (int i = 0; i < count(); ++i)
            m.addItem (i + 1, param.getText ((float) i / (float) (count() - 1), 40), true, i == cur);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                         [safe = juce::Component::SafePointer<ChoiceBox> (this)] (int r) { if (safe && r > 0) safe->set (r - 1); });
    }

    juce::RangedAudioParameter& param;
    juce::String caption;
    GestureHook& gestures;
    juce::ParameterAttachment attachment;
};

// ============================================================ Segmented switch
class Segmented : public juce::Component
{
public:
    Segmented (juce::RangedAudioParameter& p, GestureHook& hook)
        : param (p), gestures (hook), attachment (p, [this] (float) { repaint(); }, nullptr)
    {
        attachment.sendInitialUpdate();
        setRepaintsOnMouseActivity (true);
    }

    std::function<bool()> isDimmed;

    void paint (juce::Graphics& g) override
    {
        const bool dim = isDimmed && isDimmed();
        const int n = count();
        auto r = getLocalBounds().toFloat();
        g.setColour (col::bg);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (col::border.brighter (0.2f));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        const float w = r.getWidth() / (float) n;
        const int cur = index();
        for (int i = 0; i < n; ++i)
        {
            auto cell = juce::Rectangle<float> (r.getX() + i * w, r.getY(), w, r.getHeight()).reduced (2.0f);
            if (i == cur)
            {
                g.setColour ((dim ? col::textDim : col::up).withAlpha (0.18f));
                g.fillRoundedRectangle (cell, 4.0f);
                g.setColour (dim ? col::textDim : col::up);
                g.drawRoundedRectangle (cell, 4.0f, 1.0f);
            }
            g.setColour (i == cur ? (dim ? col::textDim : col::text) : col::textDim);
            g.setFont (font (n > 2 ? 10.5f : 11.5f, i == cur));
            g.drawFittedText (param.getText ((float) i / (float) (n - 1), 20).toUpperCase(), cell.toNearestInt(), juce::Justification::centred, 1, 0.75f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        set (juce::jlimit (0, count() - 1, (int) (e.position.x / ((float) getWidth() / (float) count()))));
    }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        const float d = (w.deltaY != 0 ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
        if (d != 0) set (juce::jlimit (0, count() - 1, index() + (d > 0 ? -1 : 1)));
    }

private:
    int count() const { return juce::jmax (2, param.getNumSteps()); }
    int index() const { return juce::roundToInt (param.getValue() * (float) (count() - 1)); }
    void set (int i)
    {
        if (i == index()) return;
        if (gestures.onGestureStart) gestures.onGestureStart();
        param.beginChangeGesture();
        param.setValueNotifyingHost ((float) i / (float) (count() - 1));
        param.endChangeGesture();
    }
    juce::RangedAudioParameter& param;
    GestureHook& gestures;
    juce::ParameterAttachment attachment;
};

// ============================================================ Hold pad
class HoldPad : public juce::Component, private juce::Timer
{
public:
    HoldPad (juce::RangedAudioParameter& p, std::function<bool()> activeFn)
        : param (p), active (std::move (activeFn)), attachment (p, [this] (float) { repaint(); }, nullptr)
    {
        attachment.sendInitialUpdate();
        startTimerHz (30);
    }

    std::function<bool()> isDimmed;

    void paint (juce::Graphics& g) override
    {
        const bool on = active();
        const bool dim = isDimmed && isDimmed();
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        if (on)
        {
            g.setColour (col::hot.withAlpha (0.25f));
            g.fillRoundedRectangle (r.expanded (1.0f), 9.0f);
        }
        g.setGradientFill (juce::ColourGradient (on ? col::hot.withAlpha (0.9f) : col::panelHi.brighter (0.15f), r.getX(), r.getY(),
                                                 on ? col::hot.darker (0.6f) : col::bg, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r.reduced (3.0f), 7.0f);
        // Trigger = Hold and nothing held: the pad pulses, so it is clear the plugin waits for it
        const bool waiting = ! on && ! dim;
        const float pulse = waiting ? 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.006f) : 0.0f;
        g.setColour (on ? col::hot : (waiting ? col::hot.withAlpha (0.35f + 0.6f * pulse) : col::border.brighter (0.3f)));
        g.drawRoundedRectangle (r.reduced (3.0f), 7.0f, waiting ? 2.0f : 1.2f);
        g.setColour (on ? col::bg : (dim ? col::textDim : col::text));
        g.setFont (font (14.0f, true));
        g.drawText (latched ? "LATCHED" : "HOLD", r.withTrimmedBottom (waiting ? 14.0f : 0.0f), juce::Justification::centred);
        if (waiting)
        {
            g.setFont (font (9.5f, true));
            g.setColour (col::hot.withAlpha (0.6f + 0.4f * pulse));
            g.drawText ("PRESS TO PLAY", r.withTrimmedTop (r.getHeight() * 0.55f), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isShiftDown()) { latched = ! latched; setOn (latched); return; }
        latched = false;
        setOn (true);
    }
    void mouseUp (const juce::MouseEvent&) override { if (! latched) setOn (false); }

private:
    void setOn (bool b)
    {
        param.beginChangeGesture();
        param.setValueNotifyingHost (b ? 1.0f : 0.0f);
        param.endChangeGesture();
        repaint();
    }
    void timerCallback() override
    {
        const bool now = active();
        if (now != lastActive) { lastActive = now; repaint(); }
        else if (! now && ! (isDimmed && isDimmed())) repaint();   // keep the pulse moving
    }
    juce::RangedAudioParameter& param;
    std::function<bool()> active;
    juce::ParameterAttachment attachment;
    bool latched = false, lastActive = false;
};

// ============================================================ Level meter
class Meter : public juce::Component
{
public:
    void push (float l, float r)
    {
        for (int i = 0; i < 2; ++i)
        {
            const float v = i == 0 ? l : r;
            level[i] = juce::jmax (v, level[i] * 0.86f);
            if (v >= hold[i]) { hold[i] = v; holdTime[i] = 45; }
            else if (--holdTime[i] <= 0) hold[i] *= 0.95f;
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const float w = (r.getWidth() - 2.0f) * 0.5f;
        auto toY = [&] (float lin)
        {
            const float db = juce::Decibels::gainToDecibels (lin, -60.0f);
            return r.getBottom() - juce::jmap (juce::jlimit (-48.0f, 6.0f, db), -48.0f, 6.0f, 0.0f, r.getHeight());
        };
        for (int i = 0; i < 2; ++i)
        {
            auto bar = juce::Rectangle<float> (r.getX() + i * (w + 2.0f), r.getY(), w, r.getHeight());
            g.setColour (col::bg);
            g.fillRoundedRectangle (bar, 2.0f);
            const float y = toY (level[i]);
            juce::ColourGradient grad (col::up, 0, r.getBottom(), juce::Colours::red, 0, r.getY(), false);
            grad.addColour (0.8, col::hot);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (bar.withTop (y), 2.0f);
            g.setColour (hold[i] > 1.0f ? juce::Colours::red : col::text);
            g.fillRect (bar.getX(), toY (hold[i]), w, 1.5f);
        }
        g.setColour (col::textDim.withAlpha (0.6f));
        g.fillRect (r.getX(), toY (1.0f), r.getWidth(), 1.0f);   // 0 dB mark
    }

private:
    float level[2] {}, hold[2] {};
    int holdTime[2] {};
};
} // namespace ui
