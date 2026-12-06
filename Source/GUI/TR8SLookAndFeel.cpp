#include "TR8SLookAndFeel.h"
#include <cmath>

namespace ReplicantTR8S {

TR8SLookAndFeel::TR8SLookAndFeel() {
    setColour(juce::ComboBox::backgroundColourId, juce::Colour(0xff10161d));
    setColour(juce::ComboBox::textColourId, juce::Colour(0xffe8f1f8));
    setColour(juce::ComboBox::outlineColourId, juce::Colour(0xff2a3745));
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff10161d));
    setColour(juce::PopupMenu::textColourId, juce::Colour(0xffd9e6f0));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff1b4a5c));
}

juce::Colour TR8SLookAndFeel::getChannelColour(int ch) {
    static const juce::Colour kColours[11] = {
        juce::Colour(0xffff2b3a), // 0: BD - Crimson Red
        juce::Colour(0xffff7a1a), // 1: SD - Bright Orange
        juce::Colour(0xffffbe1a), // 2: LT - Amber Gold
        juce::Colour(0xffe6e619), // 3: MT - Yellow
        juce::Colour(0xff84e824), // 4: HT - Chartreuse Green
        juce::Colour(0xffc93bff), // 5: RS - Magenta Violet
        juce::Colour(0xffff3ba8), // 6: HC - Hot Pink
        juce::Colour(0xff1ae5ff), // 7: CH - Cyan
        juce::Colour(0xff1a9cff), // 8: OH - Electric Blue
        juce::Colour(0xff38ff9c), // 9: CC - Emerald Aqua
        juce::Colour(0xff52ffda)  // 10: RC - Mint Teal
    };
    return kColours[juce::jlimit(0, 10, ch)];
}

