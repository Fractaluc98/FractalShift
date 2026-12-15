#include "PluginProcessor.h"
#include "PluginEditor.h"

static const char* paramOrder[] = { fs::id::grid, fs::id::pitch, fs::id::fine, fs::id::chunks, fs::id::fadeOut,
                                    fs::id::mode, fs::id::scale, fs::id::range, fs::id::rangeMode, fs::id::decay,
                                    fs::id::drift, fs::id::spread, fs::id::trigger, fs::id::chance, fs::id::hold,
                                    fs::id::mix, fs::id::output, fs::id::sens, fs::id::loopBars, fs::id::resetCount,
                                    fs::id::rollLen, fs::id::rollFrom, fs::id::rollTo, fs::id::rollShape, fs::id::rollPitch, fs::id::rollBuild,
                                    fs::id::stepDetect };

FractalShiftProcessor::FractalShiftProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, &undo, "FractalShift", fs::createLayout())
{
    for (int i = 0; i < numParams; ++i)
        p[i] = apvts.getRawParameterValue (paramOrder[i]);
    engine.setRandomSeed (juce::Time::currentTimeMillis());
}

bool FractalShiftProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo()) return false;
    return layouts.getMainInputChannelSet() == out;
}

void FractalShiftProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, getTotalNumOutputChannels());
    stepEngine.prepare (sampleRate, getTotalNumOutputChannels());
    lastMode = -1;
    wantedLatency.store (isStepMode() ? stepEngine.getLatency() : 0);
    setLatencySamples (wantedLatency.load());
}

fs::Settings FractalShiftProcessor::currentSettings() const
{
    fs::Settings s;
    s.grid      = (int) p[pGrid]->load();
    s.pitch     = (int) std::lround (p[pPitch]->load());
    s.fine      = p[pFine]->load();
    s.chunks    = (int) std::lround (p[pChunks]->load());
    s.fadeOutMs = p[pFade]->load();
    s.mode      = (int) p[pMode]->load();
    s.scale     = (int) p[pScale]->load();
    s.range     = (int) p[pRange]->load();
    s.rangeMode = (int) p[pRangeMode]->load();
    s.decayDb   = p[pDecay]->load();
    s.drift     = p[pDrift]->load();
    s.spread    = p[pSpread]->load();
    s.rollLen   = (int) p[pRollLen]->load();
    s.rollFrom  = (int) p[pRollFrom]->load();
    s.rollTo    = (int) p[pRollTo]->load();
    s.rollShape = (int) p[pRollShape]->load();
    s.rollPitch = p[pRollPitch]->load();
    s.rollBuild = p[pRollBuild]->load();
    s.loopBars  = fs::loopBarsFor ((int) p[pLoop]->load());
    return s;
}

void FractalShiftProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());
    // never let a broken input (NaN/Inf from another plugin) poison the detectors and filters
    for (int c = 0; c < buffer.getNumChannels(); ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            if (! std::isfinite (d[i])) d[i] = 0.0f;
    }

    const int mode = (int) p[pMode]->load();
    const bool step = mode == 2;
    if (mode != lastMode)
    {
        if (step) stepEngine.resetAll();
        lastMode = mode;
        const int lat = step ? stepEngine.getLatency() : 0;
        if (lat != wantedLatency.load()) { wantedLatency.store (lat); triggerAsyncUpdate(); }
    }

    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (step && msg.isNoteOn()) stepEngine.requestReset();   // MIDI note = start counting again
        if (msg.isNoteOn())  engine.noteOn();
        else if (msg.isNoteOff()) engine.noteOff();
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) engine.allNotesOff();
    }

    engine.setSettings (currentSettings());
    engine.setMix (p[pMix]->load());
    engine.setOutputDb (p[pOut]->load());
    engine.setTrigger ((int) p[pTrigger]->load(), p[pChance]->load(), p[pHold]->load() > 0.5f);

    fs::ShiftEngine::Timing t;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm())          { t.bpm = *bpm; t.hostValid = true; }
            if (auto ppq = pos->getPpqPosition())  t.ppq = *ppq; else t.hostValid = false;
            t.playing = pos->getIsPlaying();
        }
    if (step)
    {
        stepEngine.setSettings (currentSettings());
        stepEngine.setSensitivity (p[pSens]->load());
        stepEngine.setLoopBars (fs::loopBarsFor ((int) p[pLoop]->load()));
        stepEngine.setResetCount (fs::resetCountFor ((int) p[pReset]->load()));
        stepEngine.setDetect ((int) p[pDetect]->load());
        stepEngine.setMix (p[pMix]->load());
        stepEngine.setOutputDb (p[pOut]->load());
        fs::StepEngine::Timing st { t.hostValid, t.playing, t.ppq, t.bpm };
        stepEngine.process (buffer, st);
        engine.uiChunk.store (-1);   // cascade engine is idle in STEP mode (no stale "playing" display)
        return;
    }
    engine.process (buffer, t);
}

