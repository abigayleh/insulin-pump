#include "ui/ui_primitives.h"

#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyle>

#include <algorithm>
#include <cmath>

namespace pump::ui {

namespace {

void repolish(QWidget* widget) {
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

void setRole(QWidget* widget, const char* role) {
    widget->setProperty("role", QLatin1String(role));
    repolish(widget);
}

void setButtonVariant(QPushButton* button, const char* variant) {
    button->setProperty("btn", QLatin1String(variant));
    button->setCursor(Qt::PointingHandCursor);
    repolish(button);
}

QLabel* captionLabel(const QString& text, const char* colorToken) {
    auto* label = new QLabel(text.toUpper());
    label->setFont(theme::mono(10, QFont::Normal, 0.16));
    label->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(colorToken)));
    return label;
}

QLabel* monoLabel(const QString& text, int pixelSize, const char* colorToken, int weight,
                  double trackingEm) {
    auto* label = new QLabel(text);
    label->setFont(theme::mono(pixelSize, weight, trackingEm));
    label->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(colorToken)));
    return label;
}

QLabel* sansLabel(const QString& text, int pixelSize, const char* colorToken, int weight) {
    auto* label = new QLabel(text);
    label->setFont(theme::sans(pixelSize, weight));
    label->setStyleSheet(QStringLiteral("color: %1;").arg(QLatin1String(colorToken)));
    return label;
}

QFrame* surface(const char* role) {
    auto* frame = new QFrame;
    setRole(frame, role);
    return frame;
}

QFrame* horizontalRule(const char* colorToken) {
    auto* rule = new QFrame;
    rule->setFixedHeight(1);
    rule->setStyleSheet(
        QStringLiteral("background: %1; border: none;").arg(QLatin1String(colorToken)));
    return rule;
}

QLabel* chip(const QString& text, const char* fgToken, const char* bgToken,
             const char* borderToken) {
    auto* label = new QLabel(text);
    label->setFont(theme::mono(10, QFont::DemiBold, 0.1));
    label->setAlignment(Qt::AlignCenter);
    label->setStyleSheet(
        QStringLiteral("color: %1; background: %2; border: 1px solid %3;"
                       " border-radius: 3px; padding: 4px 9px;")
            .arg(QLatin1String(fgToken))
            .arg(bgToken != nullptr ? QLatin1String(bgToken) : QLatin1String("transparent"))
            .arg(QLatin1String(borderToken)));
    return label;
}

MeterBar::MeterBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(barHeight_);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void MeterBar::setFraction(double fraction) {
    // A non-finite fraction reads as empty rather than painting an undefined width.
    const double next = std::isfinite(fraction) ? std::clamp(fraction, 0.0, 1.0) : 0.0;
    if (next != fraction_) {
        fraction_ = next;
        update();
    }
}

void MeterBar::setFillColor(const char* token) {
    if (token != fill_) {
        fill_ = token;
        update();
    }
}

void MeterBar::setBarHeight(int pixels) {
    barHeight_ = pixels;
    setFixedHeight(pixels);
    update();
}

void MeterBar::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);

    const double radius = barHeight_ / 2.0;
    const QRectF track(0.0, 0.0, static_cast<double>(width()), static_cast<double>(barHeight_));

    painter.setBrush(theme::color(theme::kBorderSubtle));
    painter.drawRoundedRect(track, radius, radius);

    if (fraction_ <= 0.0) {
        return;
    }
    QRectF filled = track;
    filled.setWidth(track.width() * fraction_);
    painter.setBrush(theme::color(fill_));
    painter.drawRoundedRect(filled, radius, radius);
}

} // namespace pump::ui
