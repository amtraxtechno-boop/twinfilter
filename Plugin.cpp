#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>

using APVTS = juce::AudioProcessorValueTreeState;

static APVTS::ParameterLayout makeLayout()
{
    APVTS::ParameterLayout l;
    auto knob = [&] (const char* id, const char* name, float lo, float hi, float def, float centre = 0.0f)
    {
        juce::NormalisableRange<float> r (lo, hi);
        if (centre > 0.0f) r.setSkewForCentre (centre);
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, r, def));
    };
    auto choice = [&] (const char* id, const char* name, juce::StringArray items, int def)
    {
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, items, def));
    };
    const juce::StringArray types { "Low-pass", "Band-pass", "High-pass" };
    choice ("type1", "Filter 1", types, 0);
    knob ("cut1", "Cutoff 1", 20.0f, 18000.0f, 1200.0f, 1000.0f);
    knob ("res1", "Reso 1", 0.5f, 10.0f, 1.0f, 2.0f);
    choice ("type2", "Filter 2", types, 2);
    knob ("cut2", "Cutoff 2", 20.0f, 18000.0f, 100.0f, 1000.0f);
    knob ("res2", "Reso 2", 0.5f, 10.0f, 0.7f, 2.0f);
    choice ("route", "Routing", { "Series", "Parallel" }, 0);
    choice ("rate", "LFO rate", { "1 bar", "1/2", "1/4", "1/8", "1/16" }, 2);
    knob ("depth", "LFO depth (oct)", 0.0f, 3.0f, 0.0f);
    knob ("drive", "Drive (dB)", 0.0f, 36.0f, 6.0f);
    knob ("asym", "Asymmetry", 0.0f, 0.9f, 0.3f);
    knob ("mix", "Dry/Wet", 0.0f, 1.0f, 1.0f);
    return l;
}

class TwinFilter : public juce::AudioProcessor
{
public:
    TwinFilter() : AudioProcessor (BusesProperties()
                       .withInput ("Input", juce::AudioChannelSet::stereo())
                       .withOutput ("Output", juce::AudioChannelSet::stereo())),
                   state (*this, nullptr, "STATE", makeLayout()) {}

    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        auto out = b.getMainOutputChannelSet();
        return out == b.getMainInputChannelSet()
            && (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
    }

    void prepareToPlay (double sr, int block) override
    {
        rateHz = sr;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) block, 2 };
        f1.prepare (spec); f2.prepare (spec);
        f1.reset(); f2.reset();
        phase = 0.0;
        dcIn[0] = dcIn[1] = dcOut[0] = dcOut[1] = 0.0f;
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&) override
    {
        juce::ScopedNoDenormals noDenormals;
        auto v = [this] (const char* id) { return state.getRawParameterValue (id)->load(); };

        double bpm = 120.0;
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition())
                if (auto b = pos->getBpm()) bpm = *b;

        const double beats[] = { 4.0, 2.0, 1.0, 0.5, 0.25 };
        const double step = bpm / 60.0 / beats[(int) v ("rate")] / rateHz;

        using T = juce::dsp::StateVariableTPTFilterType;
        const T types[] = { T::lowpass, T::bandpass, T::highpass };
        f1.setType (types[(int) v ("type1")]);
        f2.setType (types[(int) v ("type2")]);
        f1.setResonance (v ("res1"));
        f2.setResonance (v ("res2"));

        const bool parallel = v ("route") > 0.5f;
        const float c1 = v ("cut1"), c2 = v ("cut2"), depth = v ("depth"), mix = v ("mix");
        const float gain = juce::Decibels::decibelsToGain (v ("drive")), asym = v ("asym");
        const float top = (float) juce::jmin (18000.0, rateHz * 0.45);
        const int chans = juce::jmin (2, buf.getNumChannels());

        for (int i = 0; i < buf.getNumSamples(); ++i)
        {
            const float mod = std::pow (2.0f, depth * (float) std::sin (phase * juce::MathConstants<double>::twoPi));
            f1.setCutoffFrequency (juce::jlimit (20.0f, top, c1 * mod));
            f2.setCutoffFrequency (juce::jlimit (20.0f, top, c2 * mod));
            phase += step;
            if (phase >= 1.0) phase -= 1.0;

            for (int ch = 0; ch < chans; ++ch)
            {
                const float dry = buf.getSample (ch, i);
                const float g = dry * gain;
                const float shaped = std::tanh (g * (g >= 0.0f ? 1.0f + asym : 1.0f - asym));

                // remove the DC offset that asymmetry creates
                const float x = shaped - dcIn[ch] + 0.995f * dcOut[ch];
                dcIn[ch] = shaped;
                dcOut[ch] = x;

                const float a = f1.processSample (ch, x);
                const float wet = parallel ? 0.5f * (a + f2.processSample (ch, x))
                                           : f2.processSample (ch, a);
                buf.setSample (ch, i, dry + mix * (wet - dry));
            }
        }
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "TwinFilter"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& d) override
    {
        if (auto xml = state.copyState().createXml()) copyXmlToBinary (*xml, d);
    }
    void setStateInformation (const void* d, int n) override
    {
        if (auto xml = getXmlFromBinary (d, n)) state.replaceState (juce::ValueTree::fromXml (*xml));
    }

    APVTS state;

private:
    juce::dsp::StateVariableTPTFilter<float> f1, f2;
    double rateHz = 44100.0, phase = 0.0;
    float dcIn[2] {}, dcOut[2] {};
};

class Editor : public juce::AudioProcessorEditor
{
public:
    explicit Editor (TwinFilter& p) : AudioProcessorEditor (p)
    {
        for (auto* param : p.getParameters())
        {
            auto* rp = dynamic_cast<juce::RangedAudioParameter*> (param);
            auto* label = labels.add (new juce::Label ({}, rp->getName (32)));
            label->setJustificationType (juce::Justification::centred);
            addAndMakeVisible (label);

            if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (rp))
            {
                auto* box = new juce::ComboBox();
                box->addItemList (c->choices, 1);
                controls.add (box);
                boxLinks.add (new APVTS::ComboBoxAttachment (p.state, rp->paramID, *box));
            }
            else
            {
                auto* s = new juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::TextBoxBelow);
                controls.add (s);
                knobLinks.add (new APVTS::SliderAttachment (p.state, rp->paramID, *s));
            }
            addAndMakeVisible (controls.getLast());
        }
        setSize (480, 480);
    }

    void paint (juce::Graphics& g) override { g.fillAll (juce::Colour (0xff1e2229)); }

    void resized() override
    {
        // 3 columns x 4 rows, in parameter order
        for (int i = 0; i < controls.size(); ++i)
        {
            juce::Rectangle<int> cell ((i % 3) * 160, (i / 3) * 120, 160, 120);
            labels[i]->setBounds (cell.removeFromTop (24));
            if (dynamic_cast<juce::ComboBox*> (controls[i]) != nullptr)
                controls[i]->setBounds (cell.withSizeKeepingCentre (130, 28));
            else
                controls[i]->setBounds (cell.reduced (8, 2));
        }
    }

private:
    juce::OwnedArray<juce::Label> labels;
    juce::OwnedArray<juce::Component> controls;
    juce::OwnedArray<APVTS::SliderAttachment> knobLinks;   // destroyed before the controls
    juce::OwnedArray<APVTS::ComboBoxAttachment> boxLinks;
};

juce::AudioProcessorEditor* TwinFilter::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TwinFilter(); }
