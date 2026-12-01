// ppuc-config: the config tool without its window, for scripts and CI.
//
//   ppuc-config info <project>
//   ppuc-config import <game folder | zipped game folder | content folder> <new.ppuc>
//                      [--author NAME] [--game TITLE|UUID]
//   ppuc-config export <project> <folder | file.zip>
//   ppuc-config check <project> [--libppuc-check PATH]
//
// <project> is anything the editor opens: a .ppuc file, a zipped game folder, a game folder.

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "import/ContentImport.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/Game.h"
#include "project/ProjectFile.h"
#include "runtime/RuntimePart.h"
#include "validate/Validation.h"

namespace {

using namespace ppucconfig;

int usage()
{
    std::cerr << "usage:\n"
                 "  ppuc-config info <project>\n"
                 "  ppuc-config import <game folder | zip | content folder> <new.ppuc>\n"
                 "                     [--author NAME] [--game TITLE|UUID]\n"
                 "  ppuc-config export <project> <folder | file.zip>\n"
                 "  ppuc-config check <project> [--libppuc-check PATH]\n";
    return 2;
}

void printAll(const char* label, const std::vector<std::string>& lines)
{
    for (const std::string& line : lines) {
        std::cerr << label << line << '\n';
    }
}

std::optional<model::Game> open(const std::filesystem::path& path)
{
    project::OpenResult opened = project::openProject(path);
    printAll(opened.game ? "note: " : "error: ", opened.messages);
    return std::move(opened.game);
}

// Where libppuc-check is: beside this executable, or in the build tree's tools folder.
std::filesystem::path defaultChecker(const char* argv0)
{
    const std::filesystem::path self = std::filesystem::absolute(argv0).parent_path();
    for (const std::filesystem::path& candidate :
         {self / "libppuc-check", self / "../tools/libppuc-check/libppuc-check",
          self / "libppuc-check.exe"}) {
        std::error_code code;
        if (std::filesystem::exists(candidate, code)) {
            return candidate;
        }
    }
    return {};
}

std::string quoted(const std::string& text)
{
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
        }
        out += c;
    }
    return out + "\"";
}

int info(const std::filesystem::path& path)
{
    const std::optional<model::Game> game = open(path);
    if (!game) {
        return 1;
    }
    std::cout << "title:     " << game->title() << '\n'
              << "project:   " << game->projectId() << '\n'
              << "boards:    " << game->ofKind(model::ComponentKind::Board).size() << '\n'
              << "switches:  " << game->ofKind(model::ComponentKind::Switch).size() << '\n'
              << "outputs:   " << game->ofKind(model::ComponentKind::Output).size() << '\n'
              << "LED strings: " << game->ofKind(model::ComponentKind::LedString).size() << '\n'
              << "rules:     " << game->ofKind(model::ComponentKind::Rule).size() << '\n'
              << "assets:    " << game->assets().size() << '\n';
    for (const validate::Issue& issue : validate::validate(*game)) {
        const model::Component* component = game->find(issue.componentId);
        std::string where;
        if (component && component->kind != model::ComponentKind::Game) {
            where = std::string(model::kindName(component->kind)) + " " +
                    (component->kind == model::ComponentKind::Rule
                         ? runtime::ruleFileName(*component)
                         : model::textField(component->fields, "description")) +
                    ": ";
        }
        std::cerr << (issue.severity == validate::Severity::Error ? "error: " : "warning: ")
                  << where << issue.message << '\n';
    }
    return 0;
}

int importGame(const std::filesystem::path& source, const std::filesystem::path& target,
               const std::string& author, const std::string& contentGame)
{
    if (!project::hasProjectExtension(target)) {
        std::cerr << "error: the project file has to end in " << project::kProjectExtension
                  << '\n';
        return 2;
    }
    std::optional<model::Game> game;
    if (dcd::isContentFolder(source)) {
        // config-tool's default_content_deploy export.
        dcd::ContentImportResult imported = dcd::importContent(source, contentGame);
        printAll(imported.game ? "note: " : "error: ", imported.messages);
        game = std::move(imported.game);
    } else {
        game = open(source);
    }
    if (!game) {
        return 1;
    }
    project::SaveOptions options;
    options.toolVersion = PPUC_CONFIG_VERSION;
    options.author = author;
    const project::SaveResult saved = project::saveProject(*game, target, options);
    printAll("issue: ", saved.issues);
    if (!saved.ok) {
        std::cerr << "error: " << saved.error << '\n';
        return 1;
    }
    std::cout << "wrote " << target.string() << '\n';
    return 0;
}

int exportGame(const std::filesystem::path& source, const std::filesystem::path& target)
{
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    const project::ExportResult exported = project::exportForDistribution(*game, target);
    printAll("issue: ", exported.issues);
    if (!exported.ok) {
        std::cerr << "error: " << exported.error << '\n';
        return 1;
    }
    std::cout << "wrote " << target.string() << '\n';
    return 0;
}

int check(const std::filesystem::path& source, std::filesystem::path checker)
{
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    std::vector<std::string> issues;
    const std::string yaml = io::writeYaml(runtime::ioBoardsDocument(*game, &issues));
    printAll("issue: ", issues);
    if (checker.empty()) {
        std::cerr << "error: no libppuc-check; build it (tools/libppuc-check) or pass "
                     "--libppuc-check\n";
        return 1;
    }
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() / ("ppuc-config-check-" + model::newUuid() +
                                                  ".yaml");
    std::string error;
    if (!io::writeTextFile(file, yaml, &error)) {
        std::cerr << "error: " << error << '\n';
        return 1;
    }
    const int status = std::system((quoted(checker.string()) + " " + quoted(file.string()))
                                       .c_str());
    std::error_code code;
    std::filesystem::remove(file, code);
    return status == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    std::vector<std::string> args(argv + 1, argv + argc);
    std::string author;
    std::string contentGame;
    std::filesystem::path checker = defaultChecker(argv[0]);
    std::vector<std::string> positional;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--author" && i + 1 < args.size()) {
            author = args[++i];
        } else if (args[i] == "--game" && i + 1 < args.size()) {
            contentGame = args[++i];
        } else if (args[i] == "--libppuc-check" && i + 1 < args.size()) {
            checker = args[++i];
        } else {
            positional.push_back(args[i]);
        }
    }
    if (positional.empty()) {
        return usage();
    }
    const std::string& command = positional[0];
    auto path = [&](std::size_t i) { return io::pathFromUtf8(positional[i]); };
    if (command == "info" && positional.size() == 2) {
        return info(path(1));
    }
    if (command == "import" && positional.size() == 3) {
        return importGame(path(1), path(2), author, contentGame);
    }
    if (command == "export" && positional.size() == 3) {
        return exportGame(path(1), path(2));
    }
    if (command == "check" && positional.size() == 2) {
        return check(path(1), checker);
    }
    return usage();
}
