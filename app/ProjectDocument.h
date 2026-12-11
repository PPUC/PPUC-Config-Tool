#pragma once

#include <QString>
#include <string>

class QWidget;

namespace ppucconfig::model {
class Game;
}

namespace ppucconfig::app {

// Opens a document of the project (a path among its assets): Markdown, the handbooks
// (runtime/Handbooks.h), in a window of the tool beside the editor, with a button for the
// system's viewer; anything else in the system's viewer straight away. The viewer gets a copy,
// since the file may be inside the project's zip. `title` names the window (the file's name
// when empty). False when the project has no such file.
bool openProjectDocument(QWidget* parent, const model::Game& game, const std::string& path,
                         const QString& title = {});

// Writes a Markdown document of the project (a path among its assets) as an A4 PDF to `file`,
// its pictures from the project as in the window. False when the project has no such file or
// the PDF could not be written.
bool exportProjectDocumentPdf(const model::Game& game, const std::string& path, const QString& file);

} // namespace ppucconfig::app