void TR8SLookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                                       juce::Slider& slider) {
    // Potenciometro moderno: arco de valor na cor de destaque, corpo plano escuro e indicador.
    // Se o slider tiver a propriedade "bigDial", desenha tambem o valor numerico ao centro.
    const bool big = slider.getProperties().contains("bigDial");
    const float size = static_cast<float>(juce::jmin(width, height));
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;
    const float stroke = big ? 8.0f : juce::jmax(2.8f, size * 0.065f);
    const float radius = size * 0.5f - stroke * 0.5f - (big ? 3.0f : 2.0f);
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

    juce::Colour accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
    if (accent.isTransparent())
        accent = juce::Colour(0xff00e5ff);
    if (!slider.isEnabled())
        accent = accent.withSaturation(0.1f);

    const juce::PathStrokeType roundStroke(stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);

    // Calha do arco
    juce::Path track;
    track.addCentredArc(cx, cy, radius, radius, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour(0xff222a33));
    g.strokePath(track, roundStroke);

    // Arco de valor com brilho suave
    if (sliderPos > 0.003f) {
        juce::Path val;
        val.addCentredArc(cx, cy, radius, radius, 0.0f, rotaryStartAngle, angle, true);
        g.setColour(accent.withAlpha(0.20f));
        g.strokePath(val, juce::PathStrokeType(stroke + 5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour(accent);
        g.strokePath(val, roundStroke);
    }

    // Corpo
    const float bodyR = radius - stroke * 0.5f - (big ? 9.0f : 4.0f);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillEllipse(cx - bodyR, cy - bodyR + 2.0f, bodyR * 2.0f, bodyR * 2.0f);
    juce::ColourGradient body(juce::Colour(0xff2d353f), cx, cy - bodyR, juce::Colour(0xff151a20), cx, cy + bodyR, false);
    g.setGradientFill(body);
    g.fillEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour(juce::Colours::white.withAlpha(0.09f));
    g.drawEllipse(cx - bodyR + 0.6f, cy - bodyR + 0.6f, bodyR * 2.0f - 1.2f, bodyR * 2.0f - 1.2f, 1.0f);

    if (!big) {
        // Indicador
        const float sa = std::sin(angle);
        const float ca = -std::cos(angle);
        g.setColour(juce::Colours::white);
        g.drawLine(cx + sa * bodyR * 0.32f, cy + ca * bodyR * 0.32f, cx + sa * bodyR * 0.88f, cy + ca * bodyR * 0.88f,
                   juce::jmax(2.2f, size * 0.05f));
    } else {
        // Ponto indicador no arco e valor ao centro
        g.setColour(juce::Colours::white);
        const float dotR = stroke * 0.55f;
        g.fillEllipse(cx + std::sin(angle) * radius - dotR, cy - std::cos(angle) * radius - dotR, dotR * 2.0f, dotR * 2.0f);

        g.setColour(juce::Colours::white);
        g.setFont(juce::Font(juce::FontOptions(bodyR * 0.62f, juce::Font::bold)));
        g.drawText(juce::String(slider.getValue(), 1), juce::Rectangle<float>(cx - bodyR, cy - bodyR * 0.52f, bodyR * 2.0f, bodyR * 0.86f),
                   juce::Justification::centred, false);
        g.setColour(accent);
        g.setFont(juce::Font(juce::FontOptions(bodyR * 0.2f, juce::Font::bold)));
        g.drawText("BPM", juce::Rectangle<float>(cx - bodyR, cy + bodyR * 0.30f, bodyR * 2.0f, bodyR * 0.3f),
                   juce::Justification::centred, false);
    }
}

void TR8SLookAndFeel::drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                                       float sliderPos, float /*minSliderPos*/, float /*maxSliderPos*/,
                                       const juce::Slider::SliderStyle /*style*/, juce::Slider& slider) {
    const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
    const float topY = static_cast<float>(y) + 8.0f;
    const float botY = static_cast<float>(y + height) - 8.0f;
    const float trackH = std::max(10.0f, botY - topY);

    juce::Colour ledCol = slider.findColour(juce::Slider::trackColourId);
    if (ledCol.isTransparent())
        ledCol = juce::Colour(0xff00ff66);

    // 1. Tubo luminoso (estilo faders iluminados do painel): contorno na cor do canal
    juce::Rectangle<float> tube(cx - 7.0f, topY - 4.0f, 14.0f, trackH + 8.0f);
    g.setColour(ledCol.withAlpha(0.16f));
    g.fillRoundedRectangle(tube.expanded(2.5f), 7.0f);
    g.setColour(juce::Colour(0xff05070a));
    g.fillRoundedRectangle(tube, 5.5f);

    // 2. Enchimento luminoso do fundo ate a pega
    const float clampedPos = juce::jlimit(topY, botY, sliderPos);
    const float fillTop = clampedPos;
    if (botY - fillTop > 0.5f) {
        juce::Rectangle<float> fill(tube.getX() + 3.0f, fillTop, tube.getWidth() - 6.0f, botY + 1.0f - fillTop);
        juce::ColourGradient fg(ledCol.withAlpha(0.95f), fill.getX(), fill.getY(),
                                ledCol.withAlpha(0.45f), fill.getX(), fill.getBottom(), false);
        g.setGradientFill(fg);
        g.fillRoundedRectangle(fill, 2.5f);
    }
    g.setColour(ledCol.withAlpha(0.95f));
    g.drawRoundedRectangle(tube, 5.5f, 1.6f);

    // 3. Pega do fader: escura, com aresta superior clara e linha central
    const float capW = std::min(static_cast<float>(width) - 2.0f, 30.0f);
    const float capH = 16.0f;
    juce::Rectangle<float> capRect(cx - capW * 0.5f, clampedPos - capH * 0.5f, capW, capH);

    g.setColour(juce::Colours::black.withAlpha(0.7f));
    g.fillRoundedRectangle(capRect.translated(0.0f, 2.0f), 3.0f);

    juce::ColourGradient capGrad(juce::Colour(0xff4a5058), capRect.getX(), capRect.getY(),
                                 juce::Colour(0xff15191d), capRect.getX(), capRect.getBottom(), false);
    g.setGradientFill(capGrad);
    g.fillRoundedRectangle(capRect, 3.0f);

    g.setColour(juce::Colour(0xff0a0c0e));
    g.drawRoundedRectangle(capRect, 3.0f, 1.0f);
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.drawHorizontalLine(static_cast<int>(capRect.getY() + 1.5f), capRect.getX() + 3.0f, capRect.getRight() - 3.0f);
    g.setColour(juce::Colours::white);
    g.fillRect(capRect.getX() + 4.0f, clampedPos - 1.0f, capRect.getWidth() - 8.0f, 2.0f);
}

void TR8SLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button, const juce::Colour& backgroundColour,
                                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) {
    auto r = button.getLocalBounds().toFloat().reduced(0.5f);
    const float corner = juce::jmin(9.0f, r.getHeight() * 0.32f);

    juce::Colour c = backgroundColour;
    if (shouldDrawButtonAsDown)             c = c.darker(0.22f);
    else if (shouldDrawButtonAsHighlighted) c = c.brighter(0.14f);

    juce::ColourGradient grad(c.brighter(0.06f), r.getX(), r.getY(), c.darker(0.10f), r.getX(), r.getBottom(), false);
    g.setGradientFill(grad);
    g.fillRoundedRectangle(r, corner);

    g.setColour(c.brighter(0.35f).withAlpha(0.30f));
    g.drawRoundedRectangle(r, corner, 1.0f);
}

