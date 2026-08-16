#include "ui/basal_profile_bars.h"

#include "ui/theme.h"

#include <QPainter>

#include <algorithm>

namespace pump::ui {

namespace {
constexpr int kHoursPerDay = 24;
}

BasalProfileBars::BasalProfileBars(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(54);
}

void BasalProfileBars::setProfile(const BasalProfile& profile, TimeOfDay now) {
    hourlyRates_.clear();
    hourlyRates_.reserve(kHoursPerDay);

    peakRate_ = 0.0;
    for (int hour = 0; hour < kHoursPerDay; ++hour) {
        const auto at = TimeOfDay::of(hour, 0);
        // Every whole hour is a valid time of day, so this cannot fail; fall back to zero rather
        // than assume it.
        const double rate = at.isOk() ? profile.rateAt(at.value()).count() : 0.0;
        hourlyRates_.push_back(rate);
        peakRate_ = std::max(peakRate_, rate);
    }

    // A flat zero profile would otherwise divide by zero when scaling the bars.
    if (peakRate_ <= 0.0) {
        peakRate_ = 1.0;
    }
    currentHour_ = static_cast<int>(now.hour());
    hasProfile_ = true;
    update();
}

void BasalProfileBars::paintEvent(QPaintEvent* /*event*/) {
    if (!hasProfile_) {
        return;
    }

    QPainter painter(this);
    painter.setPen(Qt::NoPen);

    const double gap = 2.0;
    const double totalGap = gap * (kHoursPerDay - 1);
    const double barWidth = (static_cast<double>(width()) - totalGap) / kHoursPerDay;
    const double fullHeight = static_cast<double>(height());

    for (int hour = 0; hour < kHoursPerDay; ++hour) {
        // Headroom at the top so the tallest bar does not touch the frame edge.
        const double unit = hourlyRates_[static_cast<std::size_t>(hour)] / peakRate_;
        const double barHeight = std::max(2.0, fullHeight * unit * 0.92);
        const double x = static_cast<double>(hour) * (barWidth + gap);

        painter.setBrush(hour == currentHour_ ? theme::color(theme::kAccent)
                                              : theme::color(theme::kOutline));
        painter.drawRect(QRectF(x, fullHeight - barHeight, barWidth, barHeight));
    }
}

} // namespace pump::ui
