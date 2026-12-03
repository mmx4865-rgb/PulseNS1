#include "ConsoleUI.h"

namespace ui {

using juce::Colour;
namespace Colours = juce::Colours;
using juce::ColourGradient;
using juce::Graphics;
using juce::Rectangle;

// ---------------------------------------------------------------- helpers

juce::String kr(const char* s) { return juce::String::fromUTF8(s); }

juce::Image& noiseTexture() {
    // Fine dark grain, like the mock's SVG fractal-noise overlay.
    static juce::Image img = [] {
        juce::Image im(juce::Image::ARGB, 160, 160, true);
        juce::Random r(1234);
        juce::Image::BitmapData bd(im, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < 160; ++y)
            for (int x = 0; x < 160; ++x) bd.setPixelColour(x, y, Colours::black.withAlpha(0.14f + 0.28f * r.nextFloat()));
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
              juce::Justification j, float glowAlpha, float sp) {
    g.setFont(f);
    if (glowAlpha > 0.0f) {
        g.setColour(c.withAlpha(glowAlpha * 0.22f));
        const float k = sp * 0.7f;
        for (auto [dx, dy] : {std::pair{-sp, 0.0f}, {sp, 0.0f}, {0.0f, -sp}, {0.0f, sp}, {-k, -k}, {k, k}, {k, -k}, {-k, k}})
            g.drawText(s, r.translated(dx, dy), j, false);
    }
    g.setColour(c);
    g.drawText(s, r, j, false);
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

void glow(Graphics& g, const juce::Path& p, Colour c, int radius) {
    juce::DropShadow(c, radius, {}).drawForPath(g, p);
}

void arc(Graphics& g, Rectangle<float> b, float a0, float a1, float thick) {
    juce::Path p;
    p.addCentredArc(b.getCentreX(), b.getCentreY(), b.getWidth() * 0.5f, b.getHeight() * 0.5f, 0.0f, a0, a1, true);
    g.strokePath(p, juce::PathStrokeType(thick));
}

float textWidth(const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidth(f, s); }

float valueWithUnit(Graphics& g, const juce::String& v, const juce::Font& vf, Colour vc, const juce::String& u,
                    const juce::Font& uf, Colour uc, Rectangle<float> r, juce::Justification j, float gap,
                    float baseline, float glowAlpha) {
    const float vw = textWidth(vf, v), uw = u.isEmpty() ? 0.0f : textWidth(uf, u);
    const float total = vw + (u.isEmpty() ? 0.0f : gap + uw);
    float x = r.getX();
    if (j.testFlags(juce::Justification::horizontallyCentred)) x = r.getCentreX() - total * 0.5f;
    else if (j.testFlags(juce::Justification::right)) x = r.getRight() - total;
    // A box whose bottom sits `descent` below the baseline puts the glyphs on the baseline.
    const float vd = vf.getDescent(), ud = uf.getDescent();
    glowText(g, v, vf, vc, {x, baseline + vd - vf.getHeight(), vw + 4.0f, vf.getHeight()},
             juce::Justification::bottomLeft, glowAlpha);
    if (u.isNotEmpty())
        text(g, u, uf, uc, {x + vw + gap, baseline + ud - uf.getHeight(), uw + 4.0f, uf.getHeight()},
             juce::Justification::bottomLeft);
    return total;
}

juce::String fmt(float v, int decimals) {
    auto s = juce::String(v, decimals);
    if (s.startsWith("-") && s.removeCharacters("-0.").isEmpty()) s = s.substring(1);
    return s;
}

juce::String Live::rateText() const {
    if (sampleRate <= 0) return "-- kHz";
    return juce::String(sampleRate / 1000.0, std::fmod(sampleRate, 1000.0) == 0.0 ? 0 : 1) + " kHz";
}

juce::String Live::latencyText() const {
    return sampleRate > 0 ? juce::String(1000.0 * latency / sampleRate, 1) + " ms" : juce::String("0.0 ms");
}

// ---------------------------------------------------------------- knob

Knob::Knob(Skin& s, juce::AudioProcessorValueTreeState& st, const juce::String& id, int c)
    : param(*st.getParameter(id)), ctl(c), skin_(s), attach_(st, id, *this) {
    setSliderStyle(juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    setRotaryParameters(juce::degreesToRadians(-135.0f), juce::degreesToRadians(135.0f), true);
    setMouseDragSensitivity(220);
    setVelocityBasedMode(false);
    setDoubleClickReturnValue(true, param.convertFrom0to1(param.getDefaultValue()));
    setPopupDisplayEnabled(false, false, nullptr);
    setScrollWheelEnabled(true);
}

void Knob::paint(Graphics& g) {
    if (skin_.theme) skin_.theme->drawKnob(g, *this);
}

// ---------------------------------------------------------------- readout

Readout::Readout(Skin& s, Knob& k, juce::String unit, int decimals, float displaySign)
    : skin_(s), knob_(k), unit_(std::move(unit)), decimals_(decimals), sign_(displaySign) {
    knob_.addListener(this);
    setMouseCursor(juce::MouseCursor::IBeamCursor);
    setTooltip(kr("클릭해서 값을 직접 입력 (Enter 적용 / Esc 취소)"));
}

Readout::~Readout() { knob_.removeListener(this); }

juce::String Readout::valueText(bool withPlus) const {
    const double v = knob_.getValue() * sign_;
    juce::String t = decimals_ == 0 ? juce::String(juce::roundToInt(v)) : fmt((float)v, decimals_);
    if (withPlus && unit_ != "%" && v >= 0.5 * std::pow(10.0, -decimals_)) t = "+" + t;
    return t;
}

bool Readout::parse(const juce::String& s, float sign, double& out) {
    auto t = s.trim().toLowerCase().replace("dbfs", "").replace("db", "").replace("%", "").replace(",", ".").trim();
    if (t.isEmpty() || !t.containsAnyOf("0123456789")) return false;
    if (!t.removeCharacters("+-.0123456789").isEmpty()) return false;
    double v = t.getDoubleValue();
    if (sign < 0) v = std::abs(v); // Breath Level "-12 dB below speech": accept 12 or -12
    out = v;
    return true;
}

void Readout::paint(Graphics& g) {
    if (skin_.theme) skin_.theme->drawReadout(g, *this, isMouseOver(true) && editor_ == nullptr);
}

void Readout::resized() {
    if (editor_) editor_->setBounds(getLocalBounds());
}

void Readout::mouseUp(const juce::MouseEvent& e) {
    if (e.mouseWasClicked() && editor_ == nullptr) beginEdit();
}

void Readout::beginEdit() {
    editor_ = std::make_unique<juce::TextEditor>();
    auto& ed = *editor_;
    ed.setInputRestrictions(12, "+-.,0123456789dDbBfFsS% ");
    if (skin_.theme) skin_.theme->styleEditor(ed, *this);
    ed.setText(valueText(false), false);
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
        knob_.setValue(juce::jlimit(range.getStart(), range.getEnd(), v), juce::sendNotificationSync);
    }
    cancel();
}

void Readout::cancel() {
    if (editor_ == nullptr) return;
    editor_->removeListener(this);
    editor_->setVisible(false);
    // Delete asynchronously: we may be inside the editor's own callback.
    juce::MessageManager::callAsync([p = editor_.release()] { delete p; });
    repaint();
}

// ---------------------------------------------------------------- key

Key::Key(Skin& s, juce::AudioProcessorValueTreeState& st, const juce::String& id, Kind k, juce::String caption)
    : juce::Button(caption), kind(k), skin_(s), attach_(st, id, *this) {
    setClickingTogglesState(true);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void Key::paintButton(Graphics& g, bool over, bool down) {
    if (skin_.theme) skin_.theme->drawKey(g, *this, getToggleState(), over, down);
}

// ---------------------------------------------------------------- selector

Selector::Selector(Skin& s, juce::AudioProcessorValueTreeState& st, const juce::String& id)
    : skin_(s), attach_(*st.getParameter(id), [this](float v) {
          index_ = juce::roundToInt(v);
          startTimerHz(60);
          repaint();
      }) {
    attach_.sendInitialUpdate();
    thumb_ = (float)index_;
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

void Selector::timerCallback() {
    thumb_ += ((float)index_ - thumb_) * 0.35f;
    if (std::abs(thumb_ - (float)index_) < 0.01f) {
        thumb_ = (float)index_;
        stopTimer();
    }
    repaint();
}

void Selector::mouseDown(const juce::MouseEvent& e) {
    const bool toggles = skin_.theme && skin_.theme->selectorToggles();
    const int i = toggles ? 1 - index_ : (e.x < getWidth() / 2 ? 0 : 1);
    if (i != index_) attach_.setValueAsCompleteGesture((float)i);
}

void Selector::paint(Graphics& g) {
    if (skin_.theme) skin_.theme->drawSelector(g, *this);
}

// ---------------------------------------------------------------- theme picker

juce::String ThemePicker::nameOf(int i) {
    static const char* n[4] = {"A · 빈티지 콘솔", "B · 다크 글래스", "C · 크림 스튜디오", "D · 네온 홀로"};
    return kr(n[juce::jlimit(0, 3, i)]);
}

juce::String ThemePicker::getTooltip() {
    return kr("UI 테마: ") + nameOf(hover >= 0 ? hover : current);
}

void ThemePicker::paint(Graphics& g) {
    if (skin_.theme) skin_.theme->drawPicker(g, *this);
}

void ThemePicker::mouseDown(const juce::MouseEvent& e) {
    const int i = segAt(e.x);
    if (i != current && onPick) {
        // The editor rebuilds the layout: defer so we are not inside our own handler.
        juce::Component::SafePointer<ThemePicker> self(this);
        juce::MessageManager::callAsync([self, i] {
            if (self && self->onPick) self->onPick(i);
        });
    }
}

} // namespace ui
