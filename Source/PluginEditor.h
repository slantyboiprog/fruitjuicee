#pragma once
#include "PluginProcessor.h"
#include "FruitUI.h"

class PlusTile : public juce::Button
{
public:
    PlusTile() : juce::Button ("add") {}
    void paintButton (juce::Graphics& g, bool over, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced (2.f);
        g.setColour (juce::Colours::white.withAlpha (over ? 0.18f : 0.08f));
        g.fillRoundedRectangle (r, 22.f);
        juce::Path p, dashed;
        p.addRoundedRectangle (r, 22.f);
        const float dl[] = { 8.f, 6.f };
        juce::PathStrokeType (2.f).createDashedStroke (dashed, p, dl, 2);
        g.setColour (Col (0xffd6f0c4));
        g.fillPath (dashed);
        g.setColour (Col (0xfffff4d6));
        g.setFont (72.f);
        g.drawText ("+", r.withTrimmedBottom (20.f), juce::Justification::centred);
        g.setFont (15.f);
        g.drawText ("Add a module", r.withTrimmedTop (r.getHeight() * 0.68f), juce::Justification::centredTop);
    }
};

class FruitJuiceEditor : public juce::AudioProcessorEditor
{
public:
    explicit FruitJuiceEditor (FruitJuiceProcessor& p) : AudioProcessorEditor (&p), proc (p)
    {
        setLookAndFeel (&look);
        mods = {
            { "sat", "Saturator", 2,
              { { "sat_drive", "Drive", 2, false }, { "sat_tone", "Tone", 0, false }, { "sat_mix", "Mix", 2, true } }, "sat_style" },
            { "del", "Vintage Delay", 1,
              { { "del_time", "Free time", 1, false }, { "del_fb", "Feedback", 6, false }, { "del_tone", "Tone", 0, false }, { "del_mix", "Mix", 1, true } }, "del_div" },
            { "cho", "Vintage Chorus", 5,
              { { "cho_rate", "Rate", 5, false }, { "cho_depth", "Depth", 2, false }, { "cho_mix", "Mix", 5, true } }, nullptr },
            { "rev", "Reverb", 3,
              { { "rev_size", "Size", 3, false }, { "rev_damp", "Damp", 4, false }, { "rev_pre", "Pre-delay", 0, false }, { "rev_mix", "Mix", 3, true } }, nullptr },
            { "wid", "Widener", 4,
              { { "wid_width", "Width", 4, false }, { "wid_mix", "Amount", 4, true } }, nullptr },
            { "eq", "Mid / Side EQ", 6,
              { { "eq_mfreq", "Mid freq", 6, false }, { "eq_mq", "Q", 0, false }, { "eq_sfreq", "Side freq", 1, false },
                { "eq_mgain", "Mid gain", 6, true }, { "eq_sgain", "Side gain", 1, true } }, nullptr },
            { "wob", "Wobble", 0,
              { { "wob_rate", "Rate", 0, false }, { "wob_depth", "Depth", 5, false }, { "wob_drift", "Drift", 3, false }, { "wob_mix", "Mix", 0, true } }, nullptr },
            { "pun", "Punch", 3,
              { { "pun_attack", "Attack", 3, false }, { "pun_sustain", "Sustain", 4, false }, { "pun_impact", "Impact", 5, false }, { "pun_mix", "Punch", 3, true } }, nullptr }
        };
        panels.resize (mods.size());
        addAndMakeVisible (plus);
        plus.onClick = [this] { showMenu(); };
        rebuild();
    }

    ~FruitJuiceEditor() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (Col (0xff7cc796), 150.f, 0.f, Col (0xff3d8a5c), 700.f, 500.f, true));
        g.fillAll();
        g.setColour (Col (0xffffd83a));
        g.setFont (juce::Font (juce::FontOptions (38.f, juce::Font::bold)));
        g.drawText ("Fruit Juice", 24, 14, 400, 46, juce::Justification::centredLeft);
        g.setColour (Col (0xffeaf7d9));
        g.setFont (15.f);
        g.drawText ("Press + to add a module to the rack", 26, 58, 500, 22, juce::Justification::centredLeft);
    }

    void resized() override
    {
        int k = 0;
        for (auto& p : panels)
            if (p) p->setBounds (cell (k++));
        plus.setBounds (cell (k));
    }

private:
    static juce::Rectangle<int> cell (int k)
    {
        return { 20 + (k % 3) * 350, 90 + (k / 3) * 310, ModulePanel::W, ModulePanel::H };
    }

    void showMenu()
    {
        juce::PopupMenu m;
        for (size_t i = 0; i < mods.size(); ++i)
            if (! panels[i]) m.addItem ((int) i + 1, mods[i].name);
        juce::Component::SafePointer<FruitJuiceEditor> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&plus),
                         [safe] (int r) { if (safe != nullptr && r > 0) safe->setOn (r - 1, true); });
    }

    void setOn (int i, bool on)
    {
        if (auto* p = proc.apvts.getParameter (juce::String (mods[(size_t) i].key) + "_on"))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (on ? 1.f : 0.f);
            p->endChangeGesture();
        }
        rebuild();
    }

    void rebuild()
    {
        int n = 0;
        for (size_t i = 0; i < mods.size(); ++i)
        {
            const bool on = proc.apvts.getRawParameterValue (juce::String (mods[i].key) + "_on")->load() > 0.5f;
            if (on && ! panels[i])
            {
                juce::Component::SafePointer<FruitJuiceEditor> safe (this);
                panels[i] = std::make_unique<ModulePanel> (proc.apvts, mods[i], [safe, i]
                {
                    juce::MessageManager::callAsync ([safe, i] { if (safe != nullptr) safe->setOn ((int) i, false); });
                });
                addAndMakeVisible (*panels[i]);
            }
            else if (! on && panels[i])
                panels[i].reset();
            if (panels[i]) ++n;
        }
        const int rows = (n + 1 + 2) / 3;
        setSize (1060, 100 + rows * 310 + 10);
        resized();
        repaint();
    }

    FruitJuiceProcessor& proc;
    FruitLook look;
    std::vector<ModDef> mods;
    std::vector<std::unique_ptr<ModulePanel>> panels;
    PlusTile plus;
};
