// Stereo-Effekt für die Tests: ein Regler „Gain“ (0 bis 2), gespeichert im Projekt, 32 Samples gemeldete Latenz.
// Zwei nicht automatisierbare Schalter machen ihn absichtlich kaputt (NaN) oder stumm.
#include <juce_audio_processors/juce_audio_processors.h>

struct TestFx final : juce::AudioProcessor
{
    TestFx() : AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                .withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        addParameter (level = new juce::AudioParameterFloat (juce::ParameterID ("level", 1), "Gain", 0.0f, 2.0f, 1.0f));
        const auto hidden = juce::AudioParameterBoolAttributes().withAutomatable (false);
        addParameter (broken = new juce::AudioParameterBool (juce::ParameterID ("broken", 1), "Kaputt", false, hidden));
        addParameter (silent = new juce::AudioParameterBool (juce::ParameterID ("silent", 1), "Stille", false, hidden));
        setLatencySamples (32);
    }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        buffer.applyGain (*broken ? std::numeric_limits<float>::quiet_NaN() : *silent ? 0.0f : level->get());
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
    juce::AudioParameterBool *broken, *silent;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestFx(); }
