#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <vector>

constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

struct DLine
{
    std::vector<float> buf;
    int w = 0;
    void prepare (int size) { buf.assign ((size_t) juce::jmax (4, size), 0.f); w = 0; }
    void clear() { std::fill (buf.begin(), buf.end(), 0.f); }
    void push (float x) { buf[(size_t) w] = x; if (++w >= (int) buf.size()) w = 0; }
    float read (float d) const
    {
        const int n = (int) buf.size();
        d = juce::jlimit (1.f, (float) (n - 2), d);
        float rp = (float) w - d;
        if (rp < 0.f) rp += (float) n;
        const int i0 = (int) rp;
        const float f = rp - (float) i0;
        int i1 = i0 + 1; if (i1 >= n) i1 = 0;
        return buf[(size_t) i0] + (buf[(size_t) i1] - buf[(size_t) i0]) * f;
    }
};

// ---------------- Vintage delay: tape-style, stops when the host is paused ----------------
class DelayFx
{
public:
    void prepare (double sr)
    {
        sampleRate = (float) sr;
        for (auto& l : line) l.prepare ((int) (sr * 4.2));
        timeSm.reset (sr, 0.15); timeSm.setCurrentAndTargetValue (300.f);
        mixSm.reset (sr, 0.03);  mixSm.setCurrentAndTargetValue (0.f);
        lp[0] = lp[1] = 0.f; phase = 0.f;
    }
    void process (juce::AudioBuffer<float>& b, float timeN, float fb, float tone, float mix, bool playing, float syncMs)
    {
        if (! playing) { for (auto& l : line) l.clear(); lp[0] = lp[1] = 0.f; return; }  // paused: repeats stop, buffer cleared
        timeSm.setTargetValue (juce::jlimit (5.f, 4000.f, syncMs > 0.f ? syncMs : 20.f * std::pow (50.f, timeN))); mixSm.setTargetValue (mix);
        const float cutoff = 1200.f * std::pow (12.f, tone);
        const float a = 1.f - std::exp (-kTwoPi * cutoff / sampleRate);
        const int nCh = juce::jmin (2, b.getNumChannels());
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float ms = timeSm.getNextValue(), m = mixSm.getNextValue();
            const float d = ms * 0.001f * sampleRate + std::sin (phase) * 0.0004f * sampleRate;   // slight tape wow
            phase += kTwoPi * 0.7f / sampleRate; if (phase > kTwoPi) phase -= kTwoPi;
            for (int c = 0; c < nCh; ++c)
            {
                auto* p = b.getWritePointer (c);
                const float x = p[i];
                const float y = line[c].read (d);
                lp[c] += a * (y - lp[c]);
                line[c].push (x + std::tanh (lp[c]) * fb);
                p[i] = x + lp[c] * m;
            }
        }
    }
private:
    DLine line[2];
    juce::SmoothedValue<float> timeSm, mixSm;
    float sampleRate = 44100.f, lp[2] {}, phase = 0.f;
};

// ---------------- Vintage chorus ----------------
class ChorusFx
{
public:
    void prepare (double sr)
    {
        sampleRate = (float) sr;
        for (auto& l : line) l.prepare ((int) (sr * 0.05));
        mixSm.reset (sr, 0.03); mixSm.setCurrentAndTargetValue (0.f);
        lp[0] = lp[1] = 0.f; ph = 0.f;
    }
    void process (juce::AudioBuffer<float>& b, float rateN, float depthN, float mix)
    {
        mixSm.setTargetValue (mix);
        const float rate = 0.2f + rateN * rateN * 5.f;
        const float depthMs = 0.5f + depthN * 3.5f;
        const float a = 1.f - std::exp (-kTwoPi * 7000.f / sampleRate);
        const int nCh = juce::jmin (2, b.getNumChannels());
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float m = mixSm.getNextValue() * 0.5f;
            ph += rate / sampleRate; if (ph >= 1.f) ph -= 1.f;
            for (int c = 0; c < nCh; ++c)
            {
                float p2 = ph + (c == 1 ? 0.25f : 0.f); if (p2 >= 1.f) p2 -= 1.f;
                const float d = (8.f + depthMs * std::sin (kTwoPi * p2)) * 0.001f * sampleRate;
                auto* p = b.getWritePointer (c);
                const float x = p[i];
                const float wet = line[c].read (d);
                line[c].push (x);
                lp[c] += a * (wet - lp[c]);
                p[i] = x + (lp[c] - x) * m;
            }
        }
    }
