#include "PluginEditor.h"

using namespace ui;

// ============================================================ StairDisplay
void StairDisplay::paintStep (juce::Graphics& g, juce::Rectangle<float> r)
{
    const auto s = proc.currentSettings();
    auto& apv = proc.apvts;
    const int loopIdx = (int) apv.getRawParameterValue (fs::id::loopBars)->load();
    const int resetN = fs::resetCountFor ((int) apv.getRawParameterValue (fs::id::resetCount)->load());
    const int cur = proc.stepEngine.uiStep.load();
    const int onsets = proc.stepEngine.uiOnsets.load();
    if (onsets != lastOnsets) { lastOnsets = onsets; onsetTime = juce::Time::getMillisecondCounter(); }
    const bool flash = juce::Time::getMillisecondCounter() - onsetTime < 120;

    const bool scaled = fs::scales()[(size_t) s.scale].size > 0;
    auto head = r.reduced (16.0f, 10.0f).removeFromTop (22.0f);
    juce::String stepTxt = (s.pitch > 0 ? "+" : "") + juce::String (s.pitch) + (scaled ? " deg" : " st");
    if (! scaled && std::abs (s.fine) >= 1.0f) stepTxt << " " << (s.fine > 0 ? "+" : "") << juce::roundToInt (s.fine) << " ct";
    g.setFont (font (15.0f, true));
    g.setColour (col::text);
    g.drawText (stepTxt + " per snippet", head, juce::Justification::centredLeft);
    // onset LED
    auto led = juce::Rectangle<float> (10.0f, 10.0f).withCentre ({ head.getX() + 230.0f, head.getCentreY() });
    g.setColour (flash ? col::hot : col::border.brighter (0.3f));
    g.fillEllipse (led);
    g.setFont (font (11.0f, true));
    g.setColour (col::textDim);
    g.drawText ("SNIPPET", led.translated (14.0f, -2.0f).withWidth (70.0f).withHeight (14.0f), juce::Justification::centredLeft);

    juce::String right = "STEP  |  " + fs::detectNames()[juce::jlimit (0, 4, (int) apv.getRawParameterValue (fs::id::stepDetect)->load())];
    if (scaled) right << "  |  " << fs::scales()[(size_t) s.scale].name;
    right << "  |  Loop " << fs::loopNames()[loopIdx] << "  |  Reset " << (resetN > 0 ? juce::String (resetN) : juce::String ("Off"));
    right << "  |  Snippet " << (cur < 0 ? juce::String ("-") : juce::String (cur + 1));
    g.setFont (font (12.0f));
    g.drawText (right, head, juce::Justification::centredRight);

    auto area = r.reduced (16.0f).withTrimmedTop (34.0f).withTrimmedLeft (34.0f).withTrimmedBottom (16.0f);
    const int n = juce::jlimit (4, 32, resetN > 0 ? resetN : juce::jmax (16, cur + 1));
    float lo = 0, hi = 0;
    std::vector<float> st ((size_t) n);
    for (int k = 0; k < n; ++k) { st[(size_t) k] = k == 0 ? 0.0f : fs::semisForChunk (s, k); lo = juce::jmin (lo, st[(size_t) k]); hi = juce::jmax (hi, st[(size_t) k]); }
    if (hi - lo < 12.0f) { const float mid = (hi + lo) * 0.5f; lo = juce::jmin (lo, mid - 6.0f); hi = juce::jmax (hi, mid + 6.0f); }
    const float pad = (hi - lo) * 0.08f; lo -= pad; hi += pad;
    auto yOf = [&] (float v) { return area.getBottom() - (v - lo) / (hi - lo) * area.getHeight(); };
    const int stepLines = (hi - lo) > 60 ? 24 : 12;
    g.setFont (font (10.5f));
    for (int v = (int) std::ceil (lo / stepLines) * stepLines; v <= hi; v += stepLines)
    {
        const float y = yOf ((float) v);
        g.setColour (v == 0 ? col::border.brighter (0.6f) : col::border.withAlpha (0.5f));
        g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
        g.setColour (col::textDim);
        g.drawText ((v > 0 ? "+" : "") + juce::String (v), juce::Rectangle<float> (area.getX() - 34.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredRight);
    }
    const float w = area.getWidth() / (float) n;
    const int shown = cur < 0 ? -1 : cur % n;
    for (int k = 0; k < n; ++k)
    {
        const float x = area.getX() + k * w;
        const float y = yOf (st[(size_t) k]);
        auto bar = juce::Rectangle<float> (x + 2.0f, y - 6.0f, w - 4.0f, 12.0f);
        auto colour = k == 0 ? col::live : (st[(size_t) k] > 0.01f ? col::up : (st[(size_t) k] < -0.01f ? col::down : col::flat));
        float alpha = k <= shown ? 1.0f : 0.35f;
        if (k == shown)
        {
            g.setColour (col::hot.withAlpha (flash ? 0.45f : 0.25f));
            g.fillRoundedRectangle (bar.expanded (3.0f), 5.0f);
            colour = col::hot;
        }
        g.setColour (colour.withAlpha (alpha));
        g.fillRoundedRectangle (bar, 3.0f);
        g.setColour (col::border.withAlpha (0.5f));
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
        if (w > 26.0f)
        {
            g.setFont (font (10.5f, true));
            g.setColour (k == shown ? col::hot : col::textDim.brighter (0.3f));
            const juce::String t = k == 0 ? juce::String ("ORIG") : (st[(size_t) k] > 0 ? "+" : "") + juce::String (st[(size_t) k], 0);
            g.drawText (t, bar.translated (0, -16.0f).withHeight (13.0f), juce::Justification::centred);
            g.setColour (col::textDim.withAlpha (0.6f));
            g.drawText (juce::String (k + 1), juce::Rectangle<float> (x, area.getBottom() + 2.0f, w, 13.0f), juce::Justification::centred);
        }
    }
}

void StairDisplay::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (col::panel);
    g.fillRoundedRectangle (r, 8.0f);
    g.setColour (col::border);
    g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.0f);
    if (proc.isStepMode()) { paintStep (g, r); return; }

    const auto s = proc.currentSettings();
    const double sr = proc.getEngineSampleRate() > 0 ? proc.getEngineSampleRate() : 48000.0;
    const double bpm = juce::jmax (20.0f, proc.engine.uiBpm.load());
    const double beatSamples = 60.0 / bpm * sr;
    const bool roll = s.mode == 3;
    double slice = fs::gridBeats (s.grid) * beatSamples;
    if (roll) { fs::computeRollPlan (s, beatSamples, sr, plan); slice = fs::rollFromBeats (s.rollFrom) * beatSamples; }
    else fs::computePlan (s, slice, 16.0 * beatSamples, sr, plan);

    // header text
    auto head = r.reduced (16.0f, 10.0f).removeFromTop (22.0f);
    const bool scaled = fs::scales()[(size_t) s.scale].size > 0;
    juce::String stepTxt = (s.pitch > 0 ? "+" : "") + juce::String (s.pitch) + (scaled ? " deg" : " st");
    if (! scaled && std::abs (s.fine) >= 1.0f) stepTxt << " " << (s.fine > 0 ? "+" : "") << juce::roundToInt (s.fine) << " ct";
    g.setFont (font (15.0f, true));
    g.setColour (col::text);
    if (roll)
        g.drawText ("ROLL  " + juce::String (s.rollPitch > 0 ? "+" : "") + juce::String (s.rollPitch, 1) + " st over " + fs::rollLenNames()[s.rollLen]
                    + "   " + fs::rollFromNames()[s.rollFrom] + " > " + fs::rollToNames()[s.rollTo] + "   (" + juce::String (plan.count) + " hits)", head, juce::Justification::centredLeft);
    else
        g.drawText (stepTxt + "   x " + juce::String (s.chunks) + (s.chunks == 1 ? " chunk" : " chunks"), head, juce::Justification::centredLeft);
    g.setFont (font (12.0f));
    g.setColour (col::textDim);
    juce::String right = roll ? juce::String ("Every ") + fs::loopNames()[juce::jlimit (0, 7, (int) proc.apvts.getRawParameterValue (fs::id::loopBars)->load())] + "  |  " + fs::rollShapeNames()[s.rollShape]
                              : fs::gridNames()[s.grid] + "  |  " + fs::modeNames()[s.mode];
    if (scaled) right << "  |  " << fs::scales()[(size_t) s.scale].name;
    right << "  |  " << juce::String (bpm, 1) << " BPM";
    g.drawText (right, head, juce::Justification::centredRight);

    // ROLL: say when the next roll comes, so it is clear the plugin is waiting and not broken
    if (roll)
    {
        const int trig = (int) proc.apvts.getRawParameterValue (fs::id::trigger)->load();
        juce::String when;
        if (proc.engine.uiChunk.load() >= 0) when = "ROLLING";
        else if (trig == 1) when = "Press HOLD (or play a MIDI note) to roll";
        else
        {
            const double ppq = proc.engine.uiPpq.load();
            const double rollBeats = fs::rollLenBeats (s.rollLen);
            const double period = s.loopBars > 0 ? 4.0 * s.loopBars : rollBeats;
            const double offset = s.loopBars > 0 ? period - juce::jmin (rollBeats, period) : 0.0;
            const double next = offset + std::ceil ((ppq - offset - 1.0e-6) / period) * period;
            when = juce::String (trig == 2 ? "Maybe next roll: bar " : "Next roll: bar ") + juce::String ((int) std::floor (next / 4.0 + 1.0e-6) + 1);
        }
        auto line = r.reduced (16.0f, 10.0f).withTrimmedTop (24.0f).removeFromTop (18.0f);
        g.setFont (font (12.0f, true));
        g.setColour (when == "ROLLING" ? col::hot : col::up);
        g.drawText (when, line, juce::Justification::centredRight);
    }

    auto area = r.reduced (16.0f).withTrimmedTop (34.0f).withTrimmedLeft (34.0f);
    if (plan.count == 0) return;

    // time axis: whole grids, at least two
    const double grids = juce::jmax (2.0, std::ceil (plan.total / slice - 1.0e-6));
    const double span = grids * slice;
    auto xOf = [&] (double t) { return area.getX() + (float) (t / span) * area.getWidth(); };

    float lo = 0, hi = 0;
    for (int k = 0; k < plan.count; ++k) { lo = juce::jmin (lo, plan.c[(size_t) k].semis); hi = juce::jmax (hi, plan.c[(size_t) k].semis); }
    if (hi - lo < 12.0f) { const float mid = (hi + lo) * 0.5f; lo = juce::jmin (lo, mid - 6.0f); hi = juce::jmax (hi, mid + 6.0f); }
    const float pad = (hi - lo) * 0.08f;
    lo -= pad; hi += pad;
    auto yOf = [&] (float st) { return area.getBottom() - (st - lo) / (hi - lo) * area.getHeight(); };

    // grid lines (beats per bar assumed 4)
    const double gridsPerBar = 4.0 / fs::gridBeats (s.grid);
    for (int i = 0; i <= (int) grids; ++i)
    {
        const bool bar = gridsPerBar >= 1.0 && std::fmod ((double) i, gridsPerBar) < 1.0e-6;
        g.setColour (bar ? col::border.brighter (0.4f) : col::border.withAlpha (0.6f));
        const float x = xOf (i * slice);
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
    }
    // pitch lines every octave (or every 12 steps when large)
    const int stepLines = (hi - lo) > 60 ? 24 : 12;
    g.setFont (font (10.5f));
    for (int st = (int) std::ceil (lo / stepLines) * stepLines; st <= hi; st += stepLines)
    {
        const float y = yOf ((float) st);
        g.setColour (st == 0 ? col::border.brighter (0.6f) : col::border.withAlpha (0.5f));
        g.drawHorizontalLine ((int) y, area.getX(), area.getRight());
        g.setColour (col::textDim);
        g.drawText ((st > 0 ? "+" : "") + juce::String (st), juce::Rectangle<float> (area.getX() - 34.0f, y - 7.0f, 30.0f, 14.0f), juce::Justification::centredRight);
    }

    const int playing = proc.engine.uiChunk.load();
    const float barH = juce::jlimit (5.0f, 12.0f, area.getHeight() / 24.0f);

    // staircase connectors
    juce::Path stairs;
    for (int k = 0; k < plan.count; ++k)
    {
        const auto& c = plan.c[(size_t) k];
        const float x0 = xOf (c.start), x1 = xOf (c.start + c.length), y = yOf (c.semis);
        if (k == 0) stairs.startNewSubPath (x0, y); else stairs.lineTo (x0, y);
        stairs.lineTo (x1, y);
    }
    g.setColour (col::textDim.withAlpha (0.35f));
    g.strokePath (stairs, juce::PathStrokeType (1.0f));

    for (int k = 0; k < plan.count; ++k)
    {
        const auto& c = plan.c[(size_t) k];
        const float x0 = xOf (c.start), x1 = juce::jmax (x0 + 1.5f, xOf (c.start + c.length) - 1.0f);
        const float y = yOf (c.semis);
        auto bar = juce::Rectangle<float> (x0, y - barH * 0.5f, x1 - x0, barH);
        auto colour = k == 0 ? col::live : (c.semis > 0.01f ? col::up : (c.semis < -0.01f ? col::down : col::flat));
        const float alpha = 0.3f + 0.7f * juce::jlimit (0.0f, 1.0f, c.gain);
        const bool isPlaying = k == playing;
        if (isPlaying)
        {
            g.setColour (col::hot.withAlpha (0.25f));
            g.fillRoundedRectangle (bar.expanded (3.0f), 5.0f);
            colour = col::hot;
        }
        g.setColour (colour.withAlpha (alpha * (c.lpHz > 0 ? juce::jmap (c.lpHz, 60.0f, 18000.0f, 0.45f, 1.0f) : 1.0f)));
        g.fillRoundedRectangle (bar, juce::jmin (3.0f, bar.getWidth() * 0.5f));
        if (std::abs (c.pan) > 0.01f && bar.getWidth() > 8.0f)
        {
            g.setColour (col::bg.withAlpha (0.8f));
            const float px = c.pan < 0 ? bar.getX() + 3.0f : bar.getRight() - 6.0f;
            g.fillEllipse (px, bar.getCentreY() - 1.5f, 3.0f, 3.0f);
        }
        if (bar.getWidth() > 30.0f)
        {
            g.setFont (font (10.5f, true));
            g.setColour (isPlaying ? col::hot : col::textDim.brighter (0.3f));
            const juce::String t = k == 0 ? juce::String ("LIVE")
                                          : (c.semis > 0 ? "+" : "") + juce::String (c.semis, std::abs (c.semis - std::round (c.semis)) > 0.01f ? 2 : 0);
            g.drawText (t, bar.translated (0, -barH - 4.0f).withHeight (13.0f), juce::Justification::centredLeft);
        }
    }

    if (playing >= 0)
    {
        const float x = xOf (proc.engine.uiCycleTime.load() * (slice / juce::jmax (1.0f, proc.engine.uiSlice.load())));
        g.setColour (col::hot.withAlpha (0.8f));
        g.drawVerticalLine ((int) x, area.getY(), area.getBottom());
    }

    if (plan.count < 2)
    {
        g.setColour (col::textDim);
        g.setFont (font (12.0f));
        g.drawText ("1 chunk = signal passes through unchanged", area, juce::Justification::centred);
    }
}

