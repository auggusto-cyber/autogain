#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

AGLProcessor::AGLProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AutoGainLimiter", createLayout())
{
    auto get = [this] (const char* id)
    {
        auto* p = apvts.getRawParameterValue (id);
        jassert (p != nullptr);
        return p;
    };
    rp.active = get ("active");       rp.agOn = get ("agOn");           rp.target = get ("target");
    rp.detection = get ("detection"); rp.response = get ("response");   rp.maxBoost = get ("maxBoost");
    rp.maxCut = get ("maxCut");       rp.gate = get ("gate");           rp.hold = get ("hold");
    rp.limOn = get ("limOn");         rp.threshold = get ("threshold"); rp.ceiling = get ("ceiling");
    rp.release = get ("release");     rp.autoRelease = get ("autoRelease"); rp.lookahead = get ("lookahead");
    rp.truePeak = get ("truePeak");   rp.outLevel = get ("outLevel");   rp.outLock = get ("outLock");
    rp.limDrive = get ("limDrive");

    apvts.addParameterListener ("lookahead", this);
    apvts.addParameterListener ("truePeak", this);
    startTimerHz (10);
}


void AGLProcessor::parameterChanged (const juce::String&, float)
{
    // na thread da interface: avisa o REAPER na hora; vindo do audio (automacao), o timer avisa
    if (juce::MessageManager::existsAndIsCurrentThread())
        timerCallback();
}

AGLProcessor::~AGLProcessor()
{
    stopTimer();
    apvts.removeParameterListener ("lookahead", this);
    apvts.removeParameterListener ("truePeak", this);
}

APVTS::ParameterLayout AGLProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto num = [] (const char* unit, int decimals)
    {
        return AudioParameterFloatAttributes().withLabel (unit)
                   .withStringFromValueFunction ([decimals] (float v, int) { return String (v, decimals); });
    };

    // geral
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "active", 1 }, "Ligado", true));

    // 1. Auto Gain
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "agOn", 1 },     "Auto Gain ligado", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "target", 1 },   "Target Level",
                                                        NormalisableRange<float> (-48.0f, 0.0f, 0.5f), -18.0f, num ("dB", 1)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "detection", 1 }, "Deteccao",
                                                         StringArray { "Pico", "RMS", "Pico + RMS", "Pico suave" }, 2));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "response", 1 },  "Resposta",
                                                         StringArray { "Lenta (ao vivo)", "Media", "Rapida" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "maxBoost", 1 }, "Aumento maximo",
                                                        NormalisableRange<float> (0.0f, 24.0f, 1.0f), 12.0f, num ("dB", 0)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "maxCut", 1 },   "Corte maximo",
                                                        NormalisableRange<float> (0.0f, 36.0f, 1.0f), 24.0f, num ("dB", 0)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "gate", 1 },     "Gate (silencio)",
                                                        NormalisableRange<float> (-80.0f, -20.0f, 1.0f), -50.0f, num ("dB", 0)));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "hold", 1 },     "Hold", false));

    // 2. Limiter
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "limOn", 1 },     "Limiter ligado", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "threshold", 1 }, "Threshold",
                                                        NormalisableRange<float> (-30.0f, 0.0f, 0.1f), -1.0f, num ("dB", 1)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "ceiling", 1 },   "Ceiling",
                                                        NormalisableRange<float> (-30.0f, 0.0f, 0.1f), -1.0f, num ("dB", 1)));
    NormalisableRange<float> rel (1.0f, 1000.0f, 1.0f);
    rel.setSkewForCentre (100.0f);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 },   "Release", rel, 100.0f, num ("ms", 0)));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "autoRelease", 1 }, "Auto Release", true));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "lookahead", 1 }, "Lookahead",
                                                         StringArray { "0 ms (ao vivo)", "1 ms", "3 ms", "5 ms" }, 1));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "truePeak", 1 },  "True Peak", false));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "link", 1 },      "Link", false));

    // Saida no REAPER: um lugar so. Travada = o pico de saida fica exatamente neste valor.
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "outLevel", 1 }, "Saida no REAPER",
                                                        NormalisableRange<float> (-30.0f, 0.0f, 0.5f), -12.0f, num ("dB", 1)));
    p.push_back (std::make_unique<AudioParameterBool>  (ParameterID { "outLock", 1 },  "Saida travada", true));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "limDrive", 1 }, "Limiter tira",
                                                        NormalisableRange<float> (0.0f, 12.0f, 0.5f), 3.0f, num ("dB", 1)));

    return { p.begin(), p.end() };
}

bool AGLProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

AutoGainParams AGLProcessor::agParams() const
{
    AutoGainParams p;
    p.target    = rp.target->load();
    p.detection = (int) rp.detection->load();
    p.response  = (int) rp.response->load();
    p.maxBoost  = rp.maxBoost->load();
    p.maxCut    = rp.maxCut->load();
    p.gate      = rp.gate->load();
    p.ceiling   = rp.ceiling->load();         // Pico + RMS usa o teto do Limiter
    p.active    = rp.active->load() > 0.5f && rp.agOn->load() > 0.5f;
    p.hold      = rp.hold->load() > 0.5f;
    p.peakProtection = false;                 // quem cuida do teto e o Limiter
    if (rp.outLock->load() > 0.5f)            // Saida travada: pico de saida = outLevel
    {
        const float out = rp.outLevel->load();
        p.target    = std::min (0.0f, out + rp.limDrive->load());   // picos chegam X dB acima
        p.ceiling   = out;
        p.detection = 3;                      // Pico suave (o que o medidor do REAPER mostra, sem bombear)
    }
    return p;
}

