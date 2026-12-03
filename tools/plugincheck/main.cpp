// plugincheck: an offline test host for plugins under development.
//
// It loads a built VST3 the way a DAW does, renders test signals through it and writes
// what it heard (WAV files) and what it found (report.md, report.json).
//
//   plugincheck <plugin.vst3> [--out DIR] [--baseline DIR] [--quick] [--seed N]
//                             [--set NAME_OR_INDEX=VALUE ...]
//   plugincheck <plugin.vst3> --list-params
//
//   --out DIR         where to write WAVs and reports (default: ./plugincheck-out)
//   --baseline DIR    compare every WAV with the same file in DIR (an earlier accepted run)
//   --quick           shorter renders, for a fast check while iterating
//   --seed N          seed for noise and random parameter moves (default 1)
//   --set P=V         hold parameter P (index or name) at normalised value V (0..1) in every
//                     test, e.g. to test one mode. Repeatable.
//   --list-params     print every parameter with its index, name, value and default, then exit
//
// Exit code: 0 no FAIL, 1 at least one FAIL, 2 could not load or run.
// A crash inside the plugin ends the program; the last "running:" line shows where.

#include <juce_audio_processors_headless/juce_audio_processors_headless.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <vector>

using namespace juce;

namespace
{
//==============================================================================
// Results

enum class Status { pass, info, warn, fail };

const char* statusText (Status s)
{
    switch (s)
    {
        case Status::pass: return "PASS";
        case Status::info: return "INFO";
        case Status::warn: return "WARN";
        case Status::fail: return "FAIL";
    }
    return "?";
}

struct Result
{
    String id, title;
    Status status = Status::pass;
    String summary;
    StringArray details;
};

struct Report
{
    std::vector<Result> results;

    void add (Result r)
    {
        std::cout << "[" << statusText (r.status) << "] " << r.title << " - " << r.summary << std::endl;
        for (auto& d : r.details)
            std::cout << "       " << d << std::endl;
        results.push_back (std::move (r));
    }

    bool anyFail() const
    {
        return std::any_of (results.begin(), results.end(), [] (auto& r) { return r.status == Status::fail; });
    }
};

void running (const String& what) { std::cout << "running: " << what << std::endl; }

//==============================================================================
// Levels

double toDb (double x) { return x > 0.0 ? 20.0 * std::log10 (x) : -999.0; }
double fromDb (double db) { return std::pow (10.0, db / 20.0); }
String db (double v) { return v <= -998.0 ? String ("-inf") : String (v, 1); }

struct Stats
{
    double peak = 0, sumSq = 0, sum = 0, maxJump = 0, sumJumpSq = 0;
    int64 n = 0, nonFinite = 0;

    double peakDb() const { return toDb (peak); }
    double rmsDb() const  { return n > 0 ? toDb (std::sqrt (sumSq / (double) n)) : -999.0; }
    double dc() const     { return n > 0 ? sum / (double) n : 0.0; }
    // A steady signal has sample-to-sample jumps of similar size; a click is one jump far
    // larger than the rest. Ratio of the largest jump to the RMS jump.
    double clickRatio() const
    {
        const auto rmsJump = n > 1 ? std::sqrt (sumJumpSq / (double) n) : 0.0;
        return rmsJump > 1e-9 ? maxJump / rmsJump : 0.0;
    }
};

Stats analyse (const AudioBuffer<float>& b, int start = 0, int end = -1)
{
    Stats s;
    if (end < 0 || end > b.getNumSamples())
        end = b.getNumSamples();
    start = jlimit (0, end, start);

    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        const auto* d = b.getReadPointer (ch);
        float prev = start > 0 && std::isfinite (d[start - 1]) ? d[start - 1] : d[start];
        for (int i = start; i < end; ++i)
        {
            const auto x = d[i];
            if (! std::isfinite (x)) { ++s.nonFinite; continue; }
            s.peak = std::max (s.peak, (double) std::abs (x));
            s.sumSq += (double) x * x;
            s.sum += x;
            const auto jump = (double) std::abs (x - prev);
            s.maxJump = std::max (s.maxJump, jump);
            s.sumJumpSq += jump * jump;
            prev = x;
            ++s.n;
        }
    }
    return s;
}

struct Diff
{
    double maxDiff = 0, refPeak = 0;
    bool nonFiniteMismatch = false, shapeMismatch = false;

    bool identical() const { return ! nonFiniteMismatch && ! shapeMismatch && maxDiff == 0.0; }
    double absDb() const   { return toDb (maxDiff); }
    double relDb() const   { return refPeak > 0 ? toDb (maxDiff / refPeak) : toDb (maxDiff); }
    String describe() const
    {
        if (shapeMismatch)     return "different length or channel count";
        if (nonFiniteMismatch) return "one has NaN/inf where the other does not";
        if (identical())       return "identical";
        return "differs, peak difference " + db (absDb()) + " dBFS (" + db (relDb()) + " dB below the output)";
    }
};

Diff compare (const AudioBuffer<float>& ref, const AudioBuffer<float>& other)
{
    Diff d;
    if (ref.getNumChannels() != other.getNumChannels() || ref.getNumSamples() != other.getNumSamples())
        d.shapeMismatch = true;

    const auto chans = std::min (ref.getNumChannels(), other.getNumChannels());
    const auto len = std::min (ref.getNumSamples(), other.getNumSamples());
    for (int ch = 0; ch < chans; ++ch)
    {
        const auto* a = ref.getReadPointer (ch);
        const auto* b = other.getReadPointer (ch);
        for (int i = 0; i < len; ++i)
        {
            const bool fa = std::isfinite (a[i]), fb = std::isfinite (b[i]);
            if (fa != fb) { d.nonFiniteMismatch = true; continue; }
            if (! fa) continue;
            d.refPeak = std::max (d.refPeak, (double) std::abs (a[i]));
            d.maxDiff = std::max (d.maxDiff, (double) std::abs (a[i] - b[i]));
        }
    }
    return d;
}

//==============================================================================
// Files

