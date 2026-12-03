#include "ConsoleUI.h"

namespace ui {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::ColourGradient;
using juce::Graphics;
using juce::Rectangle;

// ---------------------------------------------------------------- helpers

juce::Image& noiseTexture() {
    // Fine-grained dark grain, like the mock's SVG fractal-noise overlay
    // (black, ~28 % average alpha).
    static juce::Image img = [] {
        juce::Image im(juce::Image::ARGB, 160, 160, true);
        juce::Random r(1234);
        juce::Image::BitmapData bd(im, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 160; ++x) {
                const float a = 0.14f + 0.28f * r.nextFloat();
                bd.setPixelColour(x, y, Colours::black.withAlpha(a));
            }
        return im;
    }();
    return img;
}

void fillNoise(Graphics& g, Rectangle<float> r, Colour base) {
    g.setColour(base);
    g.fillRect(r);
    g.setTiledImageFill(noiseTexture(), 0, 0, 1.0f);
    g.fillRect(r);
}

void text(Graphics& g, const juce::String& s, const juce::Font& f, Colour c, Rectangle<float> r,
          juce::Justification j, Colour shadow, float dy) {
    g.setFont(f);
    if (!shadow.isTransparent()) {
        g.setColour(shadow);
        g.drawText(s, r.translated(0, dy), j, false);
    }
    g.setColour(c);
    g.drawText(s, r, j, false);
}

void glowText(Graphics& g, const juce::String& s, const juce::Font& f, Colour c, Rectangle<float> r,
              juce::Justification j, float glowAlpha) {
    g.setFont(f);
    g.setColour(c.withAlpha(glowAlpha * 0.22f));
    for (auto [dx, dy] : {std::pair{-1.5f, 0.0f}, {1.5f, 0.0f}, {0.0f, -1.5f}, {0.0f, 1.5f}, {-1.0f, -1.0f},
                          {1.0f, 1.0f}, {1.0f, -1.0f}, {-1.0f, 1.0f}})
        g.drawText(s, r.translated(dx, dy), j, false);
    g.setColour(c);
    g.drawText(s, r, j, false);
}

void insetWell(Graphics& g, Rectangle<float> r, Colour fill, float depth) {
    g.setColour(fill);
    g.fillRoundedRectangle(r, 2.0f);
    // inner shadow from the top
    for (int i = 0; i < (int)depth; ++i) {
        g.setColour(Colours::black.withAlpha(0.55f * (1.0f - (float)i / depth)));
        g.fillRect(r.getX(), r.getY() + (float)i, r.getWidth(), 1.0f);
    }
    // lower lip highlight
    g.setColour(Colours::white.withAlpha(0.07f));
    g.fillRect(r.getX(), r.getBottom(), r.getWidth(), 1.0f);
}

void brushedBar(Graphics& g, Rectangle<float> r, Colour top, Colour bottom) {
    g.setGradientFill(ColourGradient(top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false));
    g.fillRect(r);
    for (float y = r.getY(); y < r.getBottom(); y += 3.0f) {
        g.setColour(Colours::white.withAlpha(0.06f));
        g.fillRect(r.getX(), y, r.getWidth(), 1.0f);
        g.setColour(Colours::black.withAlpha(0.05f));
        g.fillRect(r.getX(), y + 2.0f, r.getWidth(), 1.0f);
    }
}

void screw(Graphics& g, juce::Point<float> c, float angleDeg) {
    const float rad = 4.5f;
    Rectangle<float> b(c.x - rad, c.y - rad, rad * 2, rad * 2);
    g.setColour(Colours::black.withAlpha(0.5f));
    g.fillEllipse(b.translated(0, 1));
    ColourGradient grad(Colour(0xfff4f4f0), b.getX() + rad * 0.7f, b.getY() + rad * 0.6f, Colour(0xff55585c),
                        b.getRight(), b.getBottom(), true);
    grad.addColour(0.6, Colour(0xff8b8e92));
    g.setGradientFill(grad);
    g.fillEllipse(b);
    g.setColour(Colours::black.withAlpha(0.35f));
    g.drawEllipse(b, 0.5f);
    g.setColour(Colours::black.withAlpha(0.55f));
    juce::Path slot;
    slot.addRectangle(-rad + 1, -0.5f, rad * 2 - 2, 1.0f);
    g.fillPath(slot, juce::AffineTransform::rotation(juce::degreesToRadians(angleDeg)).translated(c));
}

// ---------------------------------------------------------------- knob

static void arc(Graphics& g, float x, float y, float w, float h, float a0, float a1, float thick) {
    juce::Path p;
    p.addCentredArc(x + w * 0.5f, y + h * 0.5f, w * 0.5f, h * 0.5f, 0.0f, a0, a1, true);
    g.strokePath(p, juce::PathStrokeType(thick));
}

void ConsoleLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                          juce::Slider& s) {
    const float d = (float)juce::jmin(w, h);
    const Rectangle<float> b((float)x + ((float)w - d) * 0.5f, (float)y + ((float)h - d) * 0.5f, d, d);
    const auto c = b.getCentre();
    const float R = d * 0.5f;
    const float big = d > 70.0f ? 1.0f : 0.0f;

    // scale ticks (10, -135..+135 deg)
    g.setColour(col::ink.withAlpha(0.35f));
    for (int i = 0; i <= 9; ++i) {
        const float a = juce::degreesToRadians(-135.0f + (float)i * 30.0f);
        const float r0 = R - 3.0f + 3.0f * (1.0f - big), r1 = R + 3.0f;
        g.drawLine(c.x + r0 * std::sin(a), c.y - r0 * std::cos(a), c.x + r1 * std::sin(a), c.y - r1 * std::cos(a), 1.0f);
    }

    // drop shadow + body
    juce::Path disc;
    disc.addEllipse(b);
    juce::DropShadow(Colours::black.withAlpha(0.6f), 8, {0, 4}).drawForPath(g, disc);
    {
        ColourGradient grad(Colour(0xff6a7075), b.getX() + d * 0.38f, b.getY() + d * 0.30f, Colour(0xff191b1d),
                            b.getX() + d * 0.38f + d * 0.93f, b.getY() + d * 0.30f, true);
        grad.addColour(0.42, Colour(0xff4a4f54));
        grad.addColour(0.72, Colour(0xff2b2e32));
        g.setGradientFill(grad);
        g.fillEllipse(b);
        ColourGradient hl(Colours::white.withAlpha(0.18f), c.x, b.getY() + d * 0.4f, Colours::transparentWhite,
                          c.x + d * 0.6f, b.getY() + d * 0.4f, true);
        g.setGradientFill(hl);
        g.fillEllipse(b);
    }
    // knurled rim: 2 deg dark ribs every 6 deg, outside 64 % radius
    {
        juce::Path ribs;
        const float rIn = R * 0.64f;
        for (int i = 0; i < 60; ++i) {
            const float a0 = juce::degreesToRadians((float)i * 6.0f), a1 = juce::degreesToRadians((float)i * 6.0f + 2.0f);
            ribs.addPieSegment(b, a0, a1, rIn / R);
        }
        g.setColour(Colours::black.withAlpha(0.45f));
        g.fillPath(ribs);
    }
    g.setColour(Colours::white.withAlpha(0.35f));
    arc(g, b.getX() + 0.5f, b.getY() + 0.5f, d - 1, d - 1, -0.9f, 0.9f, 1.0f);
    g.setColour(Colour(0xff0b0d0f));
    g.drawEllipse(b.expanded(0.5f), 1.0f);

    // cap
    const auto cap = b.reduced(11.0f);
    {
        ColourGradient grad(Colour(0xff8e9499), cap.getX() + cap.getWidth() * 0.40f, cap.getY() + cap.getHeight() * 0.32f,
                            Colour(0xff23262a), cap.getRight(), cap.getBottom(), true);
        grad.addColour(0.55, Colour(0xff565c62));
        g.setGradientFill(grad);
        g.fillEllipse(cap);
        g.setColour(Colours::white.withAlpha(0.4f));
        arc(g, cap.getX() + 0.5f, cap.getY() + 0.5f, cap.getWidth() - 1, cap.getHeight() - 1, -0.8f, 0.8f, 1.0f);
        g.setColour(Colours::black.withAlpha(0.45f));
        arc(g, cap.getX() + 1, cap.getY() + 1, cap.getWidth() - 2, cap.getHeight() - 2, 2.4f, 3.9f, 2.0f);
    }

    // needle
    const float ang = juce::degreesToRadians(-135.0f + pos * 270.0f);
    const float nTop = R - 5.0f, nBot = big > 0 ? R - 31.0f : R - 25.0f;
    juce::Path needle;
    needle.addRoundedRectangle(-1.5f, -nTop, 3.0f, nTop - nBot, 1.5f);
    const auto tr = juce::AffineTransform::rotation(ang).translated(c);
    {
        juce::Path glow(needle);
        glow.applyTransform(tr);
        juce::DropShadow(Colour(0x73fff5dc), 6, {}).drawForPath(g, glow);
    }
    g.setGradientFill(ColourGradient(Colour(0xfffffdf4), c.x, c.y - nTop, col::ivory, c.x, c.y - nBot, false));
    g.fillPath(needle, tr);

    if (s.hasKeyboardFocus(true)) {
        g.setColour(col::amber.withAlpha(0.35f));
        g.drawEllipse(b.expanded(2.0f), 1.0f);
    }
}