LimiterParams AGLProcessor::limParams() const
{
    LimiterParams p;
    p.threshold   = rp.threshold->load();
    p.ceiling     = rp.ceiling->load();
    p.releaseMs   = rp.release->load();
    p.autoRelease = rp.autoRelease->load() > 0.5f;
    p.lookahead   = (int) rp.lookahead->load();
    p.truePeak    = rp.truePeak->load() > 0.5f;
    p.active      = rp.active->load() > 0.5f && rp.limOn->load() > 0.5f;
    if (rp.outLock->load() > 0.5f)
        p.threshold = p.ceiling = rp.outLevel->load();
    return p;
}

void AGLProcessor::setCurrentProgram (int i)
{
    i = juce::jlimit (0, numPresets - 1, i);
    // o host pode chamar isto fora da thread da interface: nesse caso so anota o pedido
    if (! juce::MessageManager::existsAndIsCurrentThread())
    {
        pendingPreset.store (i);
        return;
    }
    applyPreset (i);
}

void AGLProcessor::applyPreset (int i)
{
    currentPreset = i;

    auto set = [this] (const char* id, float v)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    // tudo no padrao primeiro
    for (auto* p : getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            ranged->setValueNotifyingHost (ranged->getDefaultValue());

    if (i == 1)   // Voz ao vivo: pico de saida -12 no REAPER, Limiter tira 3 dB
    {
        set ("outLock", 1.0f);
        set ("outLevel", -12.0f);
        set ("limDrive", 3.0f);
        set ("target", -9.0f);
        set ("threshold", -12.0f);
        set ("ceiling", -12.0f);
        set ("detection", 3.0f);       // Pico suave
        set ("response", 0.0f);        // Lenta (ao vivo)
        set ("gate", -50.0f);
        set ("maxBoost", 18.0f);
        set ("maxCut", 24.0f);
        set ("lookahead", 1.0f);       // 1 ms
        set ("autoRelease", 1.0f);
        set ("truePeak", 0.0f);
    }
}

int AGLProcessor::wantedLatency() const
{
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    return LimiterEngine::latencyFor (sr, (int) param ("lookahead"), param ("truePeak") > 0.5f);
}

void AGLProcessor::prepareToPlay (double sampleRate, int)
{
    ag.prepare (sampleRate);
    lim.prepare (sampleRate);
    analyzer.prepare (sampleRate);
    setLatencySamples (wantedLatency());
}

void AGLProcessor::timerCallback()
{
    const int pp = pendingPreset.exchange (-1);
    if (pp >= 0)
        applyPreset (pp);

    const int wanted = wantedLatency();
    if (wanted != getLatencySamples())
        setLatencySamples (wanted);
}

void AGLProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int n     = buffer.getNumSamples();
    for (int ch = numIn; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (numIn <= 0 || n <= 0)
        return;

    if (simulate.load())
        fillSimulation (buffer, numIn, n);

    float* const* data = buffer.getArrayOfWritePointers();
    analyzer.process (buffer.getArrayOfReadPointers(), numIn, n);   // leitura na entrada
    ag.process (data, numIn, n, agParams());                        // 1. Auto Gain
    lim.process (data, numIn, n, limParams());                      // 2. Limiter
}

// Bypass do host: passa o som limpo, mas pela MESMA linha de atraso (latencia igual a informada)
void AGLProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numIn = getTotalNumInputChannels();
    const int n     = buffer.getNumSamples();
    for (int ch = numIn; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (numIn <= 0 || n <= 0)
        return;

    LimiterParams p = limParams();
    p.active = false;                                                // sem limitar, so o atraso
    lim.process (buffer.getArrayOfWritePointers(), numIn, n, p);
}

void AGLProcessor::fillSimulation (juce::AudioBuffer<float>& buffer, int numCh, int n)
{
    // voz simulada a ~-26 dBFS RMS: 2 s falando, 1 s de pausa com chiado (-58 dBFS), golpes fortes de vez em quando
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const double twoPi = juce::MathConstants<double>::twoPi;
    for (int i = 0; i < n; ++i)
    {
        const bool pause = std::fmod (simTime, 3.0) >= 2.0;
        float s;
        if (pause)
            s = 0.0022f * (2.0f * simRandom.nextFloat() - 1.0f);
        else
        {
            const double syll = 0.55 + 0.45 * std::sin (twoPi * 4.3 * simTime);
            s = (float) (0.07 * syll * (std::sin (simPhase) + 0.35 * std::sin (2.0 * simPhase) + 0.15 * std::sin (3.0 * simPhase)));
            if (std::fmod (simTime, 5.3) < 0.025)
                s += 0.45f * (float) std::sin (twoPi * 1200.0 * simTime);
        }
        simPhase += twoPi * (180.0 + 25.0 * std::sin (twoPi * 0.7 * simTime)) / sr;
        simTime += 1.0 / sr;
        for (int c = 0; c < numCh; ++c)
            buffer.setSample (c, i, s);
    }
}

void AGLProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("uiTab", uiTab.load(), nullptr);
    state.setProperty ("uiZoom", uiZoom.load(), nullptr);
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AGLProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            uiTab.store ((int) state.getProperty ("uiTab", 0));
            uiZoom.store ((int) state.getProperty ("uiZoom", 100));
            currentPreset = juce::jlimit (0, numPresets - 1, (int) state.getProperty ("preset", 0));
            apvts.replaceState (state);
        }
}

juce::AudioProcessorEditor* AGLProcessor::createEditor()
{
    return new AGLEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AGLProcessor();
}