bool writeWav (const File& f, const AudioBuffer<float>& b, double sampleRate)
{
    f.deleteFile();
    auto fileStream = std::make_unique<FileOutputStream> (f);
    if (fileStream->failedToOpen())
        return false;

    std::unique_ptr<OutputStream> stream (fileStream.release());
    WavAudioFormat wav;
    const auto options = AudioFormatWriterOptions{}
                             .withSampleRate (sampleRate)
                             .withNumChannels (b.getNumChannels())
                             .withBitsPerSample (32)
                             .withSampleFormat (AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = wav.createWriterFor (stream, options);
    return writer != nullptr && writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

bool readWav (const File& f, AudioBuffer<float>& b)
{
    AudioFormatManager afm;
    afm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader (afm.createReaderFor (f));
    if (reader == nullptr)
        return false;
    b.setSize ((int) reader->numChannels, (int) reader->lengthInSamples);
    return reader->read (&b, 0, (int) reader->lengthInSamples, 0, true, true);
}

//==============================================================================
// Test signals (stereo)

AudioBuffer<float> silence (int len)
{
    AudioBuffer<float> b (2, len);
    b.clear();
    return b;
}

void applyFades (AudioBuffer<float>& b, double sr)
{
    const auto fade = std::min (b.getNumSamples() / 4, (int) (0.01 * sr));
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        b.applyGainRamp (ch, 0, fade, 0.0f, 1.0f);
        b.applyGainRamp (ch, b.getNumSamples() - fade, fade, 1.0f, 0.0f);
    }
}

AudioBuffer<float> impulse (int len, double sr)
{
    auto b = silence (len);
    const auto at = std::min (len - 1, (int) (0.1 * sr));
    b.setSample (0, at, 1.0f);
    b.setSample (1, at, 1.0f);
    return b;
}

AudioBuffer<float> sine (int len, double sr, double freq, double levelDb)
{
    AudioBuffer<float> b (2, len);
    const auto amp = (float) fromDb (levelDb);
    for (int i = 0; i < len; ++i)
    {
        const auto v = amp * (float) std::sin (MathConstants<double>::twoPi * freq * i / sr);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    applyFades (b, sr);
    return b;
}

AudioBuffer<float> sweep (int len, double sr, double levelDb)
{
    AudioBuffer<float> b (2, len);
    const auto f1 = 20.0, f2 = std::min (20000.0, 0.45 * sr);
    const auto T = len / sr, k = std::log (f2 / f1);
    const auto amp = (float) fromDb (levelDb);
    for (int i = 0; i < len; ++i)
    {
        const auto t = i / sr;
        const auto phase = MathConstants<double>::twoPi * f1 * T / k * (std::exp (t / T * k) - 1.0);
        const auto v = amp * (float) std::sin (phase);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    applyFades (b, sr);
    return b;
}

const double probeTones[] = { 100.0, 1000.0, 5000.0, 12000.0 };
const double probeAllowanceDb[] = { 1.0, 1.0, 2.0, 3.0 }; // allowed spread across sample rates

// Four steady sines at once, each at -24 dBFS: a quick frequency-response probe.
AudioBuffer<float> multitone (int len, double sr)
{
    AudioBuffer<float> b (2, len);
    b.clear();
    const auto amp = (float) fromDb (-24.0);
    for (auto f : probeTones)
        for (int i = 0; i < len; ++i)
        {
            const auto v = amp * (float) std::sin (MathConstants<double>::twoPi * f * i / sr);
            b.addSample (0, i, v);
            b.addSample (1, i, v);
        }
    applyFades (b, sr);
    return b;
}

// Level (dBFS, as a sine amplitude) of one frequency in [start, end) of channel 0,
// by Hann-windowed correlation: other tones and harmonics barely leak in.
double toneLevelDb (const AudioBuffer<float>& b, double sr, double freq, int start, int end)
{
    double re = 0, im = 0, wsum = 0;
    const auto* d = b.getReadPointer (0);
    const auto n = end - start;
    for (int i = 0; i < n; ++i)
    {
        const auto x = (double) d[start + i];
        if (! std::isfinite (x)) continue;
        const auto w = 0.5 - 0.5 * std::cos (MathConstants<double>::twoPi * i / (n - 1));
        const auto ph = MathConstants<double>::twoPi * freq * (start + i) / sr;
        re += w * x * std::cos (ph);
        im += w * x * std::sin (ph);
        wsum += w;
    }
    return toDb (2.0 * std::sqrt (re * re + im * im) / wsum);
}

AudioBuffer<float> noise (int len, double rmsDb, uint32 seed)
{
    AudioBuffer<float> b (2, len);
    std::mt19937 rng (seed);
    const auto a = (float) (fromDb (rmsDb) * std::sqrt (3.0));
    std::uniform_real_distribution<float> dist (-a, a);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < len; ++i)
            b.setSample (ch, i, dist (rng));
    return b;
}

// Short noise bursts with silence between: shows clicks at onsets and how tails decay.
AudioBuffer<float> bursts (int len, double sr, uint32 seed)
{
    auto b = noise (len, -12.0, seed);
    const auto period = (int) (0.5 * sr), on = (int) (0.1 * sr), ramp = (int) (0.002 * sr);
    for (int start = 0; start < len; start += period)
    {
        const auto end = std::min (len, start + on);
        for (int ch = 0; ch < 2; ++ch)
        {
            b.applyGainRamp (ch, start, std::min (ramp, end - start), 0.0f, 1.0f);
            if (end - ramp > start)
                b.applyGainRamp (ch, end - ramp, ramp, 1.0f, 0.0f);
            if (end < std::min (len, start + period))
                b.clear (ch, end, std::min (len, start + period) - end);
        }
    }
    return b;
}

//==============================================================================
// Hosting

struct FakePlayHead final : public AudioPlayHead
{
    double sampleRate = 48000.0, bpm = 120.0;
    int64 position = 0;

    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo info;
        const auto ppq = (double) position / sampleRate * bpm / 60.0;
        info.setBpm (bpm);
        info.setIsPlaying (true);
        info.setTimeInSamples (position);
        info.setTimeInSeconds ((double) position / sampleRate);
        info.setPpqPosition (ppq);
        info.setPpqPositionOfLastBarStart (std::floor (ppq / 4.0) * 4.0);
        info.setTimeSignature (TimeSignature { 4, 4 });
        return info;
    }
};

struct Options
{
    File plugin, outDir, baselineDir;
    bool hasBaseline = false, quick = false, listParams = false;
    uint32 seed = 1;
    StringPairArray fixed; // parameter -> normalised value
};

struct Instance
{
    FakePlayHead playHead; // declared first so it outlives the plugin
    std::unique_ptr<AudioPluginInstance> plugin;
    int numIn = 0, numOut = 0, maxBlock = 512;
    double sampleRate = 48000.0;

    ~Instance()
    {
        if (plugin != nullptr)
            plugin->releaseResources();
    }
};

std::vector<AudioProcessorParameter*> automatableParameters (AudioPluginInstance& p)
{
    std::vector<AudioProcessorParameter*> out;
    auto* bypass = p.getBypassParameter();
    for (auto* param : p.getParameters())
        if (param != bypass && param->isAutomatable() && ! param->isMetaParameter())
            out.push_back (param);
    return out;
}

AudioProcessorParameter* findParameter (AudioPluginInstance& p, const String& key)
{
    auto params = p.getParameters();
    if (key.containsOnly ("0123456789"))
    {
        const auto index = key.getIntValue();
        return isPositiveAndBelow (index, params.size()) ? params[index] : nullptr;
    }
    for (auto* param : params)
        if (param->getName (256).equalsIgnoreCase (key.replaceCharacter ('_', ' '))
            || param->getName (256).equalsIgnoreCase (key))
            return param;
    return nullptr;
}

class Host
{
public:
    explicit Host (const Options& o) : options (o)
    {
        addHeadlessDefaultFormatsToManager (formats);
        for (auto* format : formats.getFormats())
        {
            OwnedArray<PluginDescription> found;
            format->findAllTypesForFile (found, options.plugin.getFullPathName());
            if (! found.isEmpty())
            {
                description = *found.getFirst();
                loaded = true;
                return;
            }
        }
    }

    bool loaded = false;
    PluginDescription description;

    std::unique_ptr<Instance> create (double sampleRate, int maxBlock, String& error)
    {
        auto inst = std::make_unique<Instance>();
        inst->plugin = formats.createPluginInstance (description, sampleRate, maxBlock, error);
        if (inst->plugin == nullptr)
            return nullptr;

        auto& p = *inst->plugin;
        p.disableNonMainBuses();
        auto layout = p.getBusesLayout();
        if (! layout.inputBuses.isEmpty())  layout.inputBuses.getReference (0) = AudioChannelSet::stereo();
        if (! layout.outputBuses.isEmpty()) layout.outputBuses.getReference (0) = AudioChannelSet::stereo();
        if (p.checkBusesLayoutSupported (layout))
            p.setBusesLayout (layout);

        inst->playHead.sampleRate = sampleRate;
        p.setPlayHead (&inst->playHead);

        for (auto& key : options.fixed.getAllKeys())
            if (auto* param = findParameter (p, key))
                param->setValue (jlimit (0.0f, 1.0f, options.fixed[key].getFloatValue()));

        p.setRateAndBufferSizeDetails (sampleRate, maxBlock);
        p.prepareToPlay (sampleRate, maxBlock);

        inst->numIn = p.getTotalNumInputChannels();
        inst->numOut = p.getTotalNumOutputChannels();
        inst->maxBlock = maxBlock;
        inst->sampleRate = sampleRate;
        return inst;
    }

private:
    const Options& options;
    AudioPluginFormatManager formats;
};

struct Job
{
    const AudioBuffer<float>* input = nullptr;   // may be null (instruments)
    int length = 0;                               // samples to render
    std::vector<std::pair<int, MidiMessage>> midi; // sample position, message
    std::function<int (int)> blockSize;           // block index -> size; null = max
    std::function<void (AudioPluginInstance&, int)> beforeBlock;
};

struct Rendered
{
    AudioBuffer<float> audio;
    std::vector<double> load; // per block: processing time / real time of the block
};

Rendered render (Instance& inst, const Job& job)
{
    auto& p = *inst.plugin;
    Rendered r;
    r.audio.setSize (std::max (1, inst.numOut), job.length);
    r.audio.clear();

    const auto chans = std::max ({ inst.numIn, inst.numOut, 1 });
    AudioBuffer<float> io (chans, inst.maxBlock);
    MidiBuffer midi;
    size_t nextEvent = 0;

    for (int pos = 0, block = 0; pos < job.length; ++block)
    {
        auto n = job.blockSize ? job.blockSize (block) : inst.maxBlock;
        n = jlimit (1, std::min (inst.maxBlock, job.length - pos), n);

        io.setSize (chans, n, false, false, true);
        io.clear();
        if (job.input != nullptr && job.input->getNumChannels() > 0)
            for (int ch = 0; ch < inst.numIn; ++ch)
            {
                const auto srcCh = ch % job.input->getNumChannels();
                const auto avail = std::max (0, std::min (n, job.input->getNumSamples() - pos));
                if (avail > 0)
                    io.copyFrom (ch, 0, *job.input, srcCh, pos, avail);
            }

        midi.clear();
        while (nextEvent < job.midi.size() && job.midi[nextEvent].first < pos + n)
        {
            midi.addEvent (job.midi[nextEvent].second, std::max (0, job.midi[nextEvent].first - pos));
            ++nextEvent;
        }

        if (job.beforeBlock)
            job.beforeBlock (p, block);

        inst.playHead.position = pos;
        const auto t0 = std::chrono::steady_clock::now();
        p.processBlock (io, midi);
        const auto t1 = std::chrono::steady_clock::now();
        r.load.push_back (std::chrono::duration<double> (t1 - t0).count() / (n / inst.sampleRate));

        for (int ch = 0; ch < inst.numOut; ++ch)
            r.audio.copyFrom (ch, pos, io, ch, 0, n);
        pos += n;
    }
    return r;
}

struct LoadStats { double mean = 0, p99 = 0, worst = 0; };

LoadStats loadStats (std::vector<double> v, size_t skipFirst = 0)
{
    LoadStats s;
    if (v.size() <= skipFirst)
        return s;
    v.erase (v.begin(), v.begin() + (long) skipFirst);
    std::sort (v.begin(), v.end());
    for (auto x : v) s.mean += x;
    s.mean /= (double) v.size();
    s.p99 = v[std::min (v.size() - 1, (size_t) (0.99 * (double) v.size()))];
    s.worst = v.back();
    return s;
}

String pct (double x) { return String (x * 100.0, 2) + " %"; }

//==============================================================================
// The checks

class Checker
{
public:
    Checker (Host& h, const Options& o, Report& r) : host (h), options (o), report (r) {}

    bool run()
    {
        if (! checkLoad())
            return false;

        if (numOut == 0)
        {
            report.add ({ "audio", "Audio checks", Status::info, "no audio outputs (MIDI effect): audio checks skipped", {} });
            return true;
        }

        checkSignals();
        const bool repeatable = checkRepeatable();
        checkBlockSizes (repeatable);
        checkSampleRates();
        checkAutomation();
        checkState (repeatable);
        checkRestart();
        if (options.hasBaseline)
            checkBaseline (repeatable);
        return true;
    }

private:
    Host& host;
    const Options& options;
    Report& report;

    static constexpr double sr = 48000.0;
    static constexpr int block = 512;
    bool instrument = false;
    int numIn = 0, numOut = 0;
    double tailSeconds = 0;
    double freshSilencePeakDb = -999.0;
    double repeatDiffDb = -999.0; // peak difference between two identical runs (dBFS)

    // A difference means something when the plugin is repeatable, or when it is clearly
    // larger than what two identical runs already differ by.
    bool meaningful (const Diff& d, bool repeatable) const
    {
        if (d.identical()) return false;
        if (d.nonFiniteMismatch || d.shapeMismatch) return true;
        if (d.relDb() <= -60.0) return false;
        return repeatable || d.absDb() > repeatDiffDb + 10.0;
    }

    int seconds (double s) const { return (int) (s * sr * (options.quick ? 0.4 : 1.0)); }

    std::unique_ptr<Instance> make (double rate = sr, int maxBlock = block)
    {
        String error;
        auto inst = host.create (rate, maxBlock, error);
        if (inst == nullptr)
            throw std::runtime_error (("could not create an instance: " + error).toStdString());
        return inst;
    }

    void save (const String& name, const AudioBuffer<float>& audio, double rate = sr)
    {
        writeWav (options.outDir.getChildFile (name + ".wav"), audio, rate);
    }

    static std::vector<std::pair<int, MidiMessage>> chord (int at, int offAt, std::initializer_list<int> notes)
    {
        std::vector<std::pair<int, MidiMessage>> ev;
        for (auto n : notes) ev.push_back ({ at, MidiMessage::noteOn (1, n, (uint8) 100) });
        for (auto n : notes) ev.push_back ({ offAt, MidiMessage::noteOff (1, n) });
        return ev;
    }

    // The standard "program material" for comparisons: noise for effects, a held chord for instruments.
    Job standardJob (const AudioBuffer<float>& noiseIn, int len) const
    {
        Job j;
        j.length = len;
        if (instrument)
            j.midi = chord (0, len * 3 / 4, { 48, 52, 55, 60 });
        else
            j.input = &noiseIn;
        return j;
    }

    //--------------------------------------------------------------------------
    bool checkLoad()
    {
        running ("load");
        String error;
        auto inst = host.create (sr, block, error);
        if (inst == nullptr)
        {
            report.add ({ "load", "Load", Status::fail, "plugin failed to load: " + error, {} });
            return false;
        }

        auto& p = *inst->plugin;
        const auto& d = host.description;
        numIn = inst->numIn;
        numOut = inst->numOut;
        instrument = d.isInstrument || (numIn == 0 && p.acceptsMidi());
        tailSeconds = p.getTailLengthSeconds();
        if (! std::isfinite (tailSeconds) || tailSeconds < 0) tailSeconds = 10.0;
        tailSeconds = std::min (tailSeconds, 10.0);

        StringArray info;
        info.add ("name: " + d.name + " (" + d.pluginFormatName + ", " + d.manufacturerName + ", version " + d.version + ")");
        info.add ("type: " + String (instrument ? "instrument" : "effect")
                  + ", inputs " + String (numIn) + ", outputs " + String (numOut)
                  + ", MIDI in " + String (p.acceptsMidi() ? "yes" : "no"));
        info.add ("parameters: " + String (p.getParameters().size()) + " (" + String ((int) automatableParameters (p).size()) + " automatable)");
        info.add ("latency: " + String (p.getLatencySamples()) + " samples, tail: " + String (p.getTailLengthSeconds(), 2) + " s");
        report.add ({ "load", "Load", Status::pass, "loaded " + d.name, info });
        return true;
    }

    //--------------------------------------------------------------------------
    struct Case { String name; Job job; AudioBuffer<float> input; int releaseAt = -1; };

    void checkSignals()
    {
        running ("test signals");
        const auto len = seconds (3.0);
        const auto tail = (int) ((tailSeconds + 1.0) * sr);
        std::vector<Case> cases;

        if (! instrument)
        {
            cases.push_back ({ "silence", {}, silence (len) });
            cases.push_back ({ "impulse", {}, impulse (len, sr) });
            cases.push_back ({ "sine-1k", {}, sine (len, sr, 1000.0, -12.0) });
            cases.push_back ({ "sweep", {}, sweep (len, sr, -12.0) });
            cases.push_back ({ "noise", {}, noise (len, -18.0, options.seed) });
            cases.push_back ({ "bursts", {}, bursts (len, sr, options.seed) });
            for (auto& c : cases) { c.job.input = &c.input; c.job.length = len + tail; c.releaseAt = len; }
        }
        else
        {
            const auto hold = len * 2 / 3;
            Case none { "silence", {}, {} };
            none.job.length = len;
            cases.push_back (std::move (none));

            auto add = [&] (String name, std::vector<std::pair<int, MidiMessage>> ev, int releaseAt)
            {
                Case c { name, {}, {} };
                std::sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.first < b.first; });
                c.job.midi = std::move (ev);
                c.job.length = releaseAt + tail;
                c.releaseAt = releaseAt;
                cases.push_back (std::move (c));
            };
            add ("chord", chord (0, hold, { 48, 52, 55, 60 }), hold);
            add ("note-low", chord (0, hold, { 28 }), hold);
            add ("note-high", chord (0, hold, { 96 }), hold);

            std::vector<std::pair<int, MidiMessage>> fast;
            const auto step = (int) (0.06 * sr);
            int t = 0;
            for (int i = 0; t + step < hold; ++i, t += step)
            {
                const auto note = 60 + (i * 5) % 24;
                fast.push_back ({ t, MidiMessage::noteOn (1, note, (uint8) 100) });
                fast.push_back ({ t + step / 2, MidiMessage::noteOff (1, note) });
            }
            add ("fast-notes", fast, t);

            std::vector<std::pair<int, MidiMessage>> many;
            for (int i = 0; i < 32; ++i) many.push_back ({ i * 32, MidiMessage::noteOn (1, 36 + i * 2, (uint8) 110) });
            for (int i = 0; i < 32; ++i) many.push_back ({ hold, MidiMessage::noteOff (1, 36 + i * 2) });
            add ("32-notes", many, hold);
        }

        for (auto& c : cases)
        {
            auto inst = make();
            const auto out = render (*inst, c.job);
            save (c.name, out.audio);
            judgeSignal (c, out.audio, c.input);
        }
    }

    void judgeSignal (const Case& c, const AudioBuffer<float>& out, const AudioBuffer<float>& in)
    {
        const auto all = analyse (out);
        Status status = Status::pass;
        StringArray notes;
        auto worse = [&] (Status s, const String& msg) { status = std::max (status, s); notes.add (msg); };

        if (all.nonFinite > 0)
            worse (Status::fail, String (all.nonFinite) + " NaN/inf samples in the output");
        if (all.peakDb() > 24.0)
            worse (Status::fail, "output peaks at " + db (all.peakDb()) + " dBFS: the plugin is blowing up");
        else if (all.peakDb() > 6.0)
            worse (Status::warn, "output peaks at " + db (all.peakDb()) + " dBFS: very hot, will clip in Bitwig");
        if (std::abs (all.dc()) > 0.01)
            worse (Status::warn, "DC offset " + db (toDb (std::abs (all.dc()))) + " dBFS");

        const bool isSilenceCase = c.name == "silence";
        if (isSilenceCase)
        {
            freshSilencePeakDb = all.peakDb();
            if (all.peakDb() > -90.0)
                worse (Status::warn, "makes sound with no input/notes (peak " + db (all.peakDb())
                                         + " dBFS): noise, DC, or leftover state");
        }
        else if (all.peakDb() < -120.0)
        {
            worse (Status::warn, "no output at all");
        }

        if (c.releaseAt >= 0 && ! isSilenceCase)
        {
            // After the input stops (or the notes are released) and the tail has had its time,
            // the output should have died away.
            const auto lastHalf = (int) (0.5 * sr);
            const auto end = analyse (out, out.getNumSamples() - lastHalf);
            const auto before = analyse (out, out.getNumSamples() - 2 * lastHalf, out.getNumSamples() - lastHalf);
            if (end.peakDb() > -70.0)
            {
                const bool growing = end.rmsDb() >= before.rmsDb() - 1.0;
                worse (Status::warn, String (instrument ? "notes don't stop" : "output doesn't die away")
                                         + ": " + db (end.peakDb()) + " dBFS in the last 0.5 s"
                                         + (growing ? " and not decaying (stuck notes, feedback, or tail length reported too short)" : ""));
            }
        }

        if (c.name == "sine-1k")
        {
            const auto skip = (int) (0.05 * sr);
            const auto steady = analyse (out, skip, c.releaseAt - skip);
            const auto steadyIn = analyse (in, skip, c.releaseAt - skip);
            notes.add ("gain at 1 kHz: " + db (steady.rmsDb() - steadyIn.rmsDb()) + " dB");
            if (steady.clickRatio() > 4.0 && steady.peakDb() > -80.0)
                worse (Status::warn, "possible clicks in a steady sine (largest jump " + String (steady.clickRatio(), 1)
                                         + "x the typical one): listen to sine-1k.wav");
        }

        notes.insert (0, "peak " + db (all.peakDb()) + " dBFS, rms " + db (all.rmsDb()) + " dBFS -> " + c.name + ".wav");
        // notes[0] is the level line; the findings follow it.
        const auto findings = notes.size() - 1 - (c.name == "sine-1k" ? 1 : 0);
        String summary = "ok";
        if (status != Status::pass)
        {
            for (int k = 1; k < notes.size(); ++k)
                if (! notes[k].startsWith ("gain at")) { summary = notes[k]; break; }
            if (findings > 1)
                summary << " (+" << (findings - 1) << " more)";
        }
        report.add ({ "signal-" + c.name, "Signal: " + c.name, status, summary, notes });
    }

    //--------------------------------------------------------------------------
    bool checkRepeatable()
    {
        running ("repeatability");
        const auto in = noise (seconds (2.0), -18.0, options.seed);
        auto a = make(); auto b = make();
        const auto ra = render (*a, standardJob (in, in.getNumSamples()));
        const auto rb = render (*b, standardJob (in, in.getNumSamples()));
        const auto d = compare (ra.audio, rb.audio);
        repeatDiffDb = d.absDb();
        if (d.identical())
        {
            report.add ({ "repeatable", "Repeatable output", Status::pass, "two fresh instances give identical output", {} });
            return true;
        }
        report.add ({ "repeatable", "Repeatable output", Status::warn,
                      "two fresh instances given the same input " + d.describe(),
                      { "Expected if the plugin uses random modulation or noise. Otherwise look for uninitialised memory,",
                        "or static/global variables shared between instances (two copies in one Bitwig project would interfere).",
                        "Comparisons below only flag differences well above this run-to-run difference." } });
        return false;
    }

    //--------------------------------------------------------------------------
    void checkBlockSizes (bool repeatable)
    {
        running ("buffer sizes");
        const auto in = noise (seconds (2.0), -18.0, options.seed);
        auto ref = make();
        const auto refOut = render (*ref, standardJob (in, in.getNumSamples())).audio;

        struct Variant { String name; std::function<int (int)> size; };
        std::mt19937 rng (options.seed);
        std::vector<int> irregular (100000);
        for (auto& v : irregular) v = std::uniform_int_distribution<int> (1, block) (rng);
        irregular[1] = 1; irregular[2] = 3;

        std::vector<Variant> variants {
            { "64",  [] (int) { return 64; } },
            { "32",  [] (int) { return 32; } },
            { "irregular 1..512", [irregular] (int i) { return irregular[(size_t) i % irregular.size()]; } },
        };

        Status status = Status::pass;
        StringArray notes;
        for (auto& v : variants)
        {
            auto inst = make();
            auto job = standardJob (in, in.getNumSamples());
            job.blockSize = v.size;
            const auto out = render (*inst, job).audio;
            const auto s = analyse (out);
            const auto d = compare (refOut, out);
            notes.add ("blocks of " + v.name + ": " + d.describe());
            if (s.nonFinite > 0)
                status = Status::fail, notes.add ("  NaN/inf with blocks of " + v.name);
            else if (meaningful (d, repeatable))
                status = std::max (status, Status::warn);
            if (v.name.startsWith ("irregular"))
                save ("blocksize-irregular", out);
        }

        String summary = status == Status::fail ? "NaN/inf with small or odd buffer sizes"
                       : status == Status::warn ? "output changes with buffer size (Bitwig uses varying sizes): listen to blocksize-irregular.wav"
                       : ! repeatable ? "no crashes or NaN; differences within the plugin's run-to-run variation"
                       : "same output at every buffer size tested";
        report.add ({ "blocksize", "Buffer sizes", status, summary, notes });
    }

    //--------------------------------------------------------------------------
    void checkSampleRates()
    {
        running ("sample rates");
        StringArray notes;
        Status status = Status::pass;
        String summary = "response steady across 44.1 to 96 kHz, at default and random settings";

        // Two passes: default settings, then one random setting (kept away from the extremes)
        // applied identically at every rate. Filters and delays often only show a hard-coded
        // rate once they are actually doing something.
        std::vector<float> randomValues;
        {
            std::mt19937 rng (options.seed + 11);
            std::uniform_real_distribution<float> value (0.2f, 0.8f);
            for (int i = 0; i < 4096; ++i) randomValues.push_back (value (rng));
        }

        for (int pass = 0; pass < 2; ++pass)
        {
            notes.add (pass == 0 ? "default settings:" : "random settings (same at every rate):");
            std::vector<std::vector<double>> levels; // [rate][measure]
            std::vector<String> measureNames;

            for (auto rate : { 44100.0, 48000.0, 88200.0, 96000.0 })
            {
                auto inst = make (rate, block);
                if (pass == 1)
                {
                    const auto params = automatableParameters (*inst->plugin);
                    for (size_t k = 0; k < params.size(); ++k)
                        params[k]->setValue (randomValues[k % randomValues.size()]);
                }

                const auto len = (int) (rate * (options.quick ? 0.8 : 1.5));
                const auto skip = (int) (0.2 * rate);
                Job job;
                job.length = len;
                AudioBuffer<float> in;
                if (instrument)
                    job.midi = chord (0, len, { 69 });  // A4
                else
                {
                    in = multitone (len, rate);
                    job.input = &in;
                }
                const auto out = render (*inst, job).audio;
                const auto s = analyse (out, skip, len - skip);
                if (s.nonFinite > 0) status = Status::fail;

                std::vector<double> m;
                String line = "  " + String (rate / 1000.0, 1) + " kHz:";
                measureNames.clear();
                if (instrument)
                {
                    // Main frequency from upward zero crossings of channel 0, and the level.
                    int crossings = 0;
                    const auto* d = out.getReadPointer (0);
                    for (int i = skip + 1; i < len - skip; ++i)
                        if (d[i - 1] < 0.0f && d[i] >= 0.0f) ++crossings;
                    const auto freq = crossings / ((len - 2 * skip) / rate);
                    m.push_back (s.rmsDb());
                    m.push_back (freq);
                    measureNames = { "level", "pitch" };
                    line << " level " << db (s.rmsDb()) << " dBFS, ~" << String (roundToInt (freq)) << " Hz,";
                }
                else
                {
                    for (auto f : probeTones)
                    {
                        const auto lv = toneLevelDb (out, rate, f, skip, len - skip);
                        m.push_back (lv);
                        measureNames.push_back (f >= 1000.0 ? String (roundToInt (f / 1000.0)) + " kHz" : String (roundToInt (f)) + " Hz");
                        line << " " << measureNames.back() << " " << db (lv) << " dB,";
                    }
                }
                line << " latency " << inst->plugin->getLatencySamples() << (s.nonFinite > 0 ? ", NaN/inf!" : "");
                notes.add (line);
                levels.push_back (m);
            }

            if (status != Status::pass)
                continue;
            const auto where = String (pass == 0 ? " at default settings" : " at random settings");
            // Report the measure that exceeds its allowance by the most.
            double worstExcess = 0.0;
            for (size_t k = 0; k < measureNames.size(); ++k)
            {
                double lo = 1e9, hi = -1e9;
                for (auto& m : levels) { lo = std::min (lo, m[k]); hi = std::max (hi, m[k]); }
                if (measureNames[k] == "pitch")
                {
                    const auto excess = lo > 0 ? (hi - lo) / lo * 100.0 - 2.0 : 0.0; // percent over 2 %
                    if (excess > worstExcess && levels[0][0] > -100.0)
                    {
                        worstExcess = excess;
                        status = Status::warn;
                        summary = "pitch changes across sample rates" + where + " (" + String (roundToInt (lo)) + " to " + String (roundToInt (hi)) + " Hz): something assumes one rate";
                    }
                    continue;
                }
                // Simple filters legitimately drift a little near the top of the band, so allow more there.
                const auto allowance = instrument ? 1.0 : probeAllowanceDb[k];
                const auto excess = (hi - lo) - allowance;
                if (lo > -80.0 && excess > worstExcess)
                {
                    worstExcess = excess;
                    status = Status::warn;
                    summary = (instrument ? String ("level") : "response at " + measureNames[k]) + " changes by "
                              + String (hi - lo, 1) + " dB across sample rates" + where + ": something assumes one rate";
                }
            }
        }
        if (status == Status::fail)
            summary = "NaN/inf at some sample rate";
        report.add ({ "samplerate", "Sample rates", status, summary, notes });
    }

    //--------------------------------------------------------------------------
    void checkAutomation()
    {
        running ("automation stress and CPU");
        constexpr int smallBlock = 128;
        auto inst = make (sr, smallBlock);
        const auto params = automatableParameters (*inst->plugin);
        const auto steadyLen = seconds (2.0), moveLen = seconds (8.0), len = steadyLen + moveLen;
        const auto in = noise (len, -18.0, options.seed + 1);

        Job job;
        job.length = len;
        job.blockSize = [] (int) { return smallBlock; };
        if (instrument)
            for (int t = 0; t < len; t += (int) (0.5 * sr))
                for (auto& e : chord (t, t + (int) (0.4 * sr), { 48, 55, 60, 64 }))
                    job.midi.push_back (e);
        else
            job.input = &in;
        std::sort (job.midi.begin(), job.midi.end(), [] (auto& a, auto& b) { return a.first < b.first; });

        std::mt19937 rng (options.seed);
        std::uniform_real_distribution<float> value (0.0f, 1.0f);
        const auto firstMovingBlock = steadyLen / smallBlock;
        job.beforeBlock = [&] (AudioPluginInstance&, int b)
        {
            if (b < firstMovingBlock || params.empty())
                return;
            if ((b - firstMovingBlock) % 100 == 0)
                for (auto* p : params) p->setValue (value (rng));
            else
                for (int k = 0; k < 4; ++k)
                    params[std::uniform_int_distribution<size_t> (0, params.size() - 1) (rng)]->setValue (value (rng));
        };

        const auto out = render (*inst, job);
        save ("automation-stress", out.audio);

        std::vector<double> steady (out.load.begin(), out.load.begin() + std::min ((size_t) firstMovingBlock, out.load.size()));
        std::vector<double> moving (out.load.begin() + std::min ((size_t) firstMovingBlock, out.load.size()), out.load.end());
        const auto ls = loadStats (steady, 20), lm = loadStats (moving);
        const auto s = analyse (out.audio, steadyLen);

        Status status = Status::pass;
        StringArray notes;
        notes.add ("CPU at 128-sample buffers, 48 kHz, as share of real time (one core):");
        notes.add ("  steady:            mean " + pct (ls.mean) + ", 99th pct " + pct (ls.p99) + ", worst block " + pct (ls.worst));
        notes.add ("  knobs moving:      mean " + pct (lm.mean) + ", 99th pct " + pct (lm.p99) + ", worst block " + pct (lm.worst));
        notes.add ("  output while moving: peak " + db (s.peakDb()) + " dBFS -> automation-stress.wav");
        String summary = "no NaN or blow-ups with " + String ((int) params.size())
                         + (params.size() == 1 ? " parameter" : " parameters") + " moving at random";

        if (s.nonFinite > 0)
            status = Status::fail, summary = String (s.nonFinite) + " NaN/inf samples while parameters move";
        else if (s.peakDb() > 24.0)
            status = Status::fail, summary = "output blows up (" + db (s.peakDb()) + " dBFS) while parameters move";
        else if (s.peakDb() > 6.0)
            status = Status::warn, summary = "output reaches " + db (s.peakDb()) + " dBFS while parameters move";

        if (lm.worst > 0.7 || ls.worst > 0.7)
            status = std::max (status, Status::warn), notes.add ("a single block took over 70 % of its real time: risk of dropouts at small buffers");
        else if (lm.mean > 0.2 || ls.mean > 0.2)
            status = std::max (status, Status::warn), notes.add ("heavy: over 20 % of a core on average");
        if (status == Status::warn && summary.startsWith ("no NaN"))
            summary = "CPU: worst block " + pct (std::max (lm.worst, ls.worst)) + ", mean " + pct (std::max (lm.mean, ls.mean));
        report.add ({ "automation", "Automation stress and CPU", status, summary, notes });
    }

    //--------------------------------------------------------------------------
    void checkState (bool repeatable)
    {
        running ("save and reload (project state)");
        auto a = make();
        const auto params = automatableParameters (*a->plugin);
        std::mt19937 rng (options.seed + 7);
        std::uniform_real_distribution<float> value (0.0f, 1.0f);
        for (auto* p : params) p->setValue (value (rng));

        // Hosts deliver parameter changes with the next process call; run one block first.
        {
            Job settle; settle.length = block;
            render (*a, settle);
        }

        MemoryBlock state;
        a->plugin->getStateInformation (state);

        auto b = make();
        b->plugin->setStateInformation (state.getData(), (int) state.getSize());
        {
            Job settle; settle.length = block;
            render (*b, settle);
        }

        Status status = Status::pass;
        StringArray notes, wrong;
        notes.add ("state size: " + String ((int) state.getSize()) + " bytes, " + String ((int) params.size()) + " parameters set at random");
        if (state.isEmpty())
            status = Status::fail, notes.add ("getStateInformation saved nothing: Bitwig projects will reopen with default settings");

        const auto paramsA = a->plugin->getParameters(), paramsB = b->plugin->getParameters();
        for (int i = 0; i < std::min (paramsA.size(), paramsB.size()); ++i)
        {
            if (paramsA[i] == a->plugin->getBypassParameter()) continue;
            // The host remembers the exact value it sent, while the plugin may snap it to a step
            // (whole Hz, a choice); so compare the displayed values, and the raw ones only loosely.
            const auto va = paramsA[i]->getValue(), vb = paramsB[i]->getValue();
            const auto ta = paramsA[i]->getText (va, 32), tb = paramsB[i]->getText (vb, 32);
            if (ta != tb && std::abs (va - vb) > 1e-3f)
                wrong.add (paramsA[i]->getName (64) + ": saved " + ta + ", reloaded " + tb);
        }
        if (! wrong.isEmpty())
        {
            status = Status::fail;
            notes.add ("parameters that come back different after reload:");
            for (auto& w : wrong) notes.add ("  " + w);
        }

        String soundNote;
        if (wrong.isEmpty() && ! state.isEmpty())
        {
            a->plugin->releaseResources();
            a->plugin->prepareToPlay (sr, block);
            a->plugin->reset();
            b->plugin->releaseResources();
            b->plugin->prepareToPlay (sr, block);
            b->plugin->reset();
            const auto in = noise (seconds (1.5), -18.0, options.seed);
            const auto d = compare (render (*a, standardJob (in, in.getNumSamples())).audio,
                                    render (*b, standardJob (in, in.getNumSamples())).audio);
            notes.add ("sound after reload: " + d.describe());
            if (meaningful (d, repeatable))
                status = std::max (status, Status::warn), soundNote = "parameters reload correctly but the sound differs: some setting is not saved in the state";
        }

        const String summary = status == Status::fail ? (state.isEmpty() ? "nothing is saved" : String (wrong.size()) + " parameter(s) don't survive save and reload")
                             : soundNote.isNotEmpty() ? soundNote
                             : "settings and sound survive save and reload";
        report.add ({ "state", "Save and reload", status, summary, notes });
    }

    //--------------------------------------------------------------------------
    void checkRestart()
    {
        running ("restart (prepareToPlay again)");
        auto inst = make();
        const auto loud = noise (seconds (1.0), -6.0, options.seed + 3);
        Job first;
        first.length = loud.getNumSamples();
        if (instrument)
            first.midi = chord (0, first.length * 10, { 48, 52, 55 }); // notes still held at the restart
        else
            first.input = &loud;
        render (*inst, first);

        inst->plugin->releaseResources();
        inst->plugin->prepareToPlay (sr, block);

        Job after;
        after.length = seconds (1.0);
        const auto s = analyse (render (*inst, after).audio);

        Status status = Status::pass;
        String summary = "silent after a restart";
        if (s.nonFinite > 0)
            status = Status::fail, summary = "NaN/inf after a restart";
        else if (s.peakDb() > -90.0 && s.peakDb() > freshSilencePeakDb + 10.0)
            status = Status::warn, summary = String (instrument ? "old audio or held notes come out" : "old audio comes out")
                                             + " after prepareToPlay (peak " + db (s.peakDb())
                                             + " dBFS): clear buffers and voices there";
        report.add ({ "restart", "Restart", status, summary,
                      { "Bitwig restarts plugins when the audio engine, sample rate or buffer size changes." } });
    }

    //--------------------------------------------------------------------------
    void checkBaseline (bool repeatable)
    {
        running ("compare with baseline");
        StringArray notes;
        int changed = 0, same = 0, missing = 0;
        for (auto& f : options.outDir.findChildFiles (File::findFiles, false, "*.wav"))
        {
            if (f.getFileName().startsWith ("._"))
                continue; // macOS metadata twin on exFAT/FAT drives, not audio
            const auto base = options.baselineDir.getChildFile (f.getFileName());
            if (! base.existsAsFile()) { ++missing; notes.add (f.getFileName() + ": no baseline file"); continue; }
            AudioBuffer<float> a, b;
            if (! readWav (base, a) || ! readWav (f, b)) { notes.add (f.getFileName() + ": could not read"); continue; }
            const auto d = compare (a, b);
            if (d.identical()) ++same; else ++changed;
            notes.add (f.getFileName() + ": " + d.describe());
        }
        String summary = String (changed) + " changed, " + String (same) + " identical"
                         + (missing > 0 ? ", " + String (missing) + " without a baseline" : String())
                         + (repeatable ? "" : " (plugin is not repeatable, so some change is expected)");
        report.add ({ "baseline", "Compared with baseline", Status::info, summary, notes });
    }
};

