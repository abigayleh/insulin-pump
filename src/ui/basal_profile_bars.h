#pragma once

#include "core/delivery/basal_profile.h"

#include <QWidget>

namespace pump::ui {

/// The 24-hour basal profile as one bar per hour, with the segment covering "now" picked out.
///
/// Reads the rate straight from `BasalProfile::rateAt()` rather than keeping its own copy of the
/// schedule, so what is drawn is what the scheduler would actually deliver.
class BasalProfileBars : public QWidget {
    Q_OBJECT

  public:
    explicit BasalProfileBars(QWidget* parent = nullptr);

    void setProfile(const BasalProfile& profile, TimeOfDay now);

  protected:
    void paintEvent(QPaintEvent* event) override;

  private:
    std::vector<double> hourlyRates_; ///< U/h at the start of each hour.
    double peakRate_ = 1.0;
    int currentHour_ = 0;
    bool hasProfile_ = false;
};

} // namespace pump::ui
