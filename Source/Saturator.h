#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

// Styles: 0 Tape, 1 Tube, 2 Digital, 3 Transformer, 4 Diode, 5 Fold, 6 Bitcrush
class Saturator
{
public:
    void prepare (double sr)
    {
        sampleRate = sr;
        drive.reset (sr, 0.03); mix.reset (sr, 0.03);
        drive.setCurrentAndTargetValue (0.f); mix.setCurrentAndTargetValue (0.f);
        for (auto& v : lp) v = 0.f;
        for (auto& v : hx) v = 0.f;
        for (auto& v : hy) v = 0.f;
    }

    void process (juce::AudioBuffer<float>& b, float driveN, float toneN, int style, float mixN)
    {
        drive.setTargetValue (driveN);
        mix.setTargetValue (mixN);
        const float cutoff = 800.f * std::pow (25.f, toneN);
        const float a = 1.f - std::exp (-juce::MathConstants<float>::twoPi * cutoff / (float) sampleRate);
        const float hpR = std::exp (-juce::MathConstants<float>::twoPi * 20.f / (float) sampleRate);
        const int nCh = juce::jmin (2, b.getNumChannels());

        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const float d = drive.getNextValue(), m = mix.getNextValue();
            const bool crush = (style == 6);
            const float gain = crush ? 1.f : juce::Decibels::decibelsToGain (d * 24.f);
            const float comp = crush ? 1.f : juce::Decibels::decibelsToGain (-d * 24.f * 0.45f);

            for (int c = 0; c < nCh; ++c)
            {
                auto* p = b.getWritePointer (c);
                const float x = p[i];
                const float w = shape (x * gain, style, d) * comp;
                const float y = w - hx[c] + hpR * hy[c];   // DC blocker
                hx[c] = w; hy[c] = y;
                lp[c] += a * (y - lp[c]);                  // tone
                p[i] = x + (lp[c] - x) * m;
            }
        }
    }

private:
    static float shape (float x, int style, float d)
    {
        switch (style)
        {
            case 0: return std::tanh (x);
            case 1: return std::tanh (x + 0.25f) - std::tanh (0.25f);
            case 2: return juce::jlimit (-1.f, 1.f, x);
            case 3: { const float a = juce::jlimit (-1.f, 1.f, x); return 1.5f * (a - a * a * a / 3.f); }
            case 4: return x >= 0.f ? 1.f - std::exp (-x) : -0.7f * (1.f - std::exp (1.5f * x));
            case 5: return std::sin (x);
            default: { const float lv = std::pow (2.f, 12.f - 10.f * d); return std::round (x * lv) / lv; }
        }
    }

    double sampleRate = 44100.0;
    juce::SmoothedValue<float> drive, mix;
    float lp[2] {}, hx[2] {}, hy[2] {};
};
