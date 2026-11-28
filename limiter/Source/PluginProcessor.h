#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "AutoGainEngine.h"
#include "LimiterEngine.h"
#include "Analyzer.h"

// Auto Gain + Limiter by Augusto Souza
// Cadeia: Entrada -> Auto Gain (0 ms) -> Limiter (0 a 5 ms) -> Saida
class AGLProcessor : public juce::AudioProcessor, private juce::Timer,
                     private juce::AudioProcessorValueTreeState::Listener
{
public:
    AGLProcessor();
    ~AGLProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Auto Gain + Limiter"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // Presets de fabrica (aparecem tambem na lista de presets do REAPER)
    static constexpr int numPresets = 2;
    static juce::String presetName (int i)  { return i == 1 ? "Voz ao vivo (-12, tira 3)" : "Padrao"; }
    int getNumPrograms() override { return numPresets; }
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int i) override;
    const juce::String getProgramName (int i) override { return presetName (i); }
    int currentPreset = 0;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;           // mantem as versoes double da JUCE visiveis
    using juce::AudioProcessor::processBlockBypassed;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::AudioProcessorValueTreeState apvts;

    AutoGainEngine ag;
    LimiterEngine  lim;
    Analyzer       analyzer;
    std::atomic<int> uiTab { 0 };
    std::atomic<int> uiZoom { 100 };   // tamanho da janela em %

    // "Simular Audio": troca a entrada por um sinal de teste (fala com pausas e golpes).
    // Nao e salvo na sessao: sempre comeca desligado.
    std::atomic<bool> simulate { false };

    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    AutoGainParams agParams() const;
    LimiterParams  limParams() const;

    // latencia que o plugin informa ao REAPER (amostras)
    int wantedLatency() const;

private:
    void timerCallback() override;   // atualiza a latencia quando o lookahead muda
    void parameterChanged (const juce::String& id, float) override;   // lookahead / true peak: avisa o host na hora
    void applyPreset (int i);

    // ponteiros dos parametros usados no audio (guardados no construtor, o audio so le)
    struct RawParams
    {
        std::atomic<float>* active = nullptr; std::atomic<float>* agOn = nullptr; std::atomic<float>* target = nullptr;
        std::atomic<float>* detection = nullptr; std::atomic<float>* response = nullptr; std::atomic<float>* maxBoost = nullptr;
        std::atomic<float>* maxCut = nullptr; std::atomic<float>* gate = nullptr; std::atomic<float>* hold = nullptr;
        std::atomic<float>* limOn = nullptr; std::atomic<float>* threshold = nullptr; std::atomic<float>* ceiling = nullptr;
        std::atomic<float>* release = nullptr; std::atomic<float>* autoRelease = nullptr; std::atomic<float>* lookahead = nullptr;
        std::atomic<float>* truePeak = nullptr; std::atomic<float>* outLevel = nullptr; std::atomic<float>* outLock = nullptr;
        std::atomic<float>* limDrive = nullptr;
    } rp;
    std::atomic<int> pendingPreset { -1 };   // preset pedido fora da thread da interface
    void fillSimulation (juce::AudioBuffer<float>&, int numCh, int n);
    double simPhase = 0.0, simTime = 0.0;
    juce::Random simRandom;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AGLProcessor)
};
