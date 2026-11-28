#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "AutoGainEngine.h"
#include "LimiterEngine.h"
#include "Analyzer.h"

// Auto Gain + Limiter by Augusto Souza
// Cadeia: Entrada -> Auto Gain (0 ms) -> Limiter (0 a 5 ms) -> Saida
class AGLProcessor : public juce::AudioProcessor, private juce::Timer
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
    void fillSimulation (juce::AudioBuffer<float>&, int numCh, int n);
    double simPhase = 0.0, simTime = 0.0;
    juce::Random simRandom;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AGLProcessor)
};