//==============================================================================
// Output

String escapeJson (const String& s)
{
    return s.replace ("\\", "\\\\").replace ("\"", "\\\"").replace ("\n", "\\n").replace ("\t", "\\t");
}

void writeReports (const Report& report, const Options& options, const PluginDescription& d)
{
    String md;
    md << "# plugincheck report: " << d.name << "\n\n";
    md << "Plugin: `" << options.plugin.getFullPathName() << "`  \n";
    md << "Run: " << Time::getCurrentTime().toString (true, true) << (options.quick ? " (quick)" : "") << "\n\n";
    md << "| Result | Check | Summary |\n|---|---|---|\n";
    for (auto& r : report.results)
        md << "| " << statusText (r.status) << " | " << r.title << " | " << r.summary.replace ("|", "/") << " |\n";
    md << "\n";
    for (auto& r : report.results)
    {
        if (r.details.isEmpty()) continue;
        md << "## " << r.title << " (" << statusText (r.status) << ")\n\n";
        for (auto& line : r.details) md << "- " << line << "\n";
        md << "\n";
    }
    md << "WAV files of every render are in this folder (32-bit float, 48 kHz unless the name says otherwise).\n";
    options.outDir.getChildFile ("report.md").replaceWithText (md);

    String js = "{\n  \"plugin\": \"" + escapeJson (d.name) + "\",\n  \"fail\": " + String (report.anyFail() ? "true" : "false")
                + ",\n  \"quick\": " + String (options.quick ? "true" : "false") + ",\n  \"results\": [\n";
    for (size_t i = 0; i < report.results.size(); ++i)
    {
        const auto& r = report.results[i];
        js << "    { \"id\": \"" << escapeJson (r.id) << "\", \"status\": \"" << statusText (r.status)
           << "\", \"summary\": \"" << escapeJson (r.summary) << "\", \"details\": [";
        for (int k = 0; k < r.details.size(); ++k)
            js << (k > 0 ? ", " : "") << "\"" << escapeJson (r.details[k]) << "\"";
        js << "] }" << (i + 1 < report.results.size() ? "," : "") << "\n";
    }
    js << "  ]\n}\n";
    options.outDir.getChildFile ("report.json").replaceWithText (js);
}