// ============================================================ PresetBar
void PresetBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (isMouseOver() ? col::panelHi.brighter (0.08f) : col::panelHi);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (isMouseOver() ? col::hot.withAlpha (0.6f) : col::border.brighter (0.2f));
    g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    auto tri = [&] (juce::Rectangle<float> a, bool left)
    {
        const auto c = a.getCentre();
        juce::Path t;
        if (left) t.addTriangle (c.x + 3, c.y - 5, c.x + 3, c.y + 5, c.x - 4, c.y);
        else      t.addTriangle (c.x - 3, c.y - 5, c.x - 3, c.y + 5, c.x + 4, c.y);
        g.setColour (col::textDim.brighter (0.3f));
        g.fillPath (t);
    };
    tri (r.withWidth (28.0f), true);
    tri (r.withLeft (r.getRight() - 28.0f), false);
    g.setColour (col::text);
    g.setFont (font (14.0f, true));
    g.drawText (proc.getPresetName(), r.reduced (30.0f, 0), juce::Justification::centred);
}

void PresetBar::mouseDown (const juce::MouseEvent& e)
{
    if (e.x < 30) proc.stepPreset (-1);
    else if (e.x > getWidth() - 30) proc.stepPreset (1);
    else showMenu();
}

void PresetBar::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const float d = (w.deltaY != 0 ? w.deltaY : w.deltaX) * (w.isReversed ? -1.0f : 1.0f);
    if (d != 0) proc.stepPreset (d > 0 ? -1 : 1);
}