private:
    DLine line[2];
    juce::SmoothedValue<float> mixSm;
    float sampleRate = 44100.f, lp[2] {}, ph = 0.f;
};

// ---------------- Wobble: tape wow/flutter with drift ----------------
class WobbleFx
{
public:
    void prepare (double sr)
    {
        sampleRate = (float) sr;
        for (auto& l : line) l.prepare ((int) (sr * 0.05));
        mixSm.reset (sr, 0.03); mixSm.setCurrentAndTargetValue (0.f);
        ph = 0.f; drift = target = 0.f; count = 0;
    }
    void process (juce::AudioBuffer<float>& b, float rateN, float depthN, float driftN, float mix)
    {
        mixSm.setTargetValue (mix);
        const float rate = 0.1f + rateN * rateN * 8.f;
        const float depthMs = depthN * 6.f;
        const float slew = 1.f - std::exp (-kTwoPi * 1.5f / sampleRate);
        const int nCh = juce::jmin (2, b.getNumChannels());
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            if (--count <= 0) { target = rnd.nextFloat() * 2.f - 1.f; count = (int) (sampleRate * 0.25f); }
            drift += slew * (target - drift);
            ph += rate / sampleRate; if (ph >= 1.f) ph -= 1.f;
            const float m = mixSm.getNextValue();
            for (int c = 0; c < nCh; ++c)
            {
                float p2 = ph + (c == 1 ? 0.1f : 0.f); if (p2 >= 1.f) p2 -= 1.f;
                const float d = (12.f + depthMs * std::sin (kTwoPi * p2) + driftN * 4.f * drift) * 0.001f * sampleRate;
                auto* p = b.getWritePointer (c);
                const float x = p[i];
                const float wet = line[c].read (d);
                line[c].push (x);
                p[i] = x + (wet - x) * m;
            }
        }
    }
private:
    DLine line[2];
    juce::SmoothedValue<float> mixSm;
    juce::Random rnd;
    float sampleRate = 44100.f, ph = 0.f, drift = 0.f, target = 0.f;
    int count = 0;
};

// ---------------- Reverb: dark, vintage-style room/plate with pre-delay ----------------
class ReverbFx
{
public:
    void prepare (double sr, int maxBlock)
    {
        sampleRate = (float) sr;
        rv.setSampleRate (sr); rv.reset();
        for (auto& l : pre) l.prepare ((int) (sr * 0.2));
        wet.setSize (2, juce::jmax (1, maxBlock));
    }
    void process (juce::AudioBuffer<float>& b, float sizeN, float dampN, float preN, float mix)
    {
        if (b.getNumChannels() < 2) return;
        const int n = b.getNumSamples();
        if (wet.getNumSamples() < n) wet.setSize (2, n, false, false, true);
        juce::Reverb::Parameters p;
        p.roomSize = 0.3f + 0.7f * sizeN;
        p.damping = 0.3f + 0.7f * dampN;
        p.wetLevel = 0.33f; p.dryLevel = 0.f; p.width = 1.f; p.freezeMode = 0.f;
        rv.setParameters (p);
        const float preS = juce::jmax (1.f, preN * 0.12f * sampleRate);
        for (int c = 0; c < 2; ++c)
        {
            auto* in = b.getReadPointer (c); auto* w = wet.getWritePointer (c);
            for (int i = 0; i < n; ++i) { pre[c].push (in[i]); w[i] = pre[c].read (preS); }
        }
        rv.processStereo (wet.getWritePointer (0), wet.getWritePointer (1), n);
        for (int c = 0; c < 2; ++c)
        {
            auto* o = b.getWritePointer (c); auto* w = wet.getReadPointer (c);
            for (int i = 0; i < n; ++i) o[i] += w[i] * mix;
        }
    }
private:
    juce::Reverb rv;
    DLine pre[2];
    juce::AudioBuffer<float> wet;
    float sampleRate = 44100.f;
};