juce::AudioProcessorEditor* FractalShiftProcessor::createEditor() { return new FractalShiftEditor (*this); }

// ============================================================== presets
std::map<juce::String, float> FractalShiftProcessor::defaults() const
{
    std::map<juce::String, float> m;
    for (auto* id : paramOrder)
        if (auto* rp = apvts.getParameter (id))
            m[id] = rp->convertFrom0to1 (rp->getDefaultValue());
    return m;
}

void FractalShiftProcessor::applyValues (const std::map<juce::String, float>& real, const juce::String& name)
{
    undo.beginNewTransaction ("Preset");
    for (auto& [key, value] : real)
    {
        if (key == fs::id::hold) continue;   // momentary control, never stored in presets
        if (auto* rp = apvts.getParameter (key))
        {
            const float norm = rp->convertTo0to1 (value);
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (norm);
            rp->endChangeGesture();
        }
    }
    presetName = name;
    notifyPreset();
}

void FractalShiftProcessor::notifyPreset()
{
    presetVersion.fetch_add (1);   // editor polls this, no async callbacks into a dying processor
}

int FractalShiftProcessor::getNumPrograms() { return (int) fs::factoryPresets().size(); }

const juce::String FractalShiftProcessor::getProgramName (int index)
{
    const auto& f = fs::factoryPresets();
    return juce::isPositiveAndBelow (index, (int) f.size()) ? juce::String (f[(size_t) index].name) : juce::String();
}

void FractalShiftProcessor::loadFactory (int index)
{
    const auto& f = fs::factoryPresets();
    if (! juce::isPositiveAndBelow (index, (int) f.size())) return;
    const auto& d = f[(size_t) index];
    std::map<juce::String, float> m = defaults();
    m[fs::id::grid] = (float) d.grid;    m[fs::id::pitch] = (float) d.pitch;   m[fs::id::fine] = d.fine;
    m[fs::id::chunks] = (float) d.chunks; m[fs::id::fadeOut] = d.fadeMs;      m[fs::id::mode] = (float) d.mode;
    m[fs::id::scale] = (float) d.scale;  m[fs::id::range] = (float) d.range;   m[fs::id::rangeMode] = (float) d.rangeMode;
    m[fs::id::decay] = d.decay;          m[fs::id::drift] = d.drift;           m[fs::id::spread] = d.spread;
    m[fs::id::trigger] = (float) d.trigger; m[fs::id::chance] = d.chance;      m[fs::id::mix] = d.mix;
    m[fs::id::output] = d.outDb;
    m[fs::id::sens] = d.sens;            m[fs::id::loopBars] = (float) d.loop;  m[fs::id::resetCount] = (float) d.resetAfter;
    m[fs::id::rollLen] = (float) d.rollLen; m[fs::id::rollFrom] = (float) d.rollFrom; m[fs::id::rollTo] = (float) d.rollTo;
    m[fs::id::rollShape] = (float) d.rollShape; m[fs::id::rollPitch] = d.rollPitch; m[fs::id::rollBuild] = d.rollBuild;
    m[fs::id::stepDetect] = (float) d.detect;
    currentFactory = index;
    currentUserFile = juce::File();
    applyValues (m, d.name);
}

