#pragma once

#include <QDialog>
#include <QImage>
#include <QString>

#include <atomic>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "runtime/PupConvert.h"
#include "runtime/PupPackSource.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTabWidget;
class QThread;
class QTreeWidget;
class QTreeWidgetItem;

namespace ppucconfig::app {

class PupLayoutPreview;

// Tools -> Convert PUP Pack for a Machine, with or without a project open: any PUP pack, a
// downloaded one for a ROM machine (a PPUC/DMD machine that colorizes with Serum and shows the
// pack on a monitor) as well as a PPUC game's, converted for the screens of one
// machine on a Raspberry Pi (runtime/PupConvert.h). The pack is a folder or the zip as it is downloaded: the dialog finds
// the pack with the media in it, offers the layout options its batch files apply (read, never
// run; runtime/PupPackSource.h) with a picture of each, and asks for the name ppuc-dmd finds the
// pack by and for the Pi, which decides the codec.
// The user says which of PUP's windows the machine shows and at what size, and whether
// the main videos fill their window without the frame the pack draws; the dialog shows what
// that means before anything is converted, converts on a thread of its own with ffmpeg
// (Settings -> Run -> ffmpeg), and ends with the lines ppuc-dmd.ini needs.
class PupConvertDialog final : public QDialog {
    Q_OBJECT

public:
    explicit PupConvertDialog(QWidget* parent = nullptr);
    ~PupConvertDialog() override;

    // A pack's folder, a folder a pack was unpacked into, or a downloaded zip.
    void setSource(const QString& folderOrZip);
    void setTarget(const QString& folder);
    void setPupLayout(const runtime::PupLayout& layout);
    // The windows, with the main screens chosen when full screen is on.
    [[nodiscard]] runtime::PupLayout pupLayout() const;

    // For the tests: what the dialog found in the source, the plan as it shows it, the layout
    // options, the choices, and whether a conversion runs.
    [[nodiscard]] QString sourceText() const;
    [[nodiscard]] QString planText() const;
    [[nodiscard]] QStringList optionNames() const;
    void setOption(int index);
    void setFullscreen(bool on, runtime::PupFit fit = runtime::PupFit::Fill);
    [[nodiscard]] QString packName() const;
    // The lines of ppuc-dmd.ini for the converted pack.
    [[nodiscard]] QString dmdIniText() const;
    void setSound(bool on);
    // The overlays offered for a window, and the one chosen: a picture of the pack by its path in
    // it, empty for none, nothing for the pack's own choice.
    [[nodiscard]] QStringList overlayNames(runtime::PupWindow window) const;
    void setOverlay(runtime::PupWindow window, const std::optional<std::string>& file);
    // A picture of the user's own, offered for every window and chosen for this one; false with
    // the reason in the plan's place when it is no PNG.
    bool addOwnOverlay(runtime::PupWindow window, const QString& file);
    // The videos as the list shows them: file, original, result, screens and state, by " | ".
    [[nodiscard]] QStringList videoRows() const;
    // A step of the conversion, shown in the list.
    void showProgress(const runtime::PupConvertProgress& progress);
    [[nodiscard]] bool converting() const { return m_thread != nullptr; }

protected:
    void reject() override;

private:
    struct WindowRow {
        QCheckBox* shown = nullptr;
        QComboBox* preset = nullptr;
        QSpinBox* width = nullptr;
        QSpinBox* height = nullptr;
        QComboBox* overlay = nullptr;
        // The entry before "Own picture..." was chosen, to go back to.
        int overlayBefore = 0;
    };

    // A picture of the user's own, held in memory: its file may be the converted pack's.
    struct OwnOverlay {
        std::string name;
        std::shared_ptr<const std::string> bytes;
        // Relative to the pack's folder, as the converted pack has it.
        std::string file;
    };

    void readSource();
    void fillOverlays();
    void restoreOverlays();
    std::string keepOwnOverlay(const std::string& name, const std::string& bytes);
    void chooseOwnOverlay(runtime::PupWindow window);
    [[nodiscard]] QImage overlayImage(const std::vector<model::Asset>& assets,
                                      const std::string& file);
    void updatePlan();
    void fillVideos(const runtime::PupConversionPlan& plan, runtime::PupCodec codec);
    void resetVideos();
    void convert();
    void conversionFinished();
    void setBusy(bool busy);
    void showReadme();
    [[nodiscard]] WindowRow& row(runtime::PupWindow window);
    [[nodiscard]] const runtime::PupPackOption* option() const;
    [[nodiscard]] std::vector<model::Asset> packAssets() const;
    [[nodiscard]] std::vector<model::Asset> sourceAssets() const;
    [[nodiscard]] runtime::PupLayout windowsLayout() const;

    QLineEdit* m_source = nullptr;
    QLabel* m_found = nullptr;
    QPushButton* m_readme = nullptr;
    QComboBox* m_option = nullptr;
    QLabel* m_optionLabel = nullptr;
    QLineEdit* m_name = nullptr;
    QLineEdit* m_target = nullptr;
    QComboBox* m_codec = nullptr;
    WindowRow m_rows[3];
    QCheckBox* m_fullscreen = nullptr;
    QComboBox* m_fit = nullptr;
    QComboBox* m_triggers = nullptr;
    QCheckBox* m_sound = nullptr;
    PupLayoutPreview* m_preview = nullptr;
    QLabel* m_plan = nullptr;
    QTabWidget* m_tabs = nullptr;
    QTreeWidget* m_videos = nullptr;
    std::map<std::string, QTreeWidgetItem*> m_videoRows;
    // What the list was made for: the same plan keeps its check marks.
    QString m_videosFor;
    QProgressBar* m_progress = nullptr;
    QPlainTextEdit* m_log = nullptr;
    QPushButton* m_convert = nullptr;
    QPushButton* m_close = nullptr;

    std::shared_ptr<runtime::PupPackSource> m_pack;
    QString m_readSource;
    QString m_nameShown;
    std::vector<OwnOverlay> m_ownOverlays;
    // The overlays' pictures at the preview's size, by their file.
    std::map<std::string, QImage> m_overlayImages;

    QThread* m_thread = nullptr;
    std::atomic<bool> m_cancel{false};
    std::shared_ptr<runtime::PupConvertReport> m_report;
};

} // namespace ppucconfig::app