Knob::Knob(juce::AudioProcessorValueTreeState& s, const juce::String& id)
    : param(*s.getParameter(id)), attach_(s, id, *this) {
    setSliderStyle(juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    setRotaryParameters(juce::degreesToRadians(-135.0f), juce::degreesToRadians(135.0f), true);
    setMouseDragSensitivity(220);
    setVelocityBasedMode(false);
    setDoubleClickReturnValue(true, param.convertFrom0to1(param.getDefaultValue()));
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    setPopupDisplayEnabled(false, false, nullptr);
}

// ---------------------------------------------------------------- readout

Readout::Readout(Knob& k, juce::String unit, int decimals, bool showPlus, float displaySign)
    : knob_(k), unit_(std::move(unit)), decimals_(decimals), plus_(showPlus), sign_(displaySign) {
    knob_.addListener(this);
    setMouseCursor(juce::MouseCursor::IBeamCursor);
    setTooltip(juce::String::fromUTF8("클릭해서 값을 직접 입력 (Enter 적용 / Esc 취소)"));
}

Readout::~Readout() { knob_.removeListener(this); }

juce::String Readout::valueText() const {
    const double v = knob_.getValue() * sign_;
    juce::String t = decimals_ == 0 ? juce::String(juce::roundToInt(v)) : juce::String(v, decimals_);
    if (plus_ && v > 0.0) t = "+" + t;
    if (t == "-0.0") t = "0.0";
    return t;
}

bool Readout::parse(const juce::String& s, float sign, double& out) {
    auto t = s.trim().toLowerCase().replace("dbfs", "").replace("db", "").replace("%", "").replace(",", ".").trim();
    if (t.isEmpty() || !t.containsAnyOf("0123456789")) return false;
    if (!t.removeCharacters("+-.0123456789").isEmpty()) return false;
    double v = t.getDoubleValue();
    // Breath Level is shown as "-12 dB below speech": accept 12 or -12.
    if (sign < 0) v = std::abs(v);
    out = v;
    return true;
}

void Readout::paint(Graphics& g) {
    auto r = getLocalBounds().toFloat();
    g.setColour(Colour(0xff030202));
    g.fillRoundedRectangle(r, 2.0f);
    g.setColour(Colour(0xff0b0705));
    g.fillRoundedRectangle(r.reduced(1.0f), 1.5f);
    for (int i = 0; i < 4; ++i) {
        g.setColour(Colours::black.withAlpha(0.6f * (1.0f - (float)i / 4.0f)));
        g.fillRect(r.getX() + 1, r.getY() + 1 + (float)i, r.getWidth() - 2, 1.0f);
    }
    g.setColour(Colours::white.withAlpha(0.07f));
    g.fillRect(r.getX(), r.getBottom() - 0.5f, r.getWidth(), 1.0f);
    if (isMouseOver(true) && editor_ == nullptr) {
        g.setColour(col::amber.withAlpha(0.25f));
        g.drawRoundedRectangle(r.reduced(0.5f), 2.0f, 1.0f);
    }
    if (editor_ != nullptr) return;

    const auto& F = Fonts::get();
    const auto vf = F.monoF(12.0f), uf = F.monoF(9.0f, 0.05f);
    const auto v = valueText();
    const float vw = juce::GlyphArrangement::getStringWidth(vf, v);
    const float uw = juce::GlyphArrangement::getStringWidth(uf, unit_);
    const float total = vw + 4.0f + uw;
    const float x0 = r.getCentreX() - total * 0.5f;
    const float base = r.getCentreY() + 4.0f;
    glowText(g, v, vf, col::amber, {x0, base - 12.0f, vw + 2.0f, 15.0f}, juce::Justification::bottomLeft, 0.55f);
    text(g, unit_, uf, col::amberUnit, {x0 + vw + 4.0f, base - 9.5f, uw + 2.0f, 11.5f}, juce::Justification::bottomLeft);
}

void Readout::resized() {
    if (editor_) editor_->setBounds(getLocalBounds().reduced(2));
}

void Readout::mouseUp(const juce::MouseEvent& e) {
    if (e.mouseWasClicked() && editor_ == nullptr) beginEdit();
}

void Readout::beginEdit() {
    editor_ = std::make_unique<juce::TextEditor>();
    auto& ed = *editor_;
    ed.setFont(Fonts::get().monoF(12.0f));
    ed.setJustification(juce::Justification::centred);
    ed.setColour(juce::TextEditor::backgroundColourId, Colour(0xff0b0705));
    ed.setColour(juce::TextEditor::textColourId, col::amber);
    ed.setColour(juce::TextEditor::highlightColourId, col::amber.withAlpha(0.35f));
    ed.setColour(juce::TextEditor::highlightedTextColourId, Colours::white);
    ed.setColour(juce::CaretComponent::caretColourId, col::amber);
    ed.setColour(juce::TextEditor::outlineColourId, col::amber.withAlpha(0.6f));
    ed.setColour(juce::TextEditor::focusedOutlineColourId, col::amber);
    ed.setIndents(2, 2);
    ed.setInputRestrictions(12, "+-.,0123456789dDbBfFsS% ");
    ed.setText(valueText(), false);
    ed.addListener(this);
    addAndMakeVisible(ed);
    resized();
    ed.grabKeyboardFocus();
    ed.selectAll();
    repaint();
}

void Readout::commit() {
    if (editor_ == nullptr) return;
    double v = 0.0;
    if (parse(editor_->getText(), sign_, v)) {
        const auto range = knob_.getRange();
        v = juce::jlimit(range.getStart(), range.getEnd(), v);
        knob_.setValue(v, juce::sendNotificationSync); // attachment wraps this in a host gesture
    }
    cancel();
}

void Readout::cancel() {
    if (editor_ == nullptr) return;
    editor_->removeListener(this);
    // Delete asynchronously: we may be inside the editor's own callback.
    juce::MessageManager::callAsync([p = editor_.release()] { delete p; });
    repaint();
}

// ---------------------------------------------------------------- keys

LampKey::LampKey(juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String caption)
    : juce::Button(caption), attach_(s, id, *this) {
    setClickingTogglesState(true);
}

void LampKey::paintButton(Graphics& g, bool over, bool down) {
    auto r = getLocalBounds().toFloat().reduced(0.0f, 1.0f).withTrimmedBottom(2.0f);
    if (down) r = r.translated(0, 1);
    const bool on = getToggleState();
    if (on) {
        juce::Path p;
        p.addRoundedRectangle(r, 2.0f);
        juce::DropShadow(Colour(0x736fda75), 14, {}).drawForPath(g, p);
        g.setColour(Colour(0xff08200e));
        g.fillRoundedRectangle(r.translated(0, 2), 2.0f);
        ColourGradient grad(Colour(0xff8eeb92), r.getCentreX(), r.getY() + r.getHeight() * 0.3f, Colour(0xff479c4d),
                            r.getRight(), r.getBottom(), true);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(r, 2.0f);
    } else {
        g.setColour(Colour(0xff0d0e10));
        g.fillRoundedRectangle(r.translated(0, 2), 2.0f);
        g.setGradientFill(ColourGradient(Colour(0xff3d4146), 0, r.getY(), Colour(0xff27292d), 0, r.getBottom(), false));
        g.fillRoundedRectangle(r, 2.0f);
        g.setColour(Colours::white.withAlpha(0.14f));
        g.fillRect(r.getX() + 2, r.getY(), r.getWidth() - 4, 1.0f);
    }
    if (over) {
        g.setColour(Colours::white.withAlpha(0.05f));
        g.fillRoundedRectangle(r, 2.0f);
    }
    // lamp + caption
    const auto f = Fonts::get().labelBold(12.0f, 0.08f);
    const float tw = juce::GlyphArrangement::getStringWidth(f, getButtonText());
    const float x0 = r.getCentreX() - (tw + 15.0f) * 0.5f;
    Rectangle<float> lamp(x0, r.getCentreY() - 4.0f, 8.0f, 8.0f);
    if (on) {
        juce::Path lp;
        lp.addEllipse(lamp);
        juce::DropShadow(Colour(0xff6fda75), 8, {}).drawForPath(g, lp);
        ColourGradient lg(Colour(0xffe5ffe6), lamp.getX() + 3.2f, lamp.getY() + 2.8f, Colour(0xff1d5a26), lamp.getRight(),
                          lamp.getBottom(), true);
        lg.addColour(0.55, Colour(0xff6fda75));
        g.setGradientFill(lg);
    } else {
        g.setGradientFill(ColourGradient(Colour(0xff59524a), lamp.getX() + 3.2f, lamp.getY() + 2.8f, Colour(0xff231f1b),
                                         lamp.getRight(), lamp.getBottom(), true));
    }
    g.fillEllipse(lamp);
    ui::text(g, getButtonText(), f, on ? Colour(0xff0f2414) : Colour(0xff9aa0a6),
         {x0 + 15.0f, r.getY(), tw + 4.0f, r.getHeight()}, juce::Justification::centredLeft);
}

BigKey::BigKey(juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::String caption)
    : juce::Button(caption), attach_(s, id, *this) {
    setClickingTogglesState(true);
}

void BigKey::paintButton(Graphics& g, bool over, bool down) {
    auto r = getLocalBounds().toFloat().withTrimmedBottom(3.0f);
    const bool on = getToggleState();
    const float press = down ? 2.0f : 0.0f;
    if (on) {
        juce::Path p;
        p.addRoundedRectangle(r, 3.0f);
        juce::DropShadow(Colour(0x4cf8ac3d), 16, {}).drawForPath(g, p);
        g.setColour(Colour(0xff3b2606));
        g.fillRoundedRectangle(r.translated(0, 3), 3.0f);
        r = r.translated(0, press);
        g.setGradientFill(ColourGradient(Colour(0xffffd474), r.getCentreX(), r.getY() + r.getHeight() * 0.25f,
                                         Colour(0xffe1901f), r.getRight(), r.getBottom(), true));
    } else {
        g.setColour(Colour(0xff4c5358));
        g.fillRoundedRectangle(r.translated(0, 3), 3.0f);
        r = r.translated(0, press);
        g.setGradientFill(ColourGradient(Colour(0xffd3d6d8), 0, r.getY(), Colour(0xff9fa5a9), 0, r.getBottom(), false));
    }
    g.fillRoundedRectangle(r, 3.0f);
    g.setColour(Colours::white.withAlpha(on ? 0.5f : 0.6f));
    g.fillRect(r.getX() + 3, r.getY(), r.getWidth() - 6, 1.0f);
    if (over) {
        g.setColour(Colours::white.withAlpha(0.08f));
        g.fillRoundedRectangle(r, 3.0f);
    }
    ui::text(g, getButtonText(), Fonts::get().labelBold(12.5f, 0.1f), on ? Colour(0xff2a1a05) : Colour(0xff232a30), r,
         juce::Justification::centred);
}

// ---------------------------------------------------------------- slide switch

SlideSwitch::SlideSwitch(juce::AudioProcessorValueTreeState& s, const juce::String& id, juce::StringArray labels)
    : labels_(std::move(labels)),
      attach_(*s.getParameter(id), [this](float v) {
          index_ = juce::roundToInt(v);
          startTimerHz(60);
          repaint();
      }) {
    attach_.sendInitialUpdate();
    thumb_ = (float)index_;
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void SlideSwitch::timerCallback() {
    thumb_ += ((float)index_ - thumb_) * 0.35f;
    if (std::abs(thumb_ - (float)index_) < 0.01f) {
        thumb_ = (float)index_;
        stopTimer();
    }
    repaint();
}

void SlideSwitch::mouseDown(const juce::MouseEvent& e) {
    const int i = e.x < getWidth() / 2 ? 0 : 1;
    if (i != index_) attach_.setValueAsCompleteGesture((float)i);
}

void SlideSwitch::paint(Graphics& g) {
    auto r = getLocalBounds().toFloat();
    g.setColour(Colours::white.withAlpha(0.5f));
    g.fillRoundedRectangle(r.translated(0, 1), 3.0f);
    g.setGradientFill(ColourGradient(Colour(0xff1a1d21), 0, r.getY(), Colour(0xff2b3036), 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, 3.0f);
    for (int i = 0; i < 3; ++i) {
        g.setColour(Colours::black.withAlpha(0.5f * (1.0f - (float)i / 3.0f)));
        g.fillRect(r.getX() + 2, r.getY() + (float)i, r.getWidth() - 4, 1.0f);
    }
    const float half = r.getWidth() * 0.5f;
    Rectangle<float> th(r.getX() + 2.0f + thumb_ * half, r.getY() + 2.0f, half - 4.0f, r.getHeight() - 4.0f);
    g.setColour(Colours::black.withAlpha(0.6f));
    g.fillRoundedRectangle(th.translated(0, 1), 2.0f);
    g.setGradientFill(ColourGradient(Colour(0xfff2efe6), 0, th.getY(), Colour(0xffbdb8ab), 0, th.getBottom(), false));
    g.fillRoundedRectangle(th, 2.0f);
    g.setColour(Colours::black.withAlpha(0.12f));
    for (float x = th.getX(); x < th.getRight(); x += 3.0f) g.fillRect(x, th.getY(), 1.0f, th.getHeight());
    g.setColour(Colours::white);
    g.fillRect(th.getX() + 1, th.getY(), th.getWidth() - 2, 1.0f);
    const auto f = Fonts::get().labelBold(11.0f, 0.04f);
    for (int i = 0; i < labels_.size(); ++i)
        text(g, labels_[i], f, i == index_ ? Colour(0xff121417) : Colour(0xff8c939b),
             {r.getX() + (float)i * half, r.getY(), half, r.getHeight()}, juce::Justification::centred);
}

} // namespace ui
