#include "PoolView.h"

// Schritt 1: leitet den Ton unverändert durch und zeigt die Effektliste. Die Kette folgt in Schritt 2.
class KumihoProcessor final : public juce::AudioProcessor
{
public:
    KumihoProcessor()
        : AudioProcessor (BusesProperties().withInput ("Eingang", juce::AudioChannelSet::stereo())
                                           .withOutput ("Ausgang", juce::AudioChannelSet::stereo())) {}

    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    using AudioProcessor::processBlock;

    bool isBusesLayoutSupported (const BusesLayout& layout) const override
    {
        return layout.getMainInputChannelSet() == juce::AudioChannelSet::stereo()
            && layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Kumiho"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    juce::SharedResourcePointer<PluginPool> pool;
};

class KumihoEditor final : public juce::AudioProcessorEditor
{
public:
    explicit KumihoEditor (KumihoProcessor& p) : AudioProcessorEditor (p), view (*p.pool)
    {
        addAndMakeVisible (view);
        setResizable (true, true);
        setResizeLimits (560, 360, 1200, 1000);
        setSize (680, 520);
    }

    void resized() override { view.setBounds (getLocalBounds()); }

private:
    PoolView view;
};

juce::AudioProcessorEditor* KumihoProcessor::createEditor() { return new KumihoEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KumihoProcessor(); }
