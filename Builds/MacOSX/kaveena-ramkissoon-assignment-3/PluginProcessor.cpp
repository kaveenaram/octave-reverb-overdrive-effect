#include "PluginProcessor.h"
#include "PluginEditor.h"

#if JUCE_MAC
 #include <dlfcn.h>
#endif

namespace
{
    // find a recorded impulse response by file name. folders are tried in order:
    // 1. desktop/resources (original location)
    // 2. documents/reverbplugin/resources
    // 3. the plugin bundle's own resources folder
    // 4. the project folder this source file was built from
    juce::File irFile (const juce::String& fileName)
    {
        juce::Array<juce::File> folders;
        folders.add (juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getChildFile ("Resources"));
        folders.add (juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                         .getChildFile ("ReverbPlugin").getChildFile ("Resources"));

       #if JUCE_MAC
        Dl_info info {};
        if (dladdr (reinterpret_cast<void*> (&irFile), &info) != 0 && info.dli_fname != nullptr)
            folders.add (juce::File (info.dli_fname).getParentDirectory().getParentDirectory()
                             .getChildFile ("Resources"));
       #endif

        folders.add (juce::File (juce::String (__FILE__)).getParentDirectory());

        for (auto& folder : folders)
        {
            auto f = folder.getChildFile (fileName);
            if (f.existsAsFile())
                return f;
        }

        return folders.getFirst().getChildFile (fileName);
    }

    float driveCurve (float x, float k)
    {
        return x / std::pow (1.0f + std::pow (std::abs (x), k), 1.0f / k);
    }

    float driveClip (float x, int mode)
    {
        if (mode == 0) return driveCurve (x, 5.0f);                 // led, symmetrical and hard
        if (mode == 1) return std::tanh (x * 0.3f) / 0.3f;          // opamp only, no diodes
        return x >= 0.0f ? 0.6f * driveCurve (x / 0.6f, 2.0f)       // silicon, asymmetrical
                         : 0.8f * driveCurve (x / 0.8f, 3.0f);
    }
}

KaveenaRamkissoonAssignment3::KaveenaRamkissoonAssignment3()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ), apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
#endif
{
    apvts.addParameterListener ("IRSEL", this);
    apvts.addParameterListener ("CLEN", this);
}

KaveenaRamkissoonAssignment3::~KaveenaRamkissoonAssignment3()
{
    cancelPendingUpdate();
    apvts.removeParameterListener ("IRSEL", this);
    apvts.removeParameterListener ("CLEN", this);
}

