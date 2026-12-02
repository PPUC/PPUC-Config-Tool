#include "WizardDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include "Translations.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/Schema.h"
#include "wizard/DeviceData.h"
#include "wizard/ExtractionPrompt.h"
#include "wizard/Platform.h"
#include "wizard/PlayfieldDiagram.h"

namespace ppucconfig::app {

namespace {

QString fromUtf8(const std::string& text)
{
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

std::string toUtf8(const QString& text)
{
    const QByteArray bytes = text.toUtf8();
    return std::string(bytes.constData(), static_cast<std::size_t>(bytes.size()));
}

QString bulletList(const std::vector<text::Message>& items)
{
    QString html = QStringLiteral("<ul>");
    for (const text::Message& item : items) {
        html += QStringLiteral("<li>%1</li>").arg(translated(item).toHtmlEscaped());
    }
    return html + QStringLiteral("</ul>");
}

} // namespace

WizardDialog::WizardDialog(QWidget* parent)
    : QDialog(parent)
    , m_pages(new QStackedWidget(this))
{
    setObjectName(QStringLiteral("wizard"));
    setWindowTitle(tr("New Game From the Manual"));
    auto* layout = new QVBoxLayout(this);
    m_pages->addWidget(createInputPage());
    m_pages->addWidget(createPreviewPage());
    layout->addWidget(m_pages);
    resize(1000, 760);
}

QWidget* WizardDialog::createInputPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    QStringList required;
    for (const std::string& name : wizard::requiredPages()) {
        required << fromUtf8(name);
    }
    QStringList optional;
    for (const std::string& name : wizard::optionalPages()) {
        optional << fromUtf8(name);
    }
    auto* how = new QLabel(
        tr("<b>1.</b> Open an AI chat, attach the manual's %1 pages (and, if it has them, the %2 "
           "pages), and paste this prompt. <b>2.</b> Paste the JSON it answers with below. "
           "<b>3.</b> Add the location pages, to see the devices on them later. Check the "
           "numbers the chat read: they decide what is wired where.")
            .arg(required.join(QStringLiteral(", ")), optional.join(QStringLiteral(", "))),
        page);
    how->setWordWrap(true);
    layout->addWidget(how);

    auto* promptRow = new QHBoxLayout;
    promptRow->addWidget(new QLabel(tr("Platform"), page));
    m_platform = new QComboBox(page);
    m_platform->setObjectName(QStringLiteral("wizardPlatform"));
    for (const std::string_view platform : model::platforms()) {
        if (wizard::isKnownPlatform(platform)) {
            m_platform->addItem(QString::fromUtf8(platform.data(), static_cast<qsizetype>(platform.size())));
        }
    }
    m_platform->setCurrentText(QStringLiteral("WPC"));
    promptRow->addWidget(m_platform);
    promptRow->addStretch(1);
    auto* copy = new QPushButton(tr("Copy Prompt"), page);
    promptRow->addWidget(copy);
    layout->addLayout(promptRow);

    m_prompt = new QPlainTextEdit(page);
    m_prompt->setObjectName(QStringLiteral("wizardPrompt"));
    m_prompt->setReadOnly(true);
    m_prompt->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_prompt->setPlainText(prompt());
    layout->addWidget(m_prompt, 2);
    connect(m_platform, &QComboBox::currentTextChanged, this,
            [this](const QString&) { m_prompt->setPlainText(prompt()); });
    connect(copy, &QPushButton::clicked, this,
            [this] { QApplication::clipboard()->setText(prompt()); });