void TR8SLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                                   int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                                   juce::ComboBox& box) {
    juce::Rectangle<float> r(0.5f, 0.5f, static_cast<float>(width) - 1.0f, static_cast<float>(height) - 1.0f);
    const float corner = juce::jmin(8.0f, r.getHeight() * 0.32f);
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle(r, corner);
    g.setColour(box.findColour(juce::ComboBox::outlineColourId));
    g.drawRoundedRectangle(r, corner, 1.0f);

    // Seta em forma de chevron
    const float ax = static_cast<float>(width) - 14.0f;
    const float ay = static_cast<float>(height) * 0.5f;
    juce::Path arrow;
    arrow.startNewSubPath(ax - 4.0f, ay - 2.0f);
    arrow.lineTo(ax, ay + 2.5f);
    arrow.lineTo(ax + 4.0f, ay - 2.0f);
    g.setColour(box.findColour(juce::ComboBox::textColourId).withAlpha(0.8f));
    g.strokePath(arrow, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font TR8SLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight) {
    // Tamanho minimo maior para melhorar a legibilidade dos botoes pequenos
    float sz = juce::jlimit(10.5f, 14.0f, static_cast<float>(buttonHeight) * 0.48f);
    return juce::Font(juce::FontOptions(sz, juce::Font::bold));
}

juce::Font TR8SLookAndFeel::getComboBoxFont(juce::ComboBox& box) {
    // As listas pendentes do ecra LCD sao estreitas: tipo de letra compacto
    return juce::Font(juce::FontOptions(juce::jmin(13.0f, static_cast<float>(box.getHeight()) * 0.62f)));
}

static void drawDigit7Seg(juce::Graphics& g, float x, float y, float w, float h, int digit, juce::Colour onCol, juce::Colour offCol) {
    // Segments: 0=Top, 1=TopRight, 2=BotRight, 3=Bot, 4=BotLeft, 5=TopLeft, 6=Mid
    static const uint8_t segMask[10] = {
        0b0111111, // 0
        0b0000110, // 1
        0b1011011, // 2
        0b1001111, // 3
        0b1100110, // 4
        0b1101101, // 5
        0b1111101, // 6
        0b0000111, // 7
        0b1111111, // 8
        0b1101111  // 9
    };
    uint8_t m = (digit >= 0 && digit <= 9) ? segMask[digit] : 0;
    float t = std::max(2.0f, w * 0.16f);
    float halfH = h * 0.5f;

    auto drawSeg = [&](float sx, float sy, float sw, float sh, bool lit) {
        g.setColour(lit ? onCol : offCol);
        g.fillRoundedRectangle(sx, sy, sw, sh, 1.0f);
    };

    drawSeg(x + t, y, w - 2 * t, t, (m & (1 << 0)) != 0);                   // Top
    drawSeg(x + w - t, y + t, t, halfH - t * 1.2f, (m & (1 << 1)) != 0);    // TopRight
    drawSeg(x + w - t, y + halfH + t * 0.2f, t, halfH - t * 1.2f, (m & (1 << 2)) != 0); // BotRight
    drawSeg(x + t, y + h - t, w - 2 * t, t, (m & (1 << 3)) != 0);           // Bot
    drawSeg(x, y + halfH + t * 0.2f, t, halfH - t * 1.2f, (m & (1 << 4)) != 0); // BotLeft
    drawSeg(x, y + t, t, halfH - t * 1.2f, (m & (1 << 5)) != 0);            // TopLeft
    drawSeg(x + t, y + halfH - t * 0.5f, w - 2 * t, t, (m & (1 << 6)) != 0);// Mid
}

void TR8SLookAndFeel::drawSevenSegmentNumber(juce::Graphics& g, juce::Rectangle<float> bounds,
                                             double value, juce::Colour ledColour) {
    // Deep recessed crimson acrylic screen
    g.setColour(juce::Colour(0xff0c0406));
    g.fillRoundedRectangle(bounds, 4.0f);
    g.setColour(juce::Colour(0xff3a141c));
    g.drawRoundedRectangle(bounds, 4.0f, 1.3f);

    int tenths = static_cast<int>(std::round(juce::jlimit(40.0, 300.0, value) * 10.0));
    int dHundreds = (tenths / 1000) % 10;
    int dTens     = (tenths / 100) % 10;
    int dOnes     = (tenths / 10) % 10;
    int dFrac     = tenths % 10;

    float padX = 7.0f;
    float padY = 5.0f;
    float availW = bounds.getWidth() - padX * 2.0f;
    float digitH = bounds.getHeight() - padY * 2.0f;
    float digitW = availW * 0.21f;
    float gap = availW * 0.045f;

    juce::Colour offCol = ledColour.withAlpha(0.11f);
    float curX = bounds.getX() + padX;
    float topY = bounds.getY() + padY;

    drawDigit7Seg(g, curX, topY, digitW, digitH, dHundreds > 0 ? dHundreds : -1, ledColour, offCol);
    curX += digitW + gap;
    drawDigit7Seg(g, curX, topY, digitW, digitH, dTens, ledColour, offCol);
    curX += digitW + gap;
    drawDigit7Seg(g, curX, topY, digitW, digitH, dOnes, ledColour, offCol);

    // Decimal dot
    g.setColour(ledColour);
    g.fillEllipse(curX + digitW + gap * 0.2f, topY + digitH - 3.5f, 3.2f, 3.2f);

    curX += digitW + gap * 1.4f;
    drawDigit7Seg(g, curX, topY + digitH * 0.12f, digitW * 0.85f, digitH * 0.88f, dFrac, ledColour, offCol);
}

} // namespace ReplicantTR8S
