#pragma once

#include "ui/theme.h"

#include <QFrame>
#include <QLabel>
#include <QWidget>

class QPushButton;

/// Small building blocks shared by the device face and the instrument panels.
///
/// These exist so the design's repeated forms — the tracked uppercase caption, the mono readout,
/// the thin meter — are written once. Every panel needs them, and hand-rolling each occurrence is
/// how a design drifts out of alignment with itself.
namespace pump::ui {

/// Tags a widget with a `role` so the global stylesheet can paint it. Safe to call after the
/// widget is shown; re-polishes the style.
void setRole(QWidget* widget, const char* role);

/// Tags a QPushButton with a `btn` variant.
void setButtonVariant(QPushButton* button, const char* variant);

/// 10 px uppercase, widely tracked — the design's section label.
QLabel* captionLabel(const QString& text, const char* colorToken = theme::kTextLabel);

/// Monospaced readout.
QLabel* monoLabel(const QString& text, int pixelSize, const char* colorToken,
                  int weight = QFont::Normal, double trackingEm = 0.0);

/// Proportional text, for the few places the design uses IBM Plex Sans.
QLabel* sansLabel(const QString& text, int pixelSize, const char* colorToken,
                  int weight = QFont::Normal);

/// A bordered surface with the given role.
QFrame* surface(const char* role);

/// 1 px divider.
QFrame* horizontalRule(const char* colorToken = theme::kBorderSubtle);

/// A small pill. Pass nullptr for `bgToken` to get the outlined form.
QLabel* chip(const QString& text, const char* fgToken, const char* bgToken,
             const char* borderToken);

/// Thin filled bar — reservoir, battery, and the safety-guard gauges.
///
/// A painted widget rather than a styled QProgressBar: the design's bar is 3–4 px with a specific
/// track colour and no chrome, which is more stylesheet fighting than it is worth.
class MeterBar : public QWidget {
    Q_OBJECT

  public:
    explicit MeterBar(QWidget* parent = nullptr);

    /// Clamped to [0, 1]; a non-finite value is treated as empty rather than drawn.
    void setFraction(double fraction);

    void setFillColor(const char* token);

    void setBarHeight(int pixels);

  protected:
    void paintEvent(QPaintEvent* event) override;

  private:
    double fraction_ = 0.0;
    const char* fill_ = theme::kAccent;
    int barHeight_ = 4;
};

} // namespace pump::ui