juce::AudioProcessorValueTreeState::ParameterLayout KaveenaRamkissoonAssignment3::createParameterLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterChoice> ("CHAIN", "Chain",
        StringArray { "Reverb", "Reverb > Octave", "Overdrive", "Overdrive > Reverb", "Overdrive > Reverb > Octave" }, 0));

    layout.add (std::make_unique<AudioParameterChoice> ("RVTYPE", "Reverb Type",
        StringArray { "JUCE", "Recorded IR", "Constructed IR", "Delay" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> ("DRY", "Dry", 0.0f, 1.0f, 1.0f));
    layout.add (std::make_unique<AudioParameterFloat> ("WET", "Wet", 0.0f, 1.0f, 0.35f));

    layout.add (std::make_unique<AudioParameterFloat> ("JROOM", "Room Size", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterFloat> ("JDAMP", "Damping", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterFloat> ("JWIDTH", "Width", 0.0f, 1.0f, 1.0f));
    layout.add (std::make_unique<AudioParameterBool>  ("JFREEZE", "Freeze", false));

    StringArray irNames;
    for (auto& ir : irList) irNames.add (ir.name);
    irNames.add ("user response");
    layout.add (std::make_unique<AudioParameterChoice> ("IRSEL", "Impulse Response", irNames, 0));
    layout.add (std::make_unique<AudioParameterFloat> ("CLEN", "IR Length", NormalisableRange<float> (0.1f, 6.0f, 0.01f), 2.0f));

    layout.add (std::make_unique<AudioParameterFloat> ("DLFB", "Feedback", 0.0f, 0.95f, 0.8f));
    layout.add (std::make_unique<AudioParameterFloat> ("DLCUT", "Cutoff", NormalisableRange<float> (200.0f, 12000.0f, 0.0f, 0.3f), 4000.0f));

    layout.add (std::make_unique<AudioParameterFloat> ("OCVERB", "Octave Verb", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterFloat> ("OCOCT", "Octave Blend", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterFloat> ("OCDEC", "Octave Decay", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterChoice> ("OCDIR", "Octave Direction", StringArray { "Up", "Down" }, 0));

    layout.add (std::make_unique<AudioParameterFloat> ("ODLVL", "Level", 0.0f, 2.0f, 0.8f));
    layout.add (std::make_unique<AudioParameterFloat> ("ODGAIN", "Gain", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterFloat> ("ODTONE", "Tone", 0.0f, 1.0f, 0.5f));
    layout.add (std::make_unique<AudioParameterChoice> ("ODMODE", "Clipping", StringArray { "LED", "Clean Boost", "Silicon" }, 0));

    // effect enable toggles used by the editor and section processing controls
    layout.add (std::make_unique<AudioParameterBool> ("ODON", "Overdrive On", false));
    layout.add (std::make_unique<AudioParameterBool> ("RVON", "Reverb On", true));
    layout.add (std::make_unique<AudioParameterBool> ("OCON", "Octave On", false));

    return layout;
}

void KaveenaRamkissoonAssignment3::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;

    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) samplesPerBlock,
                                  (juce::uint32) juce::jmax (1, getTotalNumOutputChannels()) };
    dryBuf.setSize (2, samplesPerBlock);
    jRev.prepare (spec);
    octVerb.prepare (spec);
    irConv.prepare (spec);
    conConv.prepare (spec);

    juce::dsp::ProcessSpec mono { sampleRate, (juce::uint32) samplesPerBlock, 1 };
    for (auto& l : lines)
    {
        l.setMaximumDelayInSamples ((int) std::ceil (0.1 * sampleRate) + 2);
        l.prepare (mono);
    }

    for (auto& s : shift) s.prep (sampleRate);
    octBuf.setSize (2, samplesPerBlock);

    os.initProcessing ((size_t) samplesPerBlock);
    os.reset();
    setLatencySamples (juce::roundToInt (os.getLatencyInSamples()));

    lineLp.fill (0.0f);
    hpLow.fill (0.0f); lpPost.fill (0.0f); toneLo.fill (0.0f); toneMid.fill (0.0f);
    dcX.fill (0.0f); dcY.fill (0.0f);
    lastType = -1;

    reverbIrLoad();
    reverbIrBuild();
}

void KaveenaRamkissoonAssignment3::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool KaveenaRamkissoonAssignment3::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void KaveenaRamkissoonAssignment3::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    // the editor's on/off buttons decide which effects run; with all off the signal passes through untouched
    const bool useOd  = par ("ODON") > 0.5f;
    const bool useRev = par ("RVON") > 0.5f;
    const bool useOct = useRev && par ("OCON") > 0.5f;   // octave only exists after a reverb

    juce::dsp::AudioBlock<float> block (buffer);

    if (useOd)  driveRun (block);

    if (useRev)
        reverbRun (block);
    else
        lastType = -1;   // clear stale reverb tails so nothing leaks when it is switched back on

    if (useOct)
        octRun (buffer);
    else
        octVerb.reset();
}

void KaveenaRamkissoonAssignment3::reverbRun (juce::dsp::AudioBlock<float>& block)
{
    int type = juce::roundToInt (par ("RVTYPE"));
    if (type != lastType)
    {
        reverbReset (type);
        lastType = type;
    }

    const int chs = juce::jmin ((int) block.getNumChannels(), 2);
    const int n = (int) block.getNumSamples();
    for (int c = 0; c < chs; ++c)
        dryBuf.copyFrom (c, 0, block.getChannelPointer ((size_t) c), n);

    switch (type)
    {
        case 0: reverbJuceRun (block); break;
        case 1: { juce::dsp::ProcessContextReplacing<float> ctx (block); irConv.process (ctx); break; }
        case 2: { juce::dsp::ProcessContextReplacing<float> ctx (block); conConv.process (ctx); break; }
        default: reverbDelayRun (block); break;
    }

    const float dry = par ("DRY");
    const float wet = par ("WET");
    for (int c = 0; c < chs; ++c)
    {
        auto* d = block.getChannelPointer ((size_t) c);
        auto* dr = dryBuf.getReadPointer (c);
        for (int s = 0; s < n; ++s)
            d[s] = d[s] * wet + dr[s] * dry;
    }
}

void KaveenaRamkissoonAssignment3::reverbReset (int type)
{
    switch (type)
    {
        case 0: jRev.reset(); break;
        case 1: irConv.reset(); break;
        case 2: conConv.reset(); break;
        default:
            for (auto& l : lines) l.reset();
            lineLp.fill (0.0f);
            break;
    }
}

void KaveenaRamkissoonAssignment3::reverbJuceRun (juce::dsp::AudioBlock<float>& block)
{
    // wet only here, dry and wet are applied in reverbrun (juce scales wet by 3 internally)
    juce::Reverb::Parameters p;
    p.roomSize   = par ("JROOM");
    p.damping    = par ("JDAMP");
    p.width      = par ("JWIDTH");
    p.freezeMode = par ("JFREEZE") > 0.5f ? 1.0f : 0.0f;
    p.wetLevel   = 0.33f;
    p.dryLevel   = 0.0f;
    jRev.setParameters (p);

    juce::dsp::ProcessContextReplacing<float> ctx (block);
    jRev.process (ctx);
}

// 8 line feedback delay network, householder mixing, lowpass in every feedback path
void KaveenaRamkissoonAssignment3::reverbDelayRun (juce::dsp::AudioBlock<float>& block)
{
    const int chs = (int) block.getNumChannels();
    const int n = (int) block.getNumSamples();
    const float fb = juce::jmin (par ("DLFB"), 0.95f);
    const float a = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * par ("DLCUT") / (float) sr);

    float times[numLines];
    for (int i = 0; i < numLines; ++i) times[i] = lineMs[i] * 0.001f * (float) sr;

    for (int s = 0; s < n; ++s)
    {
        float in = 0.0f;
        for (int c = 0; c < chs; ++c) in += block.getSample (c, s);
        in /= (float) chs;

        float out[numLines];
        float sum = 0.0f;
        for (int i = 0; i < numLines; ++i)
        {
            out[i] = lines[(size_t) i].popSample (0, times[i]);
            lineLp[(size_t) i] += a * (out[i] - lineLp[(size_t) i]);
            sum += lineLp[(size_t) i];
        }

        const float k = sum * (2.0f / numLines);
        float l = 0.0f, r = 0.0f;
        for (int i = 0; i < numLines; ++i)
        {
            lines[(size_t) i].pushSample (0, in * 0.3f + fb * (lineLp[(size_t) i] - k));
            (i % 2 == 0 ? l : r) += out[i];
        }

        if (chs > 1)
        {
            block.setSample (0, s, l * 0.5f);
            block.setSample (1, s, r * 0.5f);
        }
        else
            block.setSample (0, s, (l + r) * 0.35f);
    }
}

void KaveenaRamkissoonAssignment3::reverbIrLoad()
{
    irDirty = false;
    if (sr <= 0.0) return;

    int sel = juce::roundToInt (par ("IRSEL"));
    juce::File f = sel < numIrs ? irFile (irList[sel].file)
                                : juce::File (apvts.state.getProperty ("userIr").toString());

    // missing or unreadable files just leave the previous ir in place
    if (f.existsAsFile())
        irConv.loadImpulseResponse (f, juce::dsp::Convolution::Stereo::yes,
                                    juce::dsp::Convolution::Trim::yes, 0,
                                    juce::dsp::Convolution::Normalise::yes);
}

bool KaveenaRamkissoonAssignment3::reverbIrUser (const juce::File& f)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

    apvts.state.setProperty ("userIr", f.getFullPathName(), nullptr);
    if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter ("IRSEL")))
        *c = numIrs;

    irDirty = true;
    triggerAsyncUpdate();
    return true;
}