    auto* jsonRow = new QHBoxLayout;
    jsonRow->addWidget(new QLabel(tr("The device data (JSON) the chat answered with:"), page), 1);
    auto* load = new QPushButton(tr("Load File..."), page);
    connect(load, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Device Data"), QString(),
                                                          tr("JSON (*.json);;All files (*)"));
        if (const std::optional<std::string> text = io::readTextFile(io::pathFromUtf8(toUtf8(file)));
            !file.isEmpty() && text) {
            m_json->setPlainText(fromUtf8(*text));
        }
    });
    jsonRow->addWidget(load);
    layout->addLayout(jsonRow);
    m_json = new QPlainTextEdit(page);
    m_json->setObjectName(QStringLiteral("wizardJson"));
    m_json->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_json->setPlaceholderText(QStringLiteral("{ \"game\": { \"title\": ..., \"platform\": ..., \"rom\": ... }, ... }"));
    layout->addWidget(m_json, 3);

    auto* locations = new QFormLayout;
    locations->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    for (const wizard::DiagramKind& kind : wizard::diagramKinds()) {
        auto* row = new QHBoxLayout;
        auto* edit = new QLineEdit(page);
        edit->setPlaceholderText(tr("optional"));
        auto* choose = new QPushButton(tr("Choose..."), page);
        const std::string key = kind.key;
        connect(choose, &QPushButton::clicked, this, [this, edit] {
            const QString file = QFileDialog::getOpenFileName(
                this, tr("Location Page"), QString(),
                tr("Images (*.png *.jpg *.jpeg *.gif *.webp);;All files (*)"));
            if (!file.isEmpty()) {
                edit->setText(file);
            }
        });
        row->addWidget(edit, 1);
        row->addWidget(choose);
        locations->addRow(fromUtf8(kind.page), row);
        m_locationEdits[key] = edit;
    }
    layout->addLayout(locations);

    m_errorLabel = new QLabel(page);
    m_errorLabel->setObjectName(QStringLiteral("wizardErrors"));
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setStyleSheet(QStringLiteral("color: #b02020;"));
    m_errorLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_errorLabel->hide();
    layout->addWidget(m_errorLabel);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, page);
    QPushButton* next = buttons->addButton(tr("Check"), QDialogButtonBox::AcceptRole);
    connect(next, &QPushButton::clicked, this, [this] { preview(); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    return page;
}

QWidget* WizardDialog::createPreviewPage()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    m_heading = new QLabel(page);
    m_heading->setObjectName(QStringLiteral("wizardHeading"));
    layout->addWidget(m_heading);
    m_willCreate = new QLabel(page);
    m_willCreate->setWordWrap(true);
    layout->addWidget(m_willCreate);
    layout->addWidget(new QLabel(tr("<b>Boards</b>"), page));
    m_boards = new QTableWidget(0, 5, page);
    m_boards->setObjectName(QStringLiteral("wizardBoards"));
    m_boards->setHorizontalHeaderLabels(
        {tr("Board"), tr("Description"), tr("Switches"), tr("Outputs"), tr("LED string")});
    m_boards->horizontalHeader()->setStretchLastSection(true);
    m_boards->verticalHeader()->hide();
    m_boards->setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout->addWidget(m_boards, 2);
    layout->addWidget(new QLabel(tr("<b>Flippers</b> (button, end-of-stroke switch and windings "
                                    "on one board)"),
                                 page));
    m_flippers = new QTableWidget(0, 3, page);
    m_flippers->setHorizontalHeaderLabels({tr("Flipper"), tr("Button switch"), tr("Board")});
    m_flippers->horizontalHeader()->setStretchLastSection(true);
    m_flippers->verticalHeader()->hide();
    m_flippers->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_flippers->setMaximumHeight(130);
    layout->addWidget(m_flippers);
    m_notes = new QLabel(page);
    m_notes->setObjectName(QStringLiteral("wizardNotes"));
    m_notes->setWordWrap(true);
    layout->addWidget(m_notes, 1);

    auto* buttons = new QDialogButtonBox(page);
    QPushButton* back = buttons->addButton(tr("Back"), QDialogButtonBox::ResetRole);
    QPushButton* create = buttons->addButton(tr("Create Game"), QDialogButtonBox::AcceptRole);
    buttons->addButton(QDialogButtonBox::Cancel);
    connect(back, &QPushButton::clicked, this, [this] { m_pages->setCurrentIndex(0); });
    connect(create, &QPushButton::clicked, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    return page;
}

QString WizardDialog::prompt() const
{
    return fromUtf8(wizard::extractionPrompt(toUtf8(m_platform->currentText())));
}

void WizardDialog::setJson(const QString& json)
{
    m_json->setPlainText(json);
}

void WizardDialog::setLocationPage(const std::string& kind, const std::filesystem::path& file)
{
    if (const auto edit = m_locationEdits.find(kind); edit != m_locationEdits.end()) {
        edit->second->setText(fromUtf8(io::utf8FromPath(file)));
    }
}

bool WizardDialog::preview()
{
    m_errors.clear();
    m_build.reset();
    const std::string json = toUtf8(m_json->toPlainText());
    const wizard::ParseResult parsed = wizard::parseDeviceData(json);
    m_errors << translated(parsed.errorTexts);
    if (!parsed.data) {
        m_errorLabel->setText(tr("The device data cannot be used yet:") + QLatin1Char('\n') +
                              m_errors.join(QLatin1Char('\n')));
        m_errorLabel->show();
        return false;
    }
    m_errorLabel->hide();
    wizard::BuildOptions options;
    options.sourceJson = json;
    for (const auto& [kind, edit] : m_locationEdits) {
        if (!edit->text().trimmed().isEmpty()) {
            options.locationPages[kind] = io::pathFromUtf8(toUtf8(edit->text().trimmed()));
        }
    }
    m_build = wizard::buildGame(*parsed.data, options);
    showPreview();
    m_pages->setCurrentIndex(1);
    return true;
}

void WizardDialog::showPreview()
{
    const wizard::WizardBuild& build = *m_build;
    m_heading->setText(
        QStringLiteral("<b>%1</b>").arg(translated(build.headingText).toHtmlEscaped()));
    m_willCreate->setText(bulletList(build.willCreateTexts));
    m_boards->setRowCount(static_cast<int>(build.boards.size()));
    for (int row = 0; row < static_cast<int>(build.boards.size()); ++row) {
        const wizard::BoardSummary& board = build.boards[static_cast<std::size_t>(row)];
        const QStringList cells = {QString::number(board.number), fromUtf8(board.description),
                                   QString::number(board.switches), QString::number(board.outputs),
                                   fromUtf8(board.ledString)};
        for (int column = 0; column < cells.size(); ++column) {
            m_boards->setItem(row, column, new QTableWidgetItem(cells[column]));
        }
    }
    m_boards->resizeColumnsToContents();
    m_flippers->setRowCount(static_cast<int>(build.flippers.size()));
    for (int row = 0; row < static_cast<int>(build.flippers.size()); ++row) {
        const wizard::FlipperSummary& flipper = build.flippers[static_cast<std::size_t>(row)];
        QStringList boards;
        for (const int board : flipper.boards) {
            boards << QString::number(board);
        }
        auto* boardItem = new QTableWidgetItem(boards.join(QStringLiteral(", ")));
        if (flipper.boards.size() != 1) {
            boardItem->setForeground(QColor(0xb0, 0x20, 0x20));
        }
        m_flippers->setItem(row, 0, new QTableWidgetItem(fromUtf8(flipper.name)));
        m_flippers->setItem(row, 1, new QTableWidgetItem(QString::number(flipper.buttonSwitch)));
        m_flippers->setItem(row, 2, boardItem);
    }
    m_notes->setText(
        build.noteTexts.empty()
            ? QString()
            : QStringLiteral("<b>%1</b>%2").arg(tr("Worth knowing"), bulletList(build.noteTexts)));
}

std::optional<model::Game> WizardDialog::takeGame()
{
    if (!m_build) {
        return std::nullopt;
    }
    std::optional<model::Game> game = std::move(m_build->game);
    m_build.reset();
    return game;
}

} // namespace ppucconfig::app
