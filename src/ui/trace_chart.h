#pragma once

#include "ui/theme.h"

#include <QWidget>

#include <vector>

namespace pump::ui {

/// Paints a uniformly-sampled series as a polyline, with an optional shaded band and gridlines.
///
/// The glucose trace and the IOB decay curve are the same picture with different numbers, so they
/// are the same widget. Samples are evenly spaced because both sources are — the CGM every five
/// simulated minutes, the decay curve by construction — which keeps the interface to a vector of
/// values and a range.
class TraceChart : public QWidget {
    Q_OBJECT

  public:
    explicit TraceChart(QWidget* parent = nullptr);

    /// Values in display order, oldest first. Fewer than two points paints an empty frame rather
    /// than a misleading flat line.
    void setSeries(std::vector<double> values);

    /// Vertical extent. Values outside it are clamped to the edge, never drawn off-frame.
    void setValueRange(double low, double high);

    /// Shaded horizontal band, e.g. a glucose target range. Pass `low >= high` to remove it.
    void setBand(double low, double high, const char* colorToken, double opacity = 0.08);

    /// Horizontal rules at these values.
    void setGridLines(std::vector<double> values);

    void setLineColor(const char* token);

    void setLineWidth(double pixels);

    /// Dot on the most recent sample, as the design draws on the live trace.
    void setEndCap(bool enabled, const char* token);

  protected:
    void paintEvent(QPaintEvent* event) override;

  private:
    double mapY(double value, double top, double height) const;

    std::vector<double> values_;
    std::vector<double> gridLines_;
    double low_ = 0.0;
    double high_ = 1.0;

    double bandLow_ = 0.0;
    double bandHigh_ = 0.0;
    const char* bandColor_ = theme::kGood;
    double bandOpacity_ = 0.08;

    const char* lineColor_ = theme::kAccent;
    double lineWidth_ = 2.0;

    bool endCap_ = false;
    const char* endCapColor_ = theme::kGood;
};

} // namespace pump::ui