void PresetBar::showMenu()
{
    juce::PopupMenu m;
    m.addItem (1, "Init");
    m.addSeparator();
    const auto& f = fs::factoryPresets();
    juce::StringArray cats;
    for (auto& d : f) cats.addIfNotAlreadyThere (d.category);
    for (auto& cat : cats)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < (int) f.size(); ++i)
            if (cat == f[(size_t) i].category)
                sub.addItem (100 + i, f[(size_t) i].name, true, proc.getPresetName() == f[(size_t) i].name);
        m.addSubMenu (cat, sub);
    }
    const auto users = proc.getUserPresets();
    juce::PopupMenu userMenu;
    for (int i = 0; i < users.size(); ++i)
        userMenu.addItem (1000 + i, users[i].getFileNameWithoutExtension());
    if (users.isEmpty()) userMenu.addItem (-1, "(no user presets yet)", false);
    m.addSeparator();
    m.addSubMenu ("User", userMenu);
    m.addSeparator();
    m.addItem (2, "Save As...");
    m.addItem (3, "Open Preset Folder");

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
        [safe = juce::Component::SafePointer<PresetBar> (this), users] (int r)
        {
            if (! safe || r == 0) return;
            auto& p = safe->proc;
            if (r == 1) p.initPreset();
            else if (r == 2) safe->askSave();
            else if (r == 3) { auto folder = FractalShiftProcessor::userPresetFolder(); folder.createDirectory(); folder.startAsProcess(); }
            else if (r >= 1000) p.loadUserPreset (users[r - 1000]);
            else if (r >= 100) p.loadFactory (r - 100);
        });
}