void listParameters (Host& host)
{
    String error;
    auto inst = host.create (48000.0, 512, error);
    if (inst == nullptr) { std::cerr << "could not create an instance: " << error << std::endl; return; }
    auto& p = *inst->plugin;
    auto* bypass = p.getBypassParameter();
    for (auto* param : p.getParameters())
        std::cout << param->getParameterIndex() << "  " << param->getName (64)
                  << "  value " << param->getCurrentValueAsText() << " (" << param->getValue() << ")"
                  << "  default " << param->getText (param->getDefaultValue(), 32) << " (" << param->getDefaultValue() << ")"
                  << (param == bypass ? "  [bypass]" : "")
                  << (param->isAutomatable() ? "" : "  [not automatable]") << std::endl;
}

int usage()
{
    std::cerr << "usage: plugincheck <plugin.vst3> [--out DIR] [--baseline DIR] [--quick] [--seed N] [--set P=V ...]\n"
                 "       plugincheck <plugin.vst3> --list-params\n";
    return 2;
}

} // namespace

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI juce; // sets up the message thread that plugin hosting needs

    Options options;
    options.outDir = File::getCurrentWorkingDirectory().getChildFile ("plugincheck-out");
    for (int i = 1; i < argc; ++i)
    {
        const String arg (argv[i]);
        auto next = [&]() -> String { return i + 1 < argc ? String (argv[++i]) : String(); };
        if (arg == "--out")              options.outDir = File::getCurrentWorkingDirectory().getChildFile (next());
        else if (arg == "--baseline")    options.baselineDir = File::getCurrentWorkingDirectory().getChildFile (next()), options.hasBaseline = true;
        else if (arg == "--quick")       options.quick = true;
        else if (arg == "--seed")        options.seed = (uint32) next().getIntValue();
        else if (arg == "--list-params") options.listParams = true;
        else if (arg == "--set")
        {
            const auto kv = next();
            if (! kv.contains ("=")) return usage();
            options.fixed.set (kv.upToFirstOccurrenceOf ("=", false, false).trim(), kv.fromFirstOccurrenceOf ("=", false, false).trim());
        }
        else if (arg.startsWith ("--")) return usage();
        else options.plugin = File::getCurrentWorkingDirectory().getChildFile (arg);
    }
    if (options.plugin == File())
        return usage();
    if (! options.plugin.exists())
    {
        std::cerr << "no such plugin: " << options.plugin.getFullPathName() << std::endl;
        return 2;
    }

    Host host (options);
    if (! host.loaded)
    {
        std::cerr << "not a plugin this host can load (VST3 expected): " << options.plugin.getFullPathName() << std::endl;
        return 2;
    }

    if (options.listParams)
    {
        listParameters (host);
        return 0;
    }

    if (options.hasBaseline && options.baselineDir == options.outDir)
    {
        std::cerr << "--baseline must be a different folder from --out" << std::endl;
        return 2;
    }

    options.outDir.createDirectory();
    for (auto& f : options.outDir.findChildFiles (File::findFiles, false, "*.wav"))
        f.deleteFile();

    Report report;
    try
    {
        Checker checker (host, options, report);
        if (! checker.run())
        {
            writeReports (report, options, host.description);
            return 2;
        }
    }
    catch (const std::exception& e)
    {
        report.add ({ "error", "Error", Status::fail, e.what(), {} });
    }

    writeReports (report, options, host.description);
    std::cout << "\nreport: " << options.outDir.getChildFile ("report.md").getFullPathName() << std::endl;
    return report.anyFail() ? 1 : 0;
}