// ---------------- Mid/Side parametric EQ ----------------
class MsEqFx
{
public:
    void prepare (double sr) { sampleRate = sr; mid.reset(); side.reset(); lastMF = -1.f; }
    void process (juce::AudioBuffer<float>& b, float mf, float mq, float sf, float mg, float sg)
    {
        if (b.getNumChannels() < 2) return;
        if (mf != lastMF || mq != lastMQ || sf != lastSF || mg != lastMG || sg != lastSG)
        {
            lastMF = mf; lastMQ = mq; lastSF = sf; lastMG = mg; lastSG = sg;
            const float maxF = (float) sampleRate * 0.45f;
            mid.coefficients  = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, juce::jmin (mf, maxF), mq, juce::Decibels::decibelsToGain (mg));
            side.coefficients = juce::dsp::IIR::Coefficients<float>::makePeakFilter (sampleRate, juce::jmin (sf, maxF), mq, juce::Decibels::decibelsToGain (sg));
        }
        auto* L = b.getWritePointer (0); auto* R = b.getWritePointer (1);
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float M = mid.processSample (0.5f * (L[i] + R[i]));
            const float S = side.processSample (0.5f * (L[i] - R[i]));
            L[i] = M + S; R[i] = M - S;
        }
    }
private:
    juce::dsp::IIR::Filter<float> mid, side;
    double sampleRate = 44100.0;
    float lastMF = -1.f, lastMQ = 0.f, lastSF = 0.f, lastMG = 0.f, lastSG = 0.f;
};

// ---------------- Punch: transient shaper with impact ----------------
class PunchFx
{
public:
    void prepare (double sr)
    {
        const float s = (float) sr;
        aF = 1.f - std::exp (-1.f / (0.001f * s)); rF = 1.f - std::exp (-1.f / (0.02f * s));
        aS = 1.f - std::exp (-1.f / (0.02f * s));  rS = 1.f - std::exp (-1.f / (0.2f * s));
        fast = slow = 0.f;
        mixSm.reset (sr, 0.03); mixSm.setCurrentAndTargetValue (0.f);
    }
    void process (juce::AudioBuffer<float>& b, float att, float sus, float imp, float mix)
    {
        mixSm.setTargetValue (mix);
        const int nCh = juce::jmin (2, b.getNumChannels());
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float det = 0.f;
            for (int c = 0; c < nCh; ++c) det = juce::jmax (det, std::abs (b.getReadPointer (c)[i]));
            fast += (det > fast ? aF : rF) * (det - fast);
            slow += (det > slow ? aS : rS) * (det - slow);
            const float tr = juce::jlimit (0.f, 1.f, (fast - slow) / (slow + 0.001f) * 2.f);
            const float dc = juce::jlimit (0.f, 1.f, (slow - fast) / (fast + 0.001f) * 2.f);
            const float g = juce::Decibels::decibelsToGain (att * 12.f * tr + (sus - 0.5f) * 12.f * dc);
            const float m = mixSm.getNextValue();
            for (int c = 0; c < nCh; ++c)
            {
                auto* p = b.getWritePointer (c);
                const float x = p[i];
                float y = x * g;
                y += imp * tr * (std::tanh (3.f * y) / 3.f - y);
                p[i] = x + (y - x) * m;
            }
        }
    }
private:
    float aF = 0.f, rF = 0.f, aS = 0.f, rS = 0.f, fast = 0.f, slow = 0.f;
    juce::SmoothedValue<float> mixSm;
};