void PresetBar::askSave()
{
    auto* w = new juce::AlertWindow ("Save Preset", "Name for the new preset:", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.getPresetName() == "Init" ? "My Preset" : proc.getPresetName());
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create (
        [safe = juce::Component::SafePointer<PresetBar> (this), w] (int result)
        {
            if (safe && result == 1)
                if (! safe->proc.saveUserPreset (w->getTextEditorContents ("name")))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "FractalShift", "The preset could not be saved.");
        }), true);
}

// ============================================================ Editor
FractalShiftEditor::FractalShiftEditor (FractalShiftProcessor& p)
    : AudioProcessorEditor (p), proc (p),
      undoBtn ("UNDO", [this] { proc.undo.undo(); }),
      redoBtn ("REDO", [this] { proc.undo.redo(); }),
      abBtn ("A / B", [this] { proc.switchAB(); }),
      initBtn ("INIT", [this] { proc.initPreset(); }),
      resetBtn ("RESET", [this] { proc.stepEngine.requestReset(); }),
      grid (prm (fs::id::grid), "Grid", hook),
      scale (prm (fs::id::scale), "Scale Lock", hook),
      range (prm (fs::id::range), "Range", hook),
      loopBox (prm (fs::id::loopBars), "Loop Length", hook),
      resetBox (prm (fs::id::resetCount), "Reset After", hook),
      rollEvery (prm (fs::id::loopBars), "Every", hook),
      rollLen (prm (fs::id::rollLen), "Roll Length", hook),
      rollFrom (prm (fs::id::rollFrom), "From", hook),
      rollTo (prm (fs::id::rollTo), "To", hook),
      detectBox (prm (fs::id::stepDetect), "Snippets", hook),
      mode (prm (fs::id::mode), hook),
      rangeMode (prm (fs::id::rangeMode), hook),
      trigger (prm (fs::id::trigger), hook),
      rollShape (prm (fs::id::rollShape), hook),
      pitch (prm (fs::id::pitch), "Pitch", hook, true),
      fine (prm (fs::id::fine), "Fine", hook, true),
      chunks (prm (fs::id::chunks), "Chunks", hook),
      fade (prm (fs::id::fadeOut), "Fade Out", hook),
      decay (prm (fs::id::decay), "Decay", hook),
      drift (prm (fs::id::drift), "Drift", hook, true),
      spread (prm (fs::id::spread), "Ping-Pong", hook),
      chance (prm (fs::id::chance), "Chance", hook),
      mix (prm (fs::id::mix), "Mix", hook),
      output (prm (fs::id::output), "Output", hook, true),
      sens (prm (fs::id::sens), "Sensitivity", hook),
      rollPitch (prm (fs::id::rollPitch), "Roll Pitch", hook, true),
      rollBuild (prm (fs::id::rollBuild), "Build", hook),
      hold (prm (fs::id::hold), [this] { return proc.engine.holdActive(); })
{
    hook.onGestureStart = [this] { proc.undo.beginNewTransaction(); };

    addAndMakeVisible (content);
    content.painter = [this] (juce::Graphics& g)
    {
        g.fillAll (col::bg);
        // header
        g.setFont (font (22.0f, true));
        g.setColour (col::text);
        g.drawText ("FRACTAL", 20, 12, 110, 30, juce::Justification::centredLeft);
        g.setColour (col::up);
        g.drawText ("SHIFT", 118, 12, 80, 30, juce::Justification::centredLeft);
        g.setFont (font (10.5f));
        g.setColour (col::textDim);
        g.drawText ("by Fractaluc", 200, 20, 90, 16, juce::Justification::centredLeft);

        drawPanel (g, { 16, 326, 390, 248 }, proc.isRollMode() ? "ROLL" : (proc.isStepMode() ? "STEP" : "CASCADE"));
        drawPanel (g, { 414, 326, 300, 248 }, "SHAPE");
        drawPanel (g, { 722, 326, 150, 248 }, proc.isStepMode() ? "DETECT" : "TRIGGER");
        drawPanel (g, { 880, 326, 104, 248 }, "OUTPUT");

        g.setFont (font (11.5f));
        g.setColour (col::textDim);
        g.drawText (info, 20, 584, 960, 26, juce::Justification::centredLeft);
        g.setColour (col::textDim.withAlpha (0.5f));
        g.drawText ("v" FS_VERSION_STRING, 20, 584, 960, 26, juce::Justification::centredRight);
    };

    for (juce::Component* c : std::initializer_list<juce::Component*> {
             &display, &presetBar, &undoBtn, &redoBtn, &abBtn, &initBtn, &grid, &scale, &range, &mode, &rangeMode,
             &trigger, &pitch, &fine, &chunks, &fade, &decay, &drift, &spread, &chance, &mix, &output, &hold, &meter,
             &loopBox, &resetBox, &sens, &resetBtn, &detectBox, &rollEvery, &rollLen, &rollFrom, &rollTo, &rollShape, &rollPitch, &rollBuild })
        content.addAndMakeVisible (c);

    // dimming of controls that currently have no effect
    fine.isDimmed      = [this] { return ! choiceIs (fs::id::scale, 0); };
    rangeMode.isDimmed = [this] { return choiceIs (fs::id::range, 0); };
    chance.isDimmed    = [this] { return ! choiceIs (fs::id::trigger, 2); };
    hold.isDimmed      = [this] { return ! choiceIs (fs::id::trigger, 1); };
    fade.alwaysShowValue = true;
    auto isStep = [this] { return proc.isStepMode(); };
    grid.isDimmed = isStep; chunks.isDimmed = isStep; decay.isDimmed = isStep;
    drift.isDimmed = isStep; spread.isDimmed = isStep;
    fade.isDimmed = isStep;
    auto isRoll = [this] { return proc.isRollMode(); };
    range.isDimmed = isRoll;
    rangeMode.isDimmed = [this] { return proc.isRollMode() || choiceIs (fs::id::range, 0); };
    decay.isDimmed = [this] { return proc.isStepMode() || proc.isRollMode(); };
    sens.isDimmed  = [this] { return ! choiceIs (fs::id::stepDetect, 0); };
    abBtn.isLit = [this] { return proc.isB(); };
    undoBtn.isEnabledFn = [this] { return proc.undo.canUndo(); };
    redoBtn.isEnabledFn = [this] { return proc.undo.canRedo(); };

    display.setHelpText ("Staircase of the cascade: every bar is one chunk. White = live input, cyan = up, pink = down. The glowing bar is playing now.");
    presetBar.setHelpText ("Presets: click the name for the menu, arrows or mouse wheel to browse. Save your own via Save As...");
    undoBtn.setHelpText ("Undo the last change.");
    redoBtn.setHelpText ("Redo.");
    abBtn.setHelpText ("A/B compare: switch between two settings. B starts as a copy of A.");
    initBtn.setHelpText ("Reset everything to the neutral starting point.");
    grid.setHelpText ("Grid: length of the captured slice. A new cascade starts on each grid line (T = triplet, D = dotted).");
    pitch.setHelpText ("Pitch: step per chunk (chunk k is k x Pitch). With Scale Lock the step counts scale degrees.");
    fine.setHelpText ("Fine: extra cents per step for detuned, drifting cascades (not used with Scale Lock).");
    chunks.setHelpText ("Chunks: how many copies (1-128). Few = pitched echoes, many = glissando blur.");
    fade.setHelpText ("Fade Out at the end of every chunk: short = tight and rhythmic, long = smeared legato.");
    scale.setHelpText ("Scale Lock: steps snap to a scale, so cascades stay musical. Pitch then counts scale degrees.");
    range.setHelpText ("Range: keeps the cascade inside +-12/24/36 semitones instead of climbing out of hearing range.");
    rangeMode.setHelpText ("Bounce turns around at the range edge, Wrap jumps back to the start.");
    decay.setHelpText ("Decay: every chunk gets quieter by this many dB.");
    drift.setHelpText ("Filter Drift: left = every chunk darker (low-pass), right = every chunk thinner (high-pass).");
    spread.setHelpText ("Ping-Pong: chunks alternate left and right.");
    trigger.setHelpText ("Always: runs on every grid (ROLL: in the last bar(s) of every N bars, see Every). Hold: only while HOLD or a MIDI note is held. Chance: random per grid.");
    hold.setHelpText ("HOLD: press and hold for a cascade (starts on the next grid line). Shift-click latches. MIDI notes do the same.");
    chance.setHelpText ("Chance: probability that a cascade starts on a grid line (Trigger = Chance).");
    mix.setHelpText ("Mix: dry/wet. 100 % = only the cascade between the live parts.");
    output.setHelpText ("Output level.");
    meter.setHelpText ("Output meter (peak).");
    rollEvery.setHelpText ("Every (ROLL): with Trigger = Always the roll plays at the end of every N bars, ending exactly on the loop end. Off = rolls back to back.");
    rollLen.setHelpText ("Roll Length: how long the roll lasts (1/2 to 4 bars).");
    rollFrom.setHelpText ("From: note value the roll starts with (1/4 = classic kick roll).");
    rollTo.setHelpText ("To: fastest note value at the end of the roll.");
    rollShape.setHelpText ("Steps: classic sections 1/4 > 1/8 > 1/16... Smooth: continuous accelerando.");
    rollPitch.setHelpText ("Roll Pitch: how far the hits glide over the whole roll (+ up, - down). Scale Lock snaps every hit to the scale.");
    rollBuild.setHelpText ("Build: the roll starts quieter and grows to full level (0 % = all hits equal).");
    loopBox.setHelpText ("Loop Length (STEP): the step counter starts again at the original pitch every N bars, locked to the song position.");
    resetBox.setHelpText ("Reset After (STEP): start again after this many snippets. Works together with Loop Length.");
    sens.setHelpText ("Sensitivity (STEP, Snippets = Auto): how easily a new snippet is detected. Raise it if new notes are missed, lower it if one sound counts twice.");
    detectBox.setHelpText ("Snippets (STEP): Auto finds every new hit or new note by itself. Every 1/4 ... Every 2 Bars = a new snippet on that grid, locked to the song (safest for loops).");
    resetBtn.setHelpText ("RESET (STEP): next snippet starts at the original pitch again. A MIDI note does the same.");
    mode.setHelpText ("Tape / Clean: cascade on the grid. STEP: every new snippet one step higher. ROLL: kick rolls that speed up and rise in pitch.");

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setResizeLimits (baseW * 7 / 10, baseH * 7 / 10, baseW * 2, baseH * 2);
    setSize (baseW, baseH);
    startTimerHz (30);
    timerCallback();
}

