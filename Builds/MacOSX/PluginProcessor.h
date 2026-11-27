#pragma once

#include <JuceHeader.h>

class KaveenaRamkissoonAssignment3  : public juce::AudioProcessor,
                                      private juce::AudioProcessorValueTreeState::Listener,
                                      private juce::AsyncUpdater
{
public:
    KaveenaRamkissoonAssignment3();
    ~KaveenaRamkissoonAssignment3() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // recorded impulse responses: display name + file inside desktop/resources
    struct IrInfo { const char* name; const char* file; };
    static constexpr int numIrs = 5;
    static constexpr IrInfo irList[numIrs] =
    {
        { "deep space",     "Deep Space.wav"     },
        { "nice drum room", "Nice Drum Room.wav" },
        { "on a star",      "On a Star.wav"      },
        { "parking garage", "Parking Garage.wav" },
        { "narrow bumpy space", "Narrow Bumpy Space.wav" }
    };

    // call from the editor's file chooser; returns false if the file is not readable audio
    bool reverbIrUser (const juce::File& f);

    juce::AudioProcessorValueTreeState apvts;

private:
    juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    void parameterChanged (const juce::String& id, float) override;
    void handleAsyncUpdate() override;

    float par (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    void driveRun (juce::dsp::AudioBlock<float>& block);
    void reverbRun (juce::dsp::AudioBlock<float>& block);
    void octRun (juce::AudioBuffer<float>& buffer);

    void reverbJuceRun (juce::dsp::AudioBlock<float>& block);
    void reverbDelayRun (juce::dsp::AudioBlock<float>& block);
    void reverbIrLoad();
    void reverbIrBuild();
    void reverbReset (int type);

    double sr = 44100.0;
    int lastType = -1;
    std::atomic<bool> irDirty { false }, conDirty { false };

    juce::AudioBuffer<float> dryBuf;
    juce::dsp::Reverb jRev;
    juce::dsp::Convolution irConv;
    juce::dsp::Convolution conConv;

    static constexpr int numLines = 8;
    static constexpr float lineMs[numLines] = { 23.f, 31.f, 41.f, 47.f, 59.f, 71.f, 83.f, 97.f };
    std::array<juce::dsp::DelayLine<float>, numLines> lines;
    std::array<float, numLines> lineLp {};

    struct Shift
    {
        std::vector<float> buf;
        int w = 0, size = 0;
        float phase = 0.f, win = 0.f;
        void prep (double rate);
        float run (float x, float ratio);
    };
    std::array<Shift, 2> shift;
    juce::AudioBuffer<float> octBuf;
    juce::dsp::Reverb octVerb;

    juce::dsp::Oversampling<float> os { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR };
    std::array<float, 2> hpLow {}, lpPost {}, toneLo {}, toneMid {}, dcX {}, dcY {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KaveenaRamkissoonAssignment3)
};
