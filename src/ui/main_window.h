#pragma once

#include "app/pump_controller.h"

#include <QMainWindow>

class QLabel;
class QProgressBar;
class QPushButton;
class QTableWidget;
class QTimer;
class QDoubleSpinBox;
class QCheckBox;

namespace pump::ui {

/// The pump's home screen.
///
/// SAFETY: this class contains no therapy logic. It renders `PumpStatus` snapshots and forwards
/// user intents to `PumpController`; it never computes a dose, never touches the motor, and never
/// decides whether something is permitted. Any arithmetic here would be a second implementation
/// of a calculation that already exists in `core`.
class MainWindow : public QMainWindow {
    Q_OBJECT

  public:
    explicit MainWindow(app::PumpController& controller, QWidget* parent = nullptr);

  private slots:
    void onTick();
    void openBolusWizard();
    void toggleSuspend();
    void toggleMode();
    void acknowledgeAlarms();

  private:
    QWidget* buildStatusPanel();
    QWidget* buildSimulationPanel();
    void refresh();
    void refreshEventLog();

    app::PumpController& controller_;
    QTimer* timer_;
    std::size_t loggedRows_ = 0;

    QLabel* disclaimerLabel_;
    QLabel* clockLabel_;
    QLabel* modeLabel_;
    QLabel* glucoseLabel_;
    QLabel* iobLabel_;
    QLabel* basalLabel_;
    QLabel* reservoirLabel_;
    QLabel* batteryLabel_;
    QLabel* extendedLabel_;
    QProgressBar* reservoirBar_;
    QProgressBar* batteryBar_;

    QWidget* alarmBanner_;
    QLabel* alarmLabel_;
    QPushButton* acknowledgeButton_;

    QPushButton* bolusButton_;
    QPushButton* suspendButton_;
    QPushButton* modeButton_;

    QTableWidget* eventTable_;

    QDoubleSpinBox* efficiencyInput_;
    QCheckBox* cgmSignalInput_;
    QDoubleSpinBox* batteryInput_;
};

} // namespace pump::ui