FractalShiftEditor::~FractalShiftEditor() { stopTimer(); }

void FractalShiftEditor::paint (juce::Graphics& g) { g.fillAll (col::bg); }

void FractalShiftEditor::resized()
{
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale ((float) getWidth() / (float) baseW));

    presetBar.setBounds (330, 12, 300, 32);
    initBtn.setBounds (640, 14, 56, 28);
    undoBtn.setBounds (760, 14, 64, 28);
    redoBtn.setBounds (830, 14, 64, 28);
    abBtn.setBounds (910, 14, 74, 28);
    display.setBounds (16, 60, 968, 256);

    // CASCADE  (16..406)
    grid.setBounds (32, 356, 170, 48);
    detectBox.setBounds (32, 356, 170, 48);
    mode.setBounds (220, 372, 170, 30);
    const int ky = 424, kw = 88, kh = 118;
    pitch.setBounds (28, ky, kw, kh);
    fine.setBounds (122, ky, kw, kh);
    chunks.setBounds (216, ky, kw, kh);
    fade.setBounds (310, ky, kw, kh);

    // SHAPE (414..714)
    scale.setBounds (430, 356, 150, 48);
    range.setBounds (592, 356, 106, 48);
    rangeMode.setBounds (592, 410, 106, 24);
    decay.setBounds (426, ky + 10, 88, 108);
    drift.setBounds (520, ky + 10, 88, 108);
    spread.setBounds (614, ky + 10, 88, 108);

    // TRIGGER (722..852)
    trigger.setBounds (732, 356, 130, 26);
    hold.setBounds (744, 392, 106, 70);
    chance.setBounds (754, 470, 86, 96);
    loopBox.setBounds (732, 352, 130, 46);
    resetBox.setBounds (732, 404, 130, 46);
    sens.setBounds (730, 462, 84, 104);
    resetBtn.setBounds (814, 500, 52, 30);
    rollEvery.setBounds (32, 352, 84, 46);
    rollLen.setBounds (124, 352, 84, 46);
    rollFrom.setBounds (32, 418, 84, 46);
    rollTo.setBounds (124, 418, 84, 46);
    rollShape.setBounds (32, 476, 176, 28);
    rollPitch.setBounds (216, ky, kw, kh);
    rollBuild.setBounds (310, ky, kw, kh);

    // OUTPUT (860..984)
    mix.setBounds (882, 352, 74, 104);
    output.setBounds (882, 462, 74, 104);
    meter.setBounds (958, 362, 14, 198);
}

