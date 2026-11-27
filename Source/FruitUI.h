#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <functional>
#include <vector>

using Col = juce::Colour;

struct FruitDef { Col rind, pith, flesh, juice; int segs; };

// 0 lemon, 1 lime, 2 orange, 3 blood orange, 4 grapefruit, 5 tangerine, 6 yuzu
inline const FruitDef& fruitDef (int i)
{
    static const FruitDef f[] = {
        { Col (0xfff2c500), Col (0xfffff6b0), Col (0xffffe14d), Col (0xffffd83a), 9 },
        { Col (0xff6faa22), Col (0xffe3f5a8), Col (0xff9bd13b), Col (0xffa6d940), 10 },
        { Col (0xfff07a10), Col (0xffffe0ac), Col (0xffff9d2e), Col (0xffff8a1f), 10 },
        { Col (0xff7d0f22), Col (0xfff0707f), Col (0xffc8243a), Col (0xffd92a3f), 9 },
        { Col (0xfff4756f), Col (0xffffe0da), Col (0xffff8f8a), Col (0xffff7d86), 11 },
        { Col (0xfff25c00), Col (0xffffcb8a), Col (0xffff8a1f), Col (0xffff7a12), 8 },
        { Col (0xffcfa800), Col (0xfffcf3a8), Col (0xffecca1c), Col (0xffe8c820), 8 } };
    return f[juce::jlimit (0, 6, i)];
}

inline void drawCitrus (juce::Graphics& g, juce::Rectangle<float> r, int fruit, float angle, bool marker)
{
    auto& f = fruitDef (fruit);
    const auto c = r.getCentre();
    const float rad = r.getWidth() * 0.5f;
    juce::Graphics::ScopedSaveState ss (g);
    g.addTransform (juce::AffineTransform::rotation (angle, c.x, c.y));
    g.setColour (f.rind);  g.fillEllipse (r);
    g.setColour (f.pith);  g.fillEllipse (r.reduced (rad * 0.12f));
    const auto s = r.reduced (rad * 0.2f);
    const float w = juce::MathConstants<float>::twoPi / (float) f.segs;
    g.setColour (f.flesh);
    for (int i = 0; i < f.segs; ++i)
    {
        juce::Path p;
        p.addPieSegment (s, (float) i * w + 0.09f, (float) (i + 1) * w - 0.09f, 0.14f);
        g.fillPath (p);
    }
    if (marker)
    {
        g.setColour (juce::Colours::white);
        g.fillEllipse (c.x - 3.f, r.getY() + 2.f, 6.f, 6.f);
    }
}

class FruitLook : public juce::LookAndFeel_V4
{
public:
    FruitLook()
    {
        setColour (juce::ComboBox::backgroundColourId, Col (0xff0b1a14));
        setColour (juce::ComboBox::textColourId, Col (0xfffff4d6));
        setColour (juce::ComboBox::outlineColourId, Col (0xff2b6148));
        setColour (juce::ComboBox::arrowColourId, Col (0xfffff4d6));
        setColour (juce::PopupMenu::backgroundColourId, Col (0xff17382a));
        setColour (juce::PopupMenu::textColourId, Col (0xfffff4d6));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, Col (0xff2b6148));
        setColour (juce::PopupMenu::highlightedTextColourId, Col (0xffffd83a));
        setColour (juce::Label::textColourId, Col (0xffcfe9d5));
        setColour (juce::Slider::textBoxTextColourId, Col (0xfffff4d6));
        setColour (juce::Slider::textBoxOutlineColourId, Col (0x00000000));
    }

    int getSliderThumbRadius (juce::Slider&) override { return 14; }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float start, float end, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.f);
        const float sz = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (sz, sz);
        drawCitrus (g, r, (int) s.getProperties()["fruit"], start + pos * (end - start), true);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float sliderPos,
                           float, float, const juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const int fi = (int) s.getProperties()["fruit"];
        auto& f = fruitDef (fi);
        const float cx = (float) x + (float) width * 0.5f;
        const juce::Rectangle<float> tube (cx - 15.f, (float) y + 14.f, 30.f, (float) height - 28.f);

        g.setColour (Col (0xff0b1a14));
        g.fillRoundedRectangle (tube, 13.f);
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip;
            clip.addRoundedRectangle (tube, 13.f);
            g.reduceClipRegion (clip);
            const auto juice = tube.withTop (sliderPos);
            g.setGradientFill (juce::ColourGradient (f.juice, juice.getX(), 0.f, f.juice.brighter (0.35f), juice.getRight(), 0.f, false));
            g.fillRect (juice);
            g.setColour (f.juice.brighter (0.6f));
            g.fillEllipse (juice.getX() - 6.f, juice.getY() - 5.f, juice.getWidth() + 12.f, 10.f);
        }
        g.setColour (Col (0xaacfe9d5));
        g.drawRoundedRectangle (tube, 13.f, 2.f);
        drawCitrus (g, { cx - 17.f, sliderPos - 17.f, 34.f, 34.f }, fi, 0.f, false);
    }
};

class JuiceFader : public juce::Slider, private juce::Timer
{
public:
    JuiceFader() { setSliderStyle (LinearVertical); startTimerHz (30); }
    ~JuiceFader() override { stopTimer(); }

