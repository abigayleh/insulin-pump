#pragma once

#include "app/pump_controller.h"

#include <QDialog>

class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QCheckBox;
class QSpinBox;

namespace pump::ui {

/// Bolus entry, showing every term of the calculation as it is entered.
///
/// The dialog computes nothing itself: it asks `PumpController::previewBolus()` and renders the
/// breakdown it gets back. What the user sees is therefore by construction the same arithmetic
/// the pump would perform, not a second implementation of it that could drift.
class BolusWizardDialog : public QDialog {
    Q_OBJECT

  public:
    explicit BolusWizardDialog(app::PumpController& controller, QWidget* parent = nullptr);

  private slots:
    void recalculate();
    void deliver();

  private:
    app::PumpController& controller_;

    QDoubleSpinBox* carbsInput_;
    QDoubleSpinBox* glucoseInput_;
    QCheckBox* extendedEnabled_;
    QSpinBox* extendedDuration_;
    QSpinBox* immediatePercent_;

    QLabel* carbPortionLabel_;
    QLabel* correctionPortionLabel_;
    QLabel* iobLabel_;
    QLabel* recommendedLabel_;
    QLabel* messageLabel_;
    QPushButton* deliverButton_;
};

} // namespace pump::ui