void KaveenaRamkissoonAssignment3::reverbIrBuild()
{
    conDirty = false;
    if (sr <= 0.0) return;

    const float len = par ("CLEN");
    const int n = juce::jmax (1, (int) (len * sr));
    juce::AudioBuffer<float> ir (2, n);

    for (int ch = 0; ch < 2; ++ch)
    {
        juce::Random rnd (1234 + ch * 7919);   // separate stream per channel
        auto* d = ir.getWritePointer (ch);
        float lp = 0.0f;

        for (int i = 0; i < n; ++i)
        {
            float t = (float) i / (float) sr;
            float env = std::exp (-6.9f * t / len);                      // -60 db at the end
            float a = 0.08f + 0.82f * std::exp (-4.0f * t / len);        // highs die faster over time
            lp += a * ((rnd.nextFloat() * 2.0f - 1.0f) - lp);
            float fade = juce::jmin (1.0f, t / 0.004f);
            d[i] = 0.4f * fade * env * lp * std::sqrt ((2.0f - a) / a);
        }

        for (int k = 0; k < 10; ++k)
        {
            float t = 0.005f + rnd.nextFloat() * 0.035f;
            int pos = juce::jmin (n - 1, (int) (t * sr));
            float amp = (0.5f + 0.5f * rnd.nextFloat()) * std::exp (-6.9f * t / len);
            d[pos] += rnd.nextBool() ? amp : -amp;
        }
    }

    conConv.loadImpulseResponse (std::move (ir), sr, juce::dsp::Convolution::Stereo::yes,
                                 juce::dsp::Convolution::Trim::no,
                                 juce::dsp::Convolution::Normalise::yes);
}