    void valueChanged() override
    {
        const double v = getValue();
        if (! init) { init = true; last = v; return; }
        if (v > last + 0.004)
        {
            const float sy = (float) getPositionOfValue (v);
            for (int i = 0; i < 3; ++i)
                drops.push_back ({ (float) getWidth() * 0.5f + rnd.nextFloat() * 18.f - 9.f, sy,
                                   rnd.nextFloat() * 2.f - 1.f, -2.5f - rnd.nextFloat() * 1.5f, 1.f });
        }
        last = v;
    }

    void paint (juce::Graphics& g) override
    {
        Slider::paint (g);
        const auto c = fruitDef ((int) getProperties()["fruit"]).juice;
        for (auto& d : drops)
        {
            g.setColour (c.withAlpha (juce::jlimit (0.f, 1.f, d.life)));
            g.fillEllipse (d.x - 3.f, d.y - 4.f, 6.f, 8.f);
        }
    }

private:
    struct Drop { float x, y, vx, vy, life; };

    void timerCallback() override
    {
        if (drops.empty()) return;
        for (auto& d : drops) { d.x += d.vx; d.y += d.vy; d.vy += 0.35f; d.life -= 0.045f; }
        drops.erase (std::remove_if (drops.begin(), drops.end(), [] (const Drop& d) { return d.life <= 0.f; }), drops.end());
        repaint();
    }

    std::vector<Drop> drops;
    juce::Random rnd;
    double last = 0.0;
    bool init = false;
};

struct CtrlDef { const char* id; const char* label; int fruit; bool fader; };
struct ModDef  { const char* key; const char* name; int fruit; std::vector<CtrlDef> ctrls; const char* styleId; };

class ModulePanel : public juce::Component
{
public:
    static constexpr int W = 330, H = 300;

    ModulePanel (juce::AudioProcessorValueTreeState& apvts, const ModDef& d, std::function<void()> onRemove)
        : def (d)
    {
        for (auto& c : d.ctrls)
        {
            auto ctl = std::make_unique<Ctl>();
            if (c.fader)
                ctl->s = std::make_unique<JuiceFader>();
            else
            {
                ctl->s = std::make_unique<juce::Slider>();
                ctl->s->setSliderStyle (juce::Slider::RotaryVerticalDrag);
                ctl->s->setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                             juce::MathConstants<float>::pi * 2.75f, true);
            }
            ctl->s->getProperties().set ("fruit", c.fruit);
            ctl->s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
            addAndMakeVisible (*ctl->s);
            ctl->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, c.id, *ctl->s);
            ctl->label.setText (c.label, juce::dontSendNotification);
            ctl->label.setJustificationType (juce::Justification::centred);
            ctl->label.setFont (juce::Font (juce::FontOptions (13.f)));
            ctl->fader = c.fader;
            addAndMakeVisible (ctl->label);
            ctls.push_back (std::move (ctl));
        }

        if (d.styleId != nullptr)
        {
            if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (d.styleId)))
                combo.addItemList (ch->choices, 1);
            addAndMakeVisible (combo);
            comboAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, d.styleId, combo);
            hasStyle = true;
        }

        close.setButtonText ("x");
        close.onClick = std::move (onRemove);
        addAndMakeVisible (close);
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (1.f);
        g.setGradientFill (juce::ColourGradient (Col (0xff1c4332), 0.f, 0.f, Col (0xff17382a), 0.f, r.getBottom(), false));
        g.fillRoundedRectangle (r, 22.f);
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clip;
            clip.addRoundedRectangle (r, 22.f);
            g.reduceClipRegion (clip);
            g.beginTransparencyLayer (0.2f);
            drawCitrus (g, { r.getRight() - 110.f, r.getY() - 40.f, 150.f, 150.f }, def.fruit, 0.3f, false);
            drawCitrus (g, { -50.f, r.getBottom() - 100.f, 150.f, 150.f }, 1, -0.3f, false);
            g.endTransparencyLayer();
        }
        g.setColour (Col (0xff2b6148));
        g.drawRoundedRectangle (r, 22.f, 2.f);
        g.setColour (Col (0xfffff4d6));
        g.setFont (juce::Font (juce::FontOptions (20.f, juce::Font::bold)));
        g.drawText (def.name, 18, 8, 220, 28, juce::Justification::centredLeft);
    }

    void resized() override
    {
        int nf = 0;
        for (auto& c : ctls) if (c->fader) ++nf;
        const int perRow = juce::jmax (1, (W - 28 - nf * 64) / 76);
        int k = 0, f = 0;
        for (auto& c : ctls)
        {
            if (c->fader)
            {
                const int fx = W - 76 - f * 64;
                c->s->setBounds (fx, 44, 60, 176);
                c->label.setBounds (fx, 222, 60, 16);
                ++f;
            }
            else
            {
                const int x = 14 + (k % perRow) * 76, y = 44 + (k / perRow) * 112;
                c->s->setBounds (x, y, 76, 94);
                c->label.setBounds (x, y + 94, 76, 16);
                ++k;
            }
        }
        if (hasStyle) combo.setBounds (16, H - 46, W - 32, 28);
        close.setBounds (W - 40, 10, 26, 26);
    }

private:
    struct Ctl
    {
        std::unique_ptr<juce::Slider> s;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
        bool fader = false;
    };

    ModDef def;
    std::vector<std::unique_ptr<Ctl>> ctls;
    juce::ComboBox combo;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAtt;
    juce::TextButton close;
    bool hasStyle = false;
};
