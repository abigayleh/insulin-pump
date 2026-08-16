#include "ui/bolus_wizard_dialog.h"

#include "ui/theme.h"
#include "ui/ui_primitives.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace pump::ui {

namespace {

QString units(Units value) {
    return QString::number(value.count(), 'f', 2) + QStringLiteral(" U");
}

QLabel* valueLabel(int pixelSize = 12, const char* token = theme::kText) {
    QLabel* label = monoLabel(QStringLiteral("—"), pixelSize, token);
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return label;
}

/// One line of the calculation: term on the left, value on the right.
QHBoxLayout* termRow(const QString& caption, QLabel* value) {
    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 0, 0, 0);
    auto* label = monoLabel(caption, 11, theme::kTextLabel);
    row->addWidget(label);
    row->addStretch();
    row->addWidget(value);
    return row;
}

} // namespace

BolusWizardDialog::BolusWizardDialog(app::PumpController& controller, QWidget* parent)
    : QDialog(parent), controller_(controller) {
    setWindowTitle(QStringLiteral("Bolus — simulation only"));
    setModal(true);
    setMinimumWidth(460);

    const app::PumpStatus status = controller_.status();

    carbsInput_ = new QDoubleSpinBox;
    carbsInput_->setRange(0.0, 300.0);
    carbsInput_->setDecimals(0);
    carbsInput_->setSuffix(QStringLiteral(" g"));
    carbsInput_->setFont(theme::mono(13));

    glucoseInput_ = new QDoubleSpinBox;
    glucoseInput_->setRange(20.0, 600.0);
    glucoseInput_->setDecimals(0);
    glucoseInput_->setSuffix(QStringLiteral(" mg/dL"));
    glucoseInput_->setFont(theme::mono(13));
    glucoseInput_->setValue(status.glucoseValid ? status.glucose.count() : 120.0);

    extendedEnabled_ = new QCheckBox(QStringLiteral("Extend part of this bolus over time"));
    extendedEnabled_->setFont(theme::sans(12));

    immediatePercent_ = new QSpinBox;
    immediatePercent_->setRange(0, 100);
    immediatePercent_->setValue(50);
    immediatePercent_->setSuffix(QStringLiteral(" %"));
    immediatePercent_->setEnabled(false);
    immediatePercent_->setFont(theme::mono(12));

    extendedDuration_ = new QSpinBox;
    extendedDuration_->setRange(15, 480);
    extendedDuration_->setSingleStep(15);
    extendedDuration_->setValue(120);
    extendedDuration_->setSuffix(QStringLiteral(" min"));
    extendedDuration_->setEnabled(false);
    extendedDuration_->setFont(theme::mono(12));

    carbPortionLabel_ = valueLabel();
    correctionPortionLabel_ = valueLabel();
    iobLabel_ = valueLabel(12, theme::kAlert);
    recommendedLabel_ = valueLabel(28, theme::kAccent);

    messageLabel_ = monoLabel(QString(), 11, theme::kAlert);
    messageLabel_->setWordWrap(true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(14);

    layout->addWidget(captionLabel(QStringLiteral("Bolus calculator")));

    auto* inputs = new QFormLayout;
    inputs->setSpacing(8);
    auto* carbsCaption = monoLabel(QStringLiteral("Carbohydrate"), 12, theme::kTextSecondary);
    auto* glucoseCaption = monoLabel(QStringLiteral("Glucose"), 12, theme::kTextSecondary);
    inputs->addRow(carbsCaption, carbsInput_);
    inputs->addRow(glucoseCaption, glucoseInput_);
    layout->addLayout(inputs);

    layout->addWidget(horizontalRule());

    // The dialog renders the breakdown the controller returns; it recomputes nothing, so what the
    // user reads is by construction the arithmetic the pump performed.
    const TherapySettings& therapy = controller_.therapy();
    auto* breakdown = new QVBoxLayout;
    breakdown->setSpacing(7);
    breakdown->addLayout(
        termRow(QStringLiteral("carbs ÷ ICR %1 g/U").arg(therapy.icr.count(), 0, 'f', 1),
                carbPortionLabel_));
    breakdown->addLayout(termRow(QStringLiteral("(BG − %1) ÷ CF %2")
                                     .arg(therapy.targetBg.count(), 0, 'f', 0)
                                     .arg(therapy.correctionFactor.count(), 0, 'f', 0),
                                 correctionPortionLabel_));
    breakdown->addLayout(termRow(QStringLiteral("less insulin on board"), iobLabel_));
    layout->addLayout(breakdown);

    layout->addWidget(horizontalRule());

    auto* recommendedRow = new QHBoxLayout;
    recommendedRow->addWidget(captionLabel(QStringLiteral("Recommended")));
    recommendedRow->addStretch();
    recommendedRow->addWidget(recommendedLabel_);
    layout->addLayout(recommendedRow);

    layout->addWidget(extendedEnabled_);
    auto* extendedRows = new QFormLayout;
    extendedRows->setSpacing(8);
    extendedRows->addRow(monoLabel(QStringLiteral("Deliver now"), 12, theme::kTextSecondary),
                         immediatePercent_);
    extendedRows->addRow(
        monoLabel(QStringLiteral("Spread the rest over"), 12, theme::kTextSecondary),
        extendedDuration_);
    layout->addLayout(extendedRows);

    layout->addWidget(messageLabel_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
    deliverButton_ = buttons->addButton(QStringLiteral("DELIVER"), QDialogButtonBox::AcceptRole);
    deliverButton_->setFont(theme::mono(11, QFont::DemiBold, 0.1));
    setButtonVariant(deliverButton_, theme::kBtnPrimary);
    if (QPushButton* cancel = buttons->button(QDialogButtonBox::Cancel)) {
        cancel->setFont(theme::mono(11, QFont::Normal, 0.1));
        setButtonVariant(cancel, theme::kBtnGhost);
    }
    layout->addWidget(buttons);

    connect(carbsInput_, &QDoubleSpinBox::valueChanged, this, &BolusWizardDialog::recalculate);
    connect(glucoseInput_, &QDoubleSpinBox::valueChanged, this, &BolusWizardDialog::recalculate);
    connect(extendedEnabled_, &QCheckBox::toggled, this, [this](bool on) {
        immediatePercent_->setEnabled(on);
        extendedDuration_->setEnabled(on);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(deliverButton_, &QPushButton::clicked, this, &BolusWizardDialog::deliver);

    recalculate();
}

void BolusWizardDialog::recalculate() {
    const auto preview =
        controller_.previewBolus(Grams{carbsInput_->value()}, MgPerDl{glucoseInput_->value()});

    if (!preview.isOk()) {
        carbPortionLabel_->setText(QStringLiteral("—"));
        correctionPortionLabel_->setText(QStringLiteral("—"));
        iobLabel_->setText(QStringLiteral("—"));
        recommendedLabel_->setText(QStringLiteral("—"));
        messageLabel_->setText(QString::fromUtf8(preview.error().message()));
        deliverButton_->setEnabled(false);
        return;
    }

    const BolusBreakdown& b = preview.value();
    carbPortionLabel_->setText(units(b.carbPortion));
    correctionPortionLabel_->setText(units(b.correctionPortion));
    iobLabel_->setText(QStringLiteral("− ") + units(b.iobSubtracted));
    recommendedLabel_->setText(units(b.recommended));

    if (b.clampedAtZero) {
        messageLabel_->setText(
            QStringLiteral("Insulin on board already exceeds the calculated requirement, so the "
                           "recommendation is held at zero."));
    } else {
        messageLabel_->clear();
    }

    deliverButton_->setEnabled(b.recommended > Units::zero());
}

void BolusWizardDialog::deliver() {
    const auto preview =
        controller_.previewBolus(Grams{carbsInput_->value()}, MgPerDl{glucoseInput_->value()});
    if (!preview.isOk()) {
        messageLabel_->setText(QString::fromUtf8(preview.error().message()));
        return;
    }

    const Units recommended = preview.value().recommended;

    if (extendedEnabled_->isChecked()) {
        ExtendedBolusPlan plan;
        plan.total = recommended;
        plan.immediateFraction = static_cast<double>(immediatePercent_->value()) / 100.0;
        plan.duration = Minutes{extendedDuration_->value()};

        const auto started = controller_.startExtendedBolus(plan);
        if (!started.isOk()) {
            // The safety monitor refused it — show exactly why, and stay open.
            messageLabel_->setText(QStringLiteral("Not delivered: ") +
                                   QString::fromUtf8(started.error().message()));
            return;
        }
        accept();
        return;
    }

    const auto delivered = controller_.deliverBolus(recommended);
    if (!delivered.isOk()) {
        messageLabel_->setText(QStringLiteral("Not delivered: ") +
                               QString::fromUtf8(delivered.error().message()));
        return;
    }
    accept();
}

} // namespace pump::ui