void KaveenaRamkissoonAssignment3::parameterChanged (const juce::String& id, float)
{
    if (id == "IRSEL") irDirty = true;
    if (id == "CLEN")  conDirty = true;
    triggerAsyncUpdate();
}

void KaveenaRamkissoonAssignment3::handleAsyncUpdate()
{
    if (irDirty)  reverbIrLoad();
    if (conDirty) reverbIrBuild();
}

// octave reverb: shifted copy blended into a dedicated reverb, added back to the signal
void KaveenaRamkissoonAssignment3::Shift::prep (double rate)
{
    win = (float) (0.05 * rate);
    size = (int) win + 4;
    buf.assign ((size_t) size, 0.0f);
    w = 0;
    phase = 0.0f;
}

float KaveenaRamkissoonAssignment3::Shift::run (float x, float ratio)
{
    buf[(size_t) w] = x;
    phase += (1.0f - ratio) / win;
    phase -= std::floor (phase);

    // two read heads half a window apart, crossfaded with sin^2 windows
    float out = 0.0f;
    for (int k = 0; k < 2; ++k)
    {
        float p = phase + 0.5f * (float) k;
        p -= std::floor (p);

        float rp = (float) w - p * win;
        if (rp < 0.0f) rp += (float) size;

        int i0 = (int) rp;
        int i1 = (i0 + 1) % size;
        float fr = rp - (float) i0;
        float v = buf[(size_t) i0] * (1.0f - fr) + buf[(size_t) i1] * fr;

        float g = std::sin (juce::MathConstants<float>::pi * p);
        out += v * g * g;
    }

    w = (w + 1) % size;
    return out;
}

void KaveenaRamkissoonAssignment3::octRun (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    const int chs = juce::jmin (buffer.getNumChannels(), 2);
    const float ratio = par ("OCDIR") < 0.5f ? 2.0f : 0.5f;
    const float blend = par ("OCOCT");
    const float verb = par ("OCVERB");

    octBuf.setSize (chs, n, false, false, true);

    for (int c = 0; c < chs; ++c)
    {
        auto* in = buffer.getReadPointer (c);
        auto* out = octBuf.getWritePointer (c);
        for (int s = 0; s < n; ++s)
            out[s] = in[s] + blend * (shift[(size_t) c].run (in[s], ratio) - in[s]);
    }

    juce::Reverb::Parameters p;
    p.roomSize = 0.3f + 0.69f * par ("OCDEC");
    p.damping = 0.4f;
    p.width = 1.0f;
    p.wetLevel = 0.33f;
    p.dryLevel = 0.0f;
    octVerb.setParameters (p);

    juce::dsp::AudioBlock<float> b (octBuf);
    juce::dsp::ProcessContextReplacing<float> ctx (b);
    octVerb.process (ctx);

    for (int c = 0; c < chs; ++c)
        buffer.addFrom (c, 0, octBuf, c, 0, n, verb);
}

