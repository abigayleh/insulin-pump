#pragma once

#include "app/pump_controller.h"

#include <QFrame>

#include <array>
#include <vector>

class QLabel;
class QPushButton;
class QTableWidget;
class QVBoxLayout;

namespace pump::ui {

class TraceChart;
class BasalProfileBars;

/// The active alarm or alert.
///
/// The design draws this card in the nominal-state mockup's sibling variant; it appears here only
/// when something is actually raised. An alarm carries the acknowledgement the state machine
/// requires before delivery can resume, so this is the one instrument panel that is also a control.
class ConditionCard : public QFrame {
    Q_OBJECT

  public:
    explicit ConditionCard(app::PumpController& controller, QWidget* parent = nullptr);

    /// Hides itself when nothing is raised. Returns true if it is showing.
    bool refresh();

  signals:
    void acknowledged();

  private:
    app::PumpController& controller_;
    QLabel* kindLabel_;
    QLabel* titleLabel_;
    QLabel* detailLabel_;
    QPushButton* acknowledgeButton_;
};

/// The mode enum, drawn as the exhaustive set it is.
class StateMachinePanel : public QFrame {
    Q_OBJECT

  public:
    explicit StateMachinePanel(app::PumpController& controller, QWidget* parent = nullptr);

    void refresh();

  private:
    app::PumpController& controller_;
    /// One chip per Mode. Ordered as the enum is declared.
    std::array<QLabel*, 4> chips_{};
    QLabel* summaryLabel_;
};

/// Insulin on board now, and how it decays from here.
class IobPanel : public QFrame {
    Q_OBJECT

  public:
    explicit IobPanel(app::PumpController& controller, QWidget* parent = nullptr);

    void refresh();

  private:
    app::PumpController& controller_;
    QLabel* headingLabel_;
    TraceChart* decayChart_;
    QLabel* summaryLabel_;
};

/// The 24-hour basal profile the scheduler is actually running.
class BasalPanel : public QFrame {
    Q_OBJECT

  public:
    explicit BasalPanel(app::PumpController& controller, QWidget* parent = nullptr);

    void refresh();

  private:
    app::PumpController& controller_;
    QLabel* totalsLabel_;
    BasalProfileBars* bars_;
};

/// The append-only event log.
///
/// Rows are only ever appended, mirroring the log itself — the view never rewrites history either.
class EventLogPanel : public QFrame {
    Q_OBJECT

  public:
    explicit EventLogPanel(app::PumpController& controller, QWidget* parent = nullptr);

    void refresh();

  private:
    app::PumpController& controller_;
    QTableWidget* table_;
    std::size_t renderedRows_ = 0;
};

} // namespace pump::ui
