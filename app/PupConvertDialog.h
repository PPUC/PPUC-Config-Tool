#pragma once

#include <QDialog>
#include <QString>

#include <atomic>
#include <memory>

#include "runtime/PupConvert.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QThread;

namespace ppucconfig::app {

// File -> Convert PUP Pack for a Machine: any PUP pack, a downloaded one for a ROM machine as
// well as a PPUC game's, converted for the screens of one machine on a Raspberry Pi 4 or 5
// (runtime/PupConvert.h). The user says which of PUP's windows the machine shows and at what
// size; the dialog shows what that means for the pack before anything is converted, and
// converts on a thread of its own with ffmpeg (Settings -> Run -> ffmpeg).
class PupConvertDialog final : public QDialog {
    Q_OBJECT

public:
    explicit PupConvertDialog(QWidget* parent = nullptr);
    ~PupConvertDialog() override;

    void setSource(const QString& folder);
    void setTarget(const QString& folder);
    void setPupLayout(const runtime::PupLayout& layout);
    [[nodiscard]] runtime::PupLayout pupLayout() const;

    // For the tests: the plan as the dialog shows it, and whether a conversion runs.
    [[nodiscard]] QString planText() const;
    [[nodiscard]] bool converting() const { return m_thread != nullptr; }

protected:
    void reject() override;

private:
    struct WindowRow {
        QCheckBox* shown = nullptr;
        QComboBox* preset = nullptr;
        QSpinBox* width = nullptr;
        QSpinBox* height = nullptr;
    };

    void updatePlan();
    void convert();
    void conversionFinished();
    void setBusy(bool busy);
    [[nodiscard]] WindowRow& row(runtime::PupWindow window);

    QLineEdit* m_source = nullptr;
    QLineEdit* m_target = nullptr;
    WindowRow m_rows[3];
    QLabel* m_plan = nullptr;
    QProgressBar* m_progress = nullptr;
    QPlainTextEdit* m_log = nullptr;
    QPushButton* m_convert = nullptr;
    QPushButton* m_close = nullptr;

    QThread* m_thread = nullptr;
    std::atomic<bool> m_cancel{false};
    std::shared_ptr<runtime::PupConvertReport> m_report;
};

} // namespace ppucconfig::app
