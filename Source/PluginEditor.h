#pragma once
#include "PluginProcessor.h"
#include "UI.h"

// Live staircase of the cascade: x = time, y = pitch.
class StairDisplay : public juce::Component
{
public:
    explicit StairDisplay (FractalShiftProcessor& p) : proc (p) {}
    void paint (juce::Graphics& g) override;
private:
    void paintStep (juce::Graphics& g, juce::Rectangle<float> r);
    FractalShiftProcessor& proc;
    fs::Plan plan;
    int lastOnsets = 0;
    juce::uint32 onsetTime = 0;
};

class PresetBar : public juce::Component
{
public:
    explicit PresetBar (FractalShiftProcessor& p) : proc (p) { setRepaintsOnMouseActivity (true); }
    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override;
private:
    void showMenu();
    void askSave();
    FractalShiftProcessor& proc;
};

class SmallButton : public juce::Component
{
public:
    SmallButton (juce::String t, std::function<void()> f) : text (std::move (t)), onClick (std::move (f)) { setRepaintsOnMouseActivity (true); }
    std::function<bool()> isLit;
    std::function<bool()> isEnabledFn;
    void paint (juce::Graphics& g) override
    {
        const bool lit = isLit && isLit();
        const bool en = ! isEnabledFn || isEnabledFn();
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (lit ? ui::col::up.withAlpha (0.18f) : (isMouseOver() && en ? ui::col::panelHi.brighter (0.1f) : ui::col::panelHi));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (lit ? ui::col::up : (isMouseOver() && en ? ui::col::hot.withAlpha (0.6f) : ui::col::border.brighter (0.2f)));
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
        g.setColour (en ? ui::col::text : ui::col::textDim.withAlpha (0.5f));
        g.setFont (ui::font (12.0f, true));
        g.drawText (text, r, juce::Justification::centred);
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if ((! isEnabledFn || isEnabledFn()) && getLocalBounds().contains (e.getPosition()) && onClick) onClick();
    }
    juce::String text;
private:
    std::function<void()> onClick;
};

class FractalShiftEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit FractalShiftEditor (FractalShiftProcessor&);
    ~FractalShiftEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseW = 1000, baseH = 620;

private:
    void timerCallback() override;
    juce::RangedAudioParameter& prm (const char* id) { return *proc.apvts.getParameter (id); }
    bool choiceIs (const char* id, int v) { return (int) proc.apvts.getRawParameterValue (id)->load() == v; }

    FractalShiftProcessor& proc;
    ui::GestureHook hook;

    struct Content : public juce::Component
    {
        std::function<void (juce::Graphics&)> painter;
        void paint (juce::Graphics& g) override { if (painter) painter (g); }
    } content;

    StairDisplay display { proc };
    PresetBar presetBar { proc };
    SmallButton undoBtn, redoBtn, abBtn, initBtn, resetBtn;

    ui::ChoiceBox grid, scale, range, loopBox, resetBox, rollEvery, rollLen, rollFrom, rollTo, detectBox;
    ui::Segmented mode, rangeMode, trigger, rollShape;
    ui::Knob pitch, fine, chunks, fade, decay, drift, spread, chance, mix, output, sens, rollPitch, rollBuild;
    ui::HoldPad hold;
    ui::Meter meter;

    juce::String info;
    int lastPresetVersion = -1;
    int lastModeShown = -1;
    void updateModeVisibility();
};
