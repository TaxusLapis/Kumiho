// Stereo-Effekt für die Tests: ein Regler „Pegel“ (0 bis 2), gespeichert im Projekt, 32 Samples gemeldete
// Latenz. Über 1,5 liefert er absichtlich ungültige Werte (NaN).
#include <juce_audio_processors/juce_audio_processors.h>

struct TestFx final : juce::AudioProcessor
{
    TestFx() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                .withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        addParameter (level = new juce::AudioParameterFloat (juce::ParameterID ("level", 1), "Pegel", 0.0f, 2.0f, 1.0f));
        setLatencySamples (32);
    }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        buffer.applyGain (*level > 1.5f ? std::numeric_limits<float>::quiet_NaN() : level->get());
    }
    using AudioProcessor::processBlock;
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    const juce::String getName() const override { return "Testeffekt"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& data) override { juce::MemoryOutputStream (data, false).writeFloat (*level); }
    void setStateInformation (const void* data, int size) override { *level = juce::MemoryInputStream (data, (size_t) size, false).readFloat(); }

    juce::AudioParameterFloat* level;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestFx(); }