void FractalShiftEditor::updateModeVisibility()
{
    const int m = proc.isStepMode() ? 1 : (proc.isRollMode() ? 2 : 0);
    if (m == lastModeShown) return;
    lastModeShown = m;
    for (juce::Component* c : { (juce::Component*) &trigger, (juce::Component*) &hold, (juce::Component*) &chance })
        c->setVisible (m != 1);
    for (juce::Component* c : { (juce::Component*) &grid, (juce::Component*) &pitch, (juce::Component*) &fine,
                                (juce::Component*) &chunks, (juce::Component*) &fade })
        c->setVisible (m != 2);
    for (juce::Component* c : { (juce::Component*) &rollEvery, (juce::Component*) &rollLen, (juce::Component*) &rollFrom,
                                (juce::Component*) &rollTo, (juce::Component*) &rollShape, (juce::Component*) &rollPitch, (juce::Component*) &rollBuild })
        c->setVisible (m == 2);
    for (juce::Component* c : { (juce::Component*) &range, (juce::Component*) &rangeMode })
        c->repaint();
    for (juce::Component* c : { (juce::Component*) &loopBox, (juce::Component*) &resetBox, (juce::Component*) &sens, (juce::Component*) &resetBtn, (juce::Component*) &detectBox })
        c->setVisible (m == 1);
    grid.setVisible (m == 0);
    for (juce::Component* c : { (juce::Component*) &grid, (juce::Component*) &chunks, (juce::Component*) &fade,
                                (juce::Component*) &decay, (juce::Component*) &drift, (juce::Component*) &spread })
        c->repaint();
    content.repaint();
}

void FractalShiftEditor::timerCallback()
{
    display.repaint();
    meter.push (proc.peakL(), proc.peakR());

    if (proc.presetVersion.load() != lastPresetVersion)
    {
        lastPresetVersion = proc.presetVersion.load();
        presetBar.repaint();
        abBtn.repaint();
    }
    undoBtn.repaint(); redoBtn.repaint();
    updateModeVisibility();
    for (juce::Component* c : { (juce::Component*) &fine, (juce::Component*) &rangeMode, (juce::Component*) &chance, (juce::Component*) &hold, (juce::Component*) &sens })
        c->repaint();

    // info bar: help text of whatever is under the mouse
    juce::String t = "Drag = change  |  Shift = fine  |  Double-click or Cmd/Ctrl-click = default  |  Right-click = menu  |  Mouse wheel works everywhere";
    if (auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse())
        for (auto* c = under; c != nullptr && c != this; c = c->getParentComponent())
            if (c->getHelpText().isNotEmpty()) { t = c->getHelpText(); break; }
    if (t != info) { info = t; content.repaint (0, 580, baseW, 40); }
}