void FractalShiftProcessor::initPreset()
{
    currentFactory = -1;
    currentUserFile = juce::File();
    applyValues (defaults(), "Init");
}

juce::File FractalShiftProcessor::userPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
             .getChildFile ("Fractaluc").getChildFile ("FractalShift").getChildFile ("Presets");
}

juce::Array<juce::File> FractalShiftProcessor::getUserPresets() const
{
    auto files = userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.fspreset");
    files.sort();
    return files;
}

bool FractalShiftProcessor::saveUserPreset (const juce::String& rawName)
{
    const auto name = juce::File::createLegalFileName (rawName.trim());
    if (name.isEmpty()) return false;
    auto folder = userPresetFolder();
    if (! folder.createDirectory()) return false;

    juce::XmlElement xml ("FractalShiftPreset");
    xml.setAttribute ("version", stateVersion);
    xml.setAttribute ("name", name);
    for (auto* id : paramOrder)
    {
        if (juce::String (id) == fs::id::hold) continue;
        if (auto* rp = apvts.getParameter (id))
        {
            auto* e = xml.createNewChildElement ("Param");
            e->setAttribute ("id", id);
            e->setAttribute ("value", rp->convertFrom0to1 (rp->getValue()));
        }
    }
    const auto file = folder.getChildFile (name + ".fspreset");
    if (! xml.writeTo (file)) return false;
    currentUserFile = file;
    currentFactory = -1;
    presetName = name;
    notifyPreset();
    return true;
}

bool FractalShiftProcessor::loadUserPreset (const juce::File& f)
{
    auto xml = juce::XmlDocument::parse (f);
    if (xml == nullptr || ! xml->hasTagName ("FractalShiftPreset")) return false;
    std::map<juce::String, float> m = defaults();   // missing params fall back to defaults
    for (auto* e : xml->getChildWithTagNameIterator ("Param"))
        if (apvts.getParameter (e->getStringAttribute ("id")) != nullptr)
            m[e->getStringAttribute ("id")] = (float) e->getDoubleAttribute ("value");
    currentUserFile = f;
    currentFactory = -1;
    applyValues (m, xml->getStringAttribute ("name", f.getFileNameWithoutExtension()));
    return true;
}

void FractalShiftProcessor::stepPreset (int delta)
{
    const int nf = (int) fs::factoryPresets().size();
    const auto users = getUserPresets();
    const int total = nf + users.size();
    int cur = currentFactory;
    if (cur < 0 && currentUserFile.existsAsFile()) cur = nf + users.indexOf (currentUserFile);
    int next = cur < 0 ? (delta > 0 ? 0 : total - 1) : (cur + delta + total) % total;
    if (next < nf) loadFactory (next);
    else loadUserPreset (users[next - nf]);
}

// ============================================================== A/B
void FractalShiftProcessor::switchAB()
{
    auto now = apvts.copyState();
    now.setProperty ("presetName", presetName, nullptr);
    if (! abOther.isValid()) abOther = now.createCopy();   // B starts as a copy of A

    std::map<juce::String, float> m;
    for (auto child : abOther)
        if (child.hasType ("PARAM"))
            m[child["id"].toString()] = (float) child["value"];
    const auto name = abOther["presetName"].toString();
    abOther = now;
    abIsB = ! abIsB;
    applyValues (m, name);
}

// ============================================================== state
void FractalShiftProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("version", stateVersion, nullptr);
    state.setProperty ("presetName", presetName, nullptr);
    state.setProperty ("factory", currentFactory, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void FractalShiftProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml (*xml);
    for (auto child : tree)
        if (child.hasType ("PARAM") && child["id"].toString() == fs::id::hold)
            child.setProperty ("value", 0.0f, nullptr);
    apvts.replaceState (tree);
    presetName = tree.getProperty ("presetName", "Init").toString();
    currentFactory = (int) tree.getProperty ("factory", -1);
    undo.clearUndoHistory();
    notifyPreset();
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FractalShiftProcessor(); }
