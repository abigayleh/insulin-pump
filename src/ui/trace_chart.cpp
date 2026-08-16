#include "ui/trace_chart.h"

#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <utility>

namespace pump::ui {

TraceChart::TraceChart(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumHeight(40);
}

void TraceChart::setSeries(std::vector<double> values) {
    values_ = std::move(values);
    update();
}

void TraceChart::setValueRange(double low, double high) {
    // A degenerate range would divide by zero in mapY; keep the previous one instead.
    if (std::isfinite(low) && std::isfinite(high) && high > low) {
        low_ = low;
        high_ = high;
        update();
    }
}

void TraceChart::setBand(double low, double high, const char* colorToken, double opacity) {
    bandLow_ = low;
    bandHigh_ = high;
    bandColor_ = colorToken;
    bandOpacity_ = opacity;
    update();
}

void TraceChart::setGridLines(std::vector<double> values) {
    gridLines_ = std::move(values);
    update();
}

void TraceChart::setLineColor(const char* token) {
    lineColor_ = token;
    update();
}

void TraceChart::setLineWidth(double pixels) {
    lineWidth_ = pixels;
    update();
}

void TraceChart::setEndCap(bool enabled, const char* token) {
    endCap_ = enabled;
    endCapColor_ = token;
    update();
}

double TraceChart::mapY(double value, double top, double height) const {
    const double clamped = std::clamp(value, low_, high_);
    const double unit = (clamped - low_) / (high_ - low_);
    return top + height * (1.0 - unit);
}

void TraceChart::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF frame = rect();
    const double top = frame.top();
    const double height = frame.height();
    const double left = frame.left();
    const double width = frame.width();

    if (height <= 0.0 || width <= 0.0) {
        return;
    }

    // Target band, drawn first so everything else sits over it.
    if (bandHigh_ > bandLow_) {
        const double bandTop = mapY(bandHigh_, top, height);
        const double bandBottom = mapY(bandLow_, top, height);
        painter.fillRect(QRectF(left, bandTop, width, bandBottom - bandTop),
                         theme::colorAlpha(bandColor_, bandOpacity_));

        QPen edge(theme::colorAlpha(bandColor_, 0.35));
        edge.setStyle(Qt::DashLine);
        edge.setWidthF(1.0);
        painter.setPen(edge);
        painter.drawLine(QPointF(left, bandTop), QPointF(left + width, bandTop));
        painter.drawLine(QPointF(left, bandBottom), QPointF(left + width, bandBottom));
    }

    painter.setPen(QPen(theme::color(theme::kBorder), 1.0));
    for (double value : gridLines_) {
        const double y = mapY(value, top, height);
        painter.drawLine(QPointF(left, y), QPointF(left + width, y));
    }

    // Fewer than two samples is not a trace; an empty frame is honest, a flat line is not.
    if (values_.size() < 2) {
        return;
    }

    const double step = width / static_cast<double>(values_.size() - 1);
    QPainterPath path;
    QPointF last;
    for (std::size_t i = 0; i < values_.size(); ++i) {
        const QPointF point(left + step * static_cast<double>(i), mapY(values_[i], top, height));
        if (i == 0) {
            path.moveTo(point);
        } else {
            path.lineTo(point);
        }
        last = point;
    }

    QPen line(theme::color(lineColor_));
    line.setWidthF(lineWidth_);
    line.setJoinStyle(Qt::RoundJoin);
    line.setCapStyle(Qt::RoundCap);
    painter.setPen(line);
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);

    if (endCap_) {
        // Nudged inside the frame so the dot is not clipped by the widget edge.
        const QPointF centre(std::min(last.x(), left + width - 5.0), last.y());
        painter.setPen(Qt::NoPen);
        painter.setBrush(theme::color(endCapColor_));
        painter.drawEllipse(centre, 4.0, 4.0);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(theme::colorAlpha(endCapColor_, 0.4), 1.0));
        painter.drawEllipse(centre, 8.0, 8.0);
    }
}

} // namespace pump::ui