// overdrive: mid-focused gain stage, clipping, post lowpass, then tone + level
void KaveenaRamkissoonAssignment3::driveRun (juce::dsp::AudioBlock<float>& block)
{
    const int mode = juce::roundToInt (par ("ODMODE"));
    const float g = par ("ODGAIN");
    const float drive = mode == 1 ? 1.0f + 8.0f * g * g : 1.0f + 80.0f * g * g;
    const float level = par ("ODLVL");
    const float tone = par ("ODTONE");
    const int chs = juce::jmin ((int) block.getNumChannels(), 2);

    const float osSr = 2.0f * (float) sr;
    const float twoPi = juce::MathConstants<float>::twoPi;
    const float aHp = 1.0f - std::exp (-twoPi * 500.0f / osSr);
    const float aLp = 1.0f - std::exp (-twoPi * 6000.0f / osSr);

    auto up = os.processSamplesUp (block);
    for (int c = 0; c < chs; ++c)
    {
        auto* d = up.getChannelPointer ((size_t) c);
        auto ci = (size_t) c;
        for (size_t i = 0; i < up.getNumSamples(); ++i)
        {
            float x = d[i];
            hpLow[ci] += aHp * (x - hpLow[ci]);
            float y = driveClip (x + drive * (x - hpLow[ci]), mode);
            lpPost[ci] += aLp * (y - lpPost[ci]);
            d[i] = lpPost[ci];
        }
    }
    os.processSamplesDown (block);

    // tone: bass / mid / treble weights crossfaded by one knob
    const float aLo = 1.0f - std::exp (-twoPi * 250.0f / (float) sr);
    const float aMid = 1.0f - std::exp (-twoPi * 2500.0f / (float) sr);
    const float wb = 0.3f + 1.2f * (1.0f - tone) * (1.0f - tone);
    const float wt = 0.3f + 1.2f * tone * tone;
    const float wm = 0.5f + 0.7f * (1.0f - std::abs (2.0f * tone - 1.0f));

    for (int c = 0; c < chs; ++c)
    {
        auto* d = block.getChannelPointer ((size_t) c);
        auto ci = (size_t) c;
        for (size_t i = 0; i < block.getNumSamples(); ++i)
        {
            float x = d[i];
            toneLo[ci] += aLo * (x - toneLo[ci]);
            toneMid[ci] += aMid * (x - toneMid[ci]);
            float y = toneLo[ci] * wb + (toneMid[ci] - toneLo[ci]) * wm + (x - toneMid[ci]) * wt;

            // dc blocker, asymmetric clipping adds offset
            float o = y - dcX[ci] + 0.995f * dcY[ci];
            dcX[ci] = y;
            dcY[ci] = o;
            d[i] = o * level;
        }
    }
}

const juce::String KaveenaRamkissoonAssignment3::getName() const { return JucePlugin_Name; }

bool KaveenaRamkissoonAssignment3::acceptsMidi() const
{
   #if JucePlugin_WantsMidiInput
    return true;
   #else
    return false;
   #endif
}

bool KaveenaRamkissoonAssignment3::producesMidi() const
{
   #if JucePlugin_ProducesMidiOutput
    return true;
   #else
    return false;
   #endif
}

bool KaveenaRamkissoonAssignment3::isMidiEffect() const
{
   #if JucePlugin_IsMidiEffect
    return true;
   #else
    return false;
   #endif
}

double KaveenaRamkissoonAssignment3::getTailLengthSeconds() const { return 6.0; }

int KaveenaRamkissoonAssignment3::getNumPrograms() { return 1; }
int KaveenaRamkissoonAssignment3::getCurrentProgram() { return 0; }
void KaveenaRamkissoonAssignment3::setCurrentProgram (int) {}
const juce::String KaveenaRamkissoonAssignment3::getProgramName (int) { return {}; }
void KaveenaRamkissoonAssignment3::changeProgramName (int, const juce::String&) {}

bool KaveenaRamkissoonAssignment3::hasEditor() const { return true; }

juce::AudioProcessorEditor* KaveenaRamkissoonAssignment3::createEditor()
{
    return new KaveenaRamkissoonAssignment3Editor (*this);
}

void KaveenaRamkissoonAssignment3::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void KaveenaRamkissoonAssignment3::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            irDirty = true;
            conDirty = true;
            triggerAsyncUpdate();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KaveenaRamkissoonAssignment3();
}
