// ppuc-config: the config tool without its window, for scripts and CI.
//
//   ppuc-config info <project>
//   ppuc-config import <game folder | zipped game folder | content folder | .tar.gz | project>
//                      <new.ppuc | project folder>
//                      [--author NAME] [--game TITLE|UUID]
//   ppuc-config export <project> <folder | file.zip> [--variant TITLE|ID]
//   ppuc-config stick <project> <games folder> [--ffmpeg PATH]
//   ppuc-config vpx <project> <table.vpx> [--variant TITLE|ID]
//   ppuc-config table <project> [<package.zip | table folder>] [--variant TITLE|ID]
//                     [--without-packs]
//   ppuc-config check <project> [--libppuc-check PATH]
//   ppuc-config wiring <project> [wiring.md]
//   ppuc-config wiring-diagram <project> <wiring.svg> [--variant TITLE|ID]
//   ppuc-config save <project file | project folder> [--author NAME]
//   ppuc-config add-variant <project file | project folder> <game> [--title TITLE]
//                           [--author NAME]
//   ppuc-config wizard <devices.json> <new.ppuc | project folder> [--title TITLE]
//                      [--author NAME]
//   ppuc-config new-variant <project file | project folder> --title TITLE [--rom NAME]
//                           [--author NAME]
//   ppuc-config add-rule <project file | project folder> --title TITLE [--variant TITLE|ID]
//                        [--role game|effect] [--weight N] [--author NAME]
//   ppuc-config agents <project folder> [<repository>] [--update]
//   ppuc-config blockly <project file | project folder> [--write]
//   ppuc-config addon <project file | project folder> [<add-on folder | zip>]
//                     [--variant TITLE|ID] [--kit <ppuc's lua/kit>] [--remove NAME]
//                     [--author NAME]
//   ppuc-config pup-convert <PUP pack folder | downloaded zip> <converted folder>
//                           [--option N|NAME] [--backglass WxH|off] [--scoreview WxH|off]
//                           [--topper WxH|off] [--codec hevc|h264] [--fullscreen [fill|fit]]
//                           [--ffmpeg PATH] [--dry-run]
//
// <project> is anything the editor opens: a .ppuc file, a project folder, a zipped game folder, a
// game folder, or config-tool's game folder archive (.tar.gz).

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "edit/History.h"
#include "edit/VariantImport.h"
#include "import/Archive.h"
#include "import/ContentImport.h"
#include "io/TarGz.h"
#include "io/Utf8Path.h"
#include "io/Yaml.h"
#include "model/Game.h"
#include "model/Schema.h"
#include "project/AgentFiles.h"
#include "project/KitAddons.h"
#include "project/ProjectFile.h"
#include "project/TableFolder.h"
#include "project/VariantExport.h"
#include "runtime/PupConvert.h"
#include "runtime/PupOverlay.h"
#include "runtime/PupPackSource.h"
#include "runtime/RuntimePart.h"
#include "runtime/Variants.h"
#include "runtime/Wiring.h"
#include "runtime/WiringDiagram.h"
#include "validate/Validation.h"
#include "vpx/PluginInstall.h"
#include "wizard/DeviceData.h"
#include "wizard/GameBuilder.h"

#ifdef PPUC_CONFIG_BLOCKLY
#include "BlocklyRules.h"
#endif

namespace {

using namespace ppucconfig;

int usage()
{
    std::cerr << "usage:\n"
                 "  ppuc-config info <project>\n"
                 "  ppuc-config import <game folder | zip | content folder | tar.gz | project>\n"
                 "                     <new.ppuc | project folder>\n"
                 "                     [--author NAME] [--game TITLE|UUID]\n"
                 "  ppuc-config export <project> <folder | file.zip> [--variant TITLE|ID]\n"
                 "  ppuc-config stick <project> <games folder> [--ffmpeg PATH]\n"
                 "    (PUP packs converted for the PUP windows of the machine's monitors)\n"
                 "  ppuc-config vpx <project> <table.vpx> [--variant TITLE|ID]\n"
                 "  ppuc-config table <project> [<package.zip | table folder>] "
                 "[--variant TITLE|ID]\n"
                 "    [--without-packs] (a small package, without the PUP and AltSound packs)\n"
                 "  ppuc-config check <project> [--libppuc-check PATH]\n"
                 "  ppuc-config wiring <project> [wiring.md]\n"
                 "  ppuc-config wiring-diagram <project> <wiring.svg> [--variant TITLE|ID]\n"
                 "  ppuc-config save <project file | project folder> [--author NAME]\n"
                 "  ppuc-config add-variant <project file | project folder> <game> "
                 "[--title TITLE]\n"
                 "                          [--author NAME]\n"
                 "  ppuc-config wizard <devices.json> <new.ppuc | project folder> "
                 "[--title TITLE]\n"
                 "                     [--author NAME]\n"
                 "  ppuc-config new-variant <project file | project folder> --title TITLE "
                 "[--rom NAME]\n"
                 "                          [--author NAME]\n"
                 "  ppuc-config add-rule <project file | project folder> --title TITLE\n"
                 "                       [--variant TITLE|ID] [--role game|effect] [--weight N]\n"
                 "                       [--author NAME]\n"
                 "  ppuc-config agents <project folder> [<repository>] [--update]\n"
                 "  ppuc-config blockly <project file | project folder> [--write]\n"
                 "  ppuc-config addon <project file | project folder> [<add-on folder | zip>]\n"
                 "                    [--variant TITLE|ID] [--kit <ppuc's lua/kit>] "
                 "[--remove NAME]\n"
                 "  ppuc-config vpx-plugin <plugin.zip | plugin folder> [<VPX settings folder>]\n"
                 "  ppuc-config pup-convert <PUP pack folder | downloaded zip> <converted folder>\n"
                 "                          [--option N|NAME] [--backglass WxH|off]\n"
                 "                          [--scoreview WxH|off] [--topper WxH|off]\n"
                 "                          [--codec hevc|h264] [--fullscreen [fill|fit]]\n"
                 "                          [--overlay FILE|none] [--scoreview-overlay FILE|none]\n"
                 "                          [--topper-overlay FILE|none]\n"
                 "                          [--ffmpeg PATH] [--dry-run]\n"
                 "    (--codec: hevc for a Raspberry Pi 4 or 5, the default; h264 for a Pi 3 or\n"
                 "    Zero 2 W, at most 1920x1080)\n"
                 "    (--fullscreen: the main videos on the whole window, without the pack's\n"
                 "    frame; fill cuts their edges (the default), fit adds black bars)\n"
                 "    (--overlay: the picture over the backglass, one of the pack's, which a run\n"
                 "    lists, or a PNG of your own with holes for the videos)\n"
                 "    (default: --backglass 1920x1080, the score view and topper off; a pack\n"
                 "    with layout options needs --option, which a run without lists)\n"
                 "--author defaults to the login name ($USER, %USERNAME%).\n";
    return 2;
}

// A file when its turn comes, and a converted video's source beside it once it is done.
void printPupProgress(const runtime::PupConvertProgress& progress, const char* indent)
{
    if (progress.file.empty()) {
        return;
    }
    if (progress.state == runtime::PupFileState::Running) {
        std::cout << indent << '[' << progress.done + 1 << '/' << progress.total << "] "
                  << progress.file << '\n'
                  << std::flush;
    } else if (progress.state == runtime::PupFileState::Converted && progress.source) {
        std::cout << indent << "  converted from " << runtime::describePupVideo(*progress.source)
                  << ", " << progress.sourceBytes / 1024 << " KB, to "
                  << progress.resultBytes / 1024 << " KB\n";
    }
}

void printAll(const char* label, const std::vector<std::string>& lines)
{
    for (const std::string& line : lines) {
        std::cerr << label << line << '\n';
    }
}

// The folders config-tool's archives were unpacked into, removed when the command is done.
class UnpackFolders {
public:
    ~UnpackFolders()
    {
        for (const std::filesystem::path& folder : m_folders) {
            std::error_code code;
            std::filesystem::remove_all(folder, code);
        }
    }
    std::filesystem::path add()
    {
        m_folders.push_back(archive::newUnpackFolder());
        return m_folders.back();
    }

private:
    std::vector<std::filesystem::path> m_folders;
};

UnpackFolders unpackFolders;

std::optional<model::Game> importContentFolder(const std::filesystem::path& folder,
                                               const std::string& contentGame)
{
    // config-tool's default_content_deploy export.
    dcd::ContentImportResult imported = dcd::importContent(folder, contentGame);
    printAll(imported.game ? "note: " : "error: ", imported.messages);
    return std::move(imported.game);
}

std::optional<model::Game> open(const std::filesystem::path& path,
                                const std::string& contentGame = {})
{
    if (io::isTarGz(path)) {
        const archive::Unpacked unpacked = archive::unpack(path, unpackFolders.add());
        printAll(unpacked.holds == archive::Holds::Nothing ? "error: " : "note: ",
                 unpacked.messages);
        if (unpacked.holds == archive::Holds::Content) {
            return importContentFolder(unpacked.folder, contentGame);
        }
        if (unpacked.holds == archive::Holds::Nothing) {
            return std::nullopt;
        }
        return open(unpacked.folder);
    }
    if (dcd::isContentFolder(path)) {
        return importContentFolder(path, contentGame);
    }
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
    for (const model::Component* variant : runtime::variants(*game)) {
        std::cout << "variant:   " << model::textField(variant->fields, "title") << " ("
                  << variant->id << (game->isActive(*variant) ? "" : ", disabled") << ")\n";
    }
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
    std::optional<model::Game> game = open(source, contentGame);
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

int saveTo(model::Game& game, const std::filesystem::path& target, const std::string& author)
{
    project::SaveOptions options;
    options.toolVersion = PPUC_CONFIG_VERSION;
    options.author = author;
    const project::SaveResult saved = project::saveProject(game, target, options);
    printAll("issue: ", saved.issues);
    if (!saved.ok) {
        std::cerr << "error: " << saved.error << '\n';
        return 1;
    }
    std::cout << "wrote " << io::utf8FromPath(target) << '\n';
    return 0;
}

// Only a project is saved in place: a game folder or a download would become one.
bool isProject(const std::filesystem::path& path)
{
    std::error_code code;
    return project::hasProjectExtension(path) ||
           std::filesystem::exists(path / "project" / "manifest.json", code);
}

// File -> Save: what the window writes when a project is opened and saved, for files put into
// a table folder or project/media/ by hand, or an edit made outside the tool.
int saveProject(const std::filesystem::path& source, const std::string& author)
{
    if (!isProject(source)) {
        std::cerr << "error: " << io::utf8FromPath(source)
                  << " is no project file or project folder; ppuc-config import makes one\n";
        return 1;
    }
    std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    return saveTo(*game, source, author);
}

// File -> Add Variant From...: another game of the machine as a further variant.
int addVariant(const std::filesystem::path& source, const std::filesystem::path& other,
               const std::string& title, const std::string& author)
{
    if (!isProject(source)) {
        std::cerr << "error: " << io::utf8FromPath(source)
                  << " is no project file or project folder\n";
        return 1;
    }
    std::optional<model::Game> game = open(source);
    std::optional<model::Game> imported = game ? open(other) : std::nullopt;
    if (!game || !imported) {
        return 1;
    }
    edit::VariantImport added = edit::importAsVariant(*game, *imported);
    if (added.variantId.empty()) {
        std::cerr << "error: " << io::utf8FromPath(other) << " has no enabled variant\n";
        return 1;
    }
    for (const text::Message& difference : added.differences) {
        std::cout << "difference: " << text::render(difference) << '\n';
    }
    for (const text::Message& note : added.notes) {
        std::cout << "note: " << text::render(note) << '\n';
    }
    edit::History history;
    history.apply(*game, added.command);
    if (!title.empty()) {
        if (model::Component* variant = game->find(added.variantId)) {
            variant->fields.set("title", value::Value::string(title));
        }
    }
    runtime::ensureRuleRoles(*game);
    return saveTo(*game, source, author);
}

// File -> New Game From the Manual, from the device data the manual's pages gave (the prompt's
// JSON): the machine with its ROM variant, as a new project.
int wizardGame(const std::filesystem::path& json, const std::filesystem::path& target,
               const std::string& title, const std::string& author)
{
    const std::optional<std::string> text = io::readTextFile(json);
    if (!text) {
        std::cerr << "error: cannot read " << io::utf8FromPath(json) << '\n';
        return 1;
    }
    std::error_code code;
    if (std::filesystem::exists(target, code) &&
        !(std::filesystem::is_directory(target, code) &&
          std::filesystem::is_empty(target, code))) {
        std::cerr << "error: " << io::utf8FromPath(target) << " exists already\n";
        return 1;
    }
    const wizard::ParseResult parsed = wizard::parseDeviceData(*text);
    printAll("error: ", parsed.errors);
    if (!parsed.data) {
        return 1;
    }
    printAll("skipped: ", parsed.data->skipped);
    wizard::BuildOptions options;
    options.sourceJson = *text;
    wizard::WizardBuild build = wizard::buildGame(*parsed.data, options);
    std::cout << build.heading << '\n';
    printAll("  ", build.willCreate);
    printAll("note: ", build.notes);
    model::Game game = std::move(build.game);
    const std::string id = runtime::ensureVariant(game);
    runtime::ensureRuleRoles(game);
    if (!title.empty()) {
        if (model::Component* variant = game.find(id)) {
            variant->fields.set("title", value::Value::string(title));
        }
    }
    return saveTo(game, target, author);
}

// The variant a title or an ID names; empty with an error when none does.
std::string variantNamed(const model::Game& game, const std::string& name)
{
    for (const model::Component* variant : runtime::variants(game)) {
        if (variant->id == name || model::textField(variant->fields, "title") == name) {
            return variant->id;
        }
    }
    std::cerr << "error: no variant " << name << "; the project has:";
    for (const model::Component* variant : runtime::variants(game)) {
        std::cerr << " \"" << model::textField(variant->fields, "title") << "\"";
    }
    std::cerr << '\n';
    return {};
}

// A variants' heading's Add in the window: a ROM-less game on the kit, its game flow on. `rom` is
// the ROM name a VPX table asks for, so the Lua game plays on the original's tables.
int newVariant(const std::filesystem::path& source, const std::string& title,
               const std::string& rom, const std::string& author)
{
    if (!isProject(source)) {
        std::cerr << "error: " << io::utf8FromPath(source)
                  << " is no project file or project folder\n";
        return 1;
    }
    std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    std::string id;
    edit::History history;
    history.apply(*game, edit::addComponent(*game, model::ComponentKind::Variant,
                                            game->game().id, &id));
    model::Component* variant = game->find(id);
    if (!variant) {
        std::cerr << "error: the variant cannot be added\n";
        return 1;
    }
    variant->fields.set("title", value::Value::string(title));
    model::setFieldAt(variant->fields, "gameYaml.kit", value::Value::boolean(true));
    model::setFieldAt(variant->fields, "gameYaml.emGame.enabled", value::Value::boolean(true));
    if (!rom.empty()) {
        model::setFieldAt(variant->fields, "ini.Game.Rom", value::Value::string(rom));
    }
    runtime::ensureRuleRoles(*game);
    const int result = saveTo(*game, source, author);
    if (result == 0) {
        std::cout << "variant " << id << ": " << title << '\n';
    }
    return result;
}

// A rules' heading's Add in the window: a Lua rule of a variant (or of every variant without
// one), its file to write the Lua into printed. A game rule runs in a ROM-less game, an effect
// rule beside a ROM; a script variant's rule is a game rule unless said otherwise.
// The project's kit add-ons: listed; one added or updated from a folder or zip (and named in a
// variant); one removed.
int kitAddon(const std::filesystem::path& source, const std::filesystem::path& addonSource,
             const std::string& variantName, const std::filesystem::path& kit,
             const std::string& remove, const std::string& author)
{
    if (!isProject(source)) {
        std::cerr << "error: " << io::utf8FromPath(source)
                  << " is no project file or project folder\n";
        return 1;
    }
    std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    if (!remove.empty()) {
        text::Message error;
        if (!project::removeKitAddon(*game, remove, error)) {
            std::cerr << "error: "
                      << (error.empty() ? "the project has no kit add-on " + remove
                                        : text::render(error))
                      << '\n';
            return 1;
        }
        std::cout << "removed " << remove << '\n';
        return saveTo(*game, source, author);
    }
    if (addonSource.empty()) {
        for (const project::KitAddon& addon : project::projectKitAddons(*game)) {
            std::cout << addon.name << ' ' << addon.version << "  " << addon.title << "  ("
                      << addon.author << ", " << addon.license << ", kit " << addon.requiresKit
                      << ")\n";
        }
        return 0;
    }
    model::Component* variant = nullptr;
    if (!variantName.empty()) {
        const std::string id = variantNamed(*game, variantName);
        if (id.empty()) {
            return 1;
        }
        variant = game->find(id);
    }
    const project::KitAddonResult added =
        project::addKitAddon(*game, addonSource, variant, project::kitVersion(kit));
    if (!added.ok) {
        std::cerr << "error: " << text::render(added.error) << '\n';
        return 1;
    }
    std::cout << (added.replaced.empty() ? "added " : "updated ") << added.addon.name << ' '
              << (added.replaced.empty() ? std::string() : added.replaced + " -> ")
              << added.addon.version << '\n';
    return saveTo(*game, source, author);
}

int addRule(const std::filesystem::path& source, const std::string& title,
            const std::string& variantName, const std::string& role, int64_t weight,
            const std::string& author)
{
    if (!isProject(source)) {
        std::cerr << "error: " << io::utf8FromPath(source)
                  << " is no project file or project folder\n";
        return 1;
    }
    if (!role.empty() && role != "game" && role != "effect") {
        std::cerr << "error: --role is game or effect\n";
        return 1;
    }
    std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    std::string variantId;
    if (!variantName.empty()) {
        variantId = variantNamed(*game, variantName);
        if (variantId.empty()) {
            return 1;
        }
    }
    std::string id;
    edit::History history;
    history.apply(*game, edit::addComponent(*game, model::ComponentKind::Rule, game->game().id,
                                            &id));
    model::Component* rule = game->find(id);
    if (!rule) {
        std::cerr << "error: the rule cannot be added\n";
        return 1;
    }
    const model::Component* variant = variantId.empty() ? nullptr : game->find(variantId);
    const std::string theRole =
        !role.empty() ? role
                      : (variant && runtime::variantEngine(*variant) == "script" ? "game" : "effect");
    rule->fields.set("title", value::Value::string(title));
    rule->fields.set("role", value::Value::string(theRole));
    if (weight >= 0) {
        rule->fields.set("weight", value::Value::integer(weight));
    }
    if (!variantId.empty()) {
        value::Value variants = value::Value::list();
        variants.push(value::Value::string(variantId));
        rule->fields.set("variants", std::move(variants));
    }
    rule->attachments["lua"] = "-- " + title + "\n";
    const int result = saveTo(*game, source, author);
    if (result == 0) {
        std::cout << "rule " << id << ": "
                  << io::utf8FromPath(source / "project" / "rules" / (id + ".lua")) << " ("
                  << runtime::ruleFileName(*game->find(id)) << " in the game folder)\n";
    }
    return result;
}

// AGENTS.md and the skills (project/AgentFiles.h) into the project's repository.
int writeAgents(const std::filesystem::path& source, const std::filesystem::path& repository,
                bool update)
{
    std::error_code code;
    if (!std::filesystem::exists(source / "project" / "manifest.json", code)) {
        std::cerr << "error: " << io::utf8FromPath(source) << " is no project folder\n";
        return 1;
    }
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    const std::filesystem::path root =
        repository.empty() ? project::repositoryOf(source)
                           : std::filesystem::absolute(repository, code);
    const project::AgentWrite written = project::writeAgentFiles(
        root, game->title(), project::projectPathIn(root, source), update);
    for (const std::string& path : written.written) {
        std::cout << "wrote " << path << '\n';
    }
    for (const std::string& path : written.kept) {
        std::cout << "kept " << path << (update ? "" : " (there already; --update rewrites the skills)")
                  << '\n';
    }
    if (!written.ok()) {
        std::cerr << "error: " << written.error << '\n';
        return 1;
    }
    std::cout << "in " << io::utf8FromPath(root) << '\n';
    return 0;
}

int finished(const project::ExportResult& exported, const std::filesystem::path& target)
{
    printAll("issue: ", exported.issues);
    if (!exported.ok) {
        std::cerr << "error: " << exported.error << '\n';
        return 1;
    }
    std::cout << "wrote " << io::utf8FromPath(target) << '\n';
    return 0;
}

// The game folder of the default variant, or of the one named.
int exportGame(const std::filesystem::path& source, const std::filesystem::path& target,
               const std::string& variant)
{
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    if (variant.empty()) {
        return finished(project::exportForDistribution(*game, target), target);
    }
    const std::string id = variantNamed(*game, variant);
    if (id.empty()) {
        return 1;
    }
    return finished(project::exportVariant(*game, id, target, source), target);
}

// Every enabled variant into a games folder for ppuc-menu, with its start menu card. With PUP
// windows on the machine's monitors, its PUP packs converted for them.
int exportStick(const std::filesystem::path& source, const std::filesystem::path& target,
                const std::filesystem::path& ffmpeg)
{
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    const std::optional<runtime::PupLayout> pup = runtime::machinePupLayout(*game);
    std::vector<std::string> folders;
    const project::ExportResult exported =
        project::exportStartMenu(*game, target, &folders, source, pup ? &*pup : nullptr);
    int status = finished(exported, target);
    for (const std::string& folder : folders) {
        std::cout << "  " << folder << '\n';
    }
    if (status != 0 || exported.pupPacks.empty()) {
        return status;
    }
    text::Message error;
    const runtime::PupMediaTools tools = runtime::ffmpegPupTools(ffmpeg, {}, &error, pup->codec);
    if (!tools.encode) {
        std::cerr << "issue: " << text::render(error) << '\n';
    }
    for (const project::PupPackExport& pack : exported.pupPacks) {
        std::cout << "PUP pack " << io::utf8FromPath(pack.target) << '\n';
        const runtime::PupConvertReport report = runtime::convertPupPackAssets(
            pack.assets, pack.folder, pack.target, *pup, tools,
            [](const runtime::PupConvertProgress& progress) {
                printPupProgress(progress, "  ");
            });
        for (const text::Message& note : report.notes) {
            std::cerr << "issue: " << text::render(note) << '\n';
        }
        std::cout << "  " << report.converted << " converted, " << report.copied << " copied, "
                  << report.unchanged << " unchanged, " << report.leftOut.size()
                  << " left out\n";
        for (const auto& [file, message] : report.failed) {
            std::cerr << "failed: " << file << ": " << message << '\n';
            status = 1;
        }
    }
    return status;
}

// A custom game beside a Visual Pinball X table: the default variant, or the one named.
int exportVpx(const std::filesystem::path& source, const std::filesystem::path& table,
              const std::string& variant)
{
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    std::string id;
    if (!variant.empty()) {
        id = variantNamed(*game, variant);
    } else if (const model::Component* fallback = runtime::defaultVariant(*game)) {
        id = fallback->id;
    }
    if (id.empty()) {
        return 1;
    }
    return finished(project::exportForVpx(*game, id, table), table);
}

// A variant's table folder (project/TableFolder.h): the project's own in its tables folder, or
// the folder named; with a .zip, the project's own zipped for others.
int exportTable(const std::filesystem::path& source, const std::filesystem::path& target,
                const std::string& variant, project::TablePacks packs)
{
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    std::string id;
    if (!variant.empty()) {
        id = variantNamed(*game, variant);
    } else if (const model::Component* fallback = runtime::defaultVariant(*game)) {
        id = fallback->id;
    }
    const model::Component* chosen = id.empty() ? nullptr : game->find(id);
    if (!chosen) {
        return 1;
    }
    const std::filesystem::path own =
        project::tablesFolder(source) / io::pathFromUtf8(project::tableFolderName(*game, *chosen));
    std::string extension = target.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extension == ".zip") {
        return finished(project::exportTablePackage(*game, id, own, target, source, packs), target);
    }
    if (packs == project::TablePacks::LeftOut) {
        std::cerr << "error: --without-packs needs a <package.zip>\n";
        return 2;
    }
    const std::filesystem::path folder = target.empty() ? own : target;
    return finished(project::writeTable(*game, id, folder, nullptr, source), folder);
}

// The rules made with config-tool's Blockly: is their Lua what their blocks make? With
// --write, the Lua of those whose differs is made from the blocks again, and the project saved.
// 1 when a rule's Lua still differs, or its blocks make none.
int blocklyRules(const std::filesystem::path& source, bool write, const std::string& author)
{
#ifdef PPUC_CONFIG_BLOCKLY
    std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
    int open = 0;
    int written = 0;
    edit::History history;
    for (const blockly::RuleBlocks& rule : blockly::checkRules(*game)) {
        if (!rule.error.empty()) {
            std::cout << "no Lua:  " << rule.title << ": " << rule.error << '\n';
            ++open;
        } else if (rule.same) {
            std::cout << "same:    " << rule.title << '\n';
        } else if (write) {
            history.apply(*game, edit::setAttachment(*game, rule.ruleId, "lua", rule.generated));
            std::cout << "written: " << rule.title << '\n';
            ++written;
        } else {
            std::cout << "differs: " << rule.title << '\n';
            ++open;
        }
    }
    if (written > 0) {
        if (!isProject(source)) {
            std::cerr << "error: only a project file or folder is written\n";
            return 1;
        }
        if (saveTo(*game, source, author) != 0) {
            return 1;
        }
    }
    return open == 0 ? 0 : 1;
#else
    (void)source;
    (void)write;
    (void)author;
    std::cerr << "error: this ppuc-config is built without Blockly (Qt Qml)\n";
    return 1;
#endif
}

int check(const std::filesystem::path& source, std::filesystem::path checker)
{
    const std::optional<model::Game> game = open(source);
    if (!game) {
        return 1;
    }
#ifdef PPUC_CONFIG_BLOCKLY
    for (const validate::Issue& issue : blockly::issues(*game)) {
        const model::Component* rule = game->find(issue.componentId);
        std::cerr << (issue.severity == validate::Severity::Error ? "error: " : "warning: ")
                  << "rule " << (rule ? runtime::ruleFileName(*rule) : issue.componentId) << ": "
                  << issue.message << '\n';
    }
#endif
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

// Installs PPUC's plugin into VPX's settings folder: the one given, or VPX's usual one.
int installVpxPlugin(const std::filesystem::path& source, std::filesystem::path settings)
{
    if (settings.empty()) {
        const std::filesystem::path base = vpx::settingsBase();
        const std::optional<std::filesystem::path> newest = vpx::newestSettingsFolder(base);
        if (!newest) {
            std::cerr << "error: Visual Pinball X has no settings folder in "
                      << io::utf8FromPath(base)
                      << " yet; start it once, quit it, and run this again\n";
            return 1;
        }
        settings = *newest;
        if (vpx::settingsVersion(settings) < vpx::kMinimumVpx) {
            std::cerr << "error: PPUC's plugin needs Visual Pinball X "
                      << vpx::kMinimumVpx.first << '.' << vpx::kMinimumVpx.second
                      << " or newer, and the newest one that has run here is "
                      << io::utf8FromPath(settings.filename()) << '\n';
            return 1;
        }
    }
    if (vpx::vpxIsRunning()) {
        std::cerr << "error: Visual Pinball X is running; quit it first, as it writes its "
                     "settings when it quits\n";
        return 1;
    }
    const vpx::InstallResult result = vpx::installPlugin(source, settings);
    if (!result.ok) {
        std::cerr << "error: " << result.error << '\n';
        return 1;
    }
    std::cout << "installed " << io::utf8FromPath(result.pluginFolder) << '\n'
              << "switched on the PPUC, PUP and AltSound plugins in "
              << io::utf8FromPath(result.ini) << '\n';
    if (!result.backup.empty()) {
        std::cout << "kept the previous settings as " << io::utf8FromPath(result.backup) << '\n';
    }
    return 0;
}

// A PUP pack converted for a machine's screens (runtime/PupConvert.h): at the size each
// video is shown at, what the machine does not show left out.
const char* windowList(const std::vector<runtime::PupWindow>& windows, std::string* storage)
{
    storage->clear();
    for (const runtime::PupWindow window : windows) {
        *storage += (storage->empty() ? "" : ", ") + std::string(runtime::pupWindowName(window));
    }
    if (storage->empty()) {
        *storage = "no window";
    }
    return storage->c_str();
}

int pupConvert(const std::filesystem::path& from, const std::filesystem::path& target,
               const runtime::PupLayout& windows, const std::filesystem::path& ffmpeg,
               const std::string& optionArgument, const std::string& fullscreen, bool dryRun)
{
    // A pack as it is downloaded: the pack with the media, a layout option applied the way its
    // batch file would (read, never run), PuPCapture from a sibling.
    const runtime::PupPackSource source = runtime::readPupPackSource(from);
    for (const text::Message& note : source.notes) {
        std::cerr << (source.usable() ? "note: " : "error: ") << text::render(note) << '\n';
    }
    if (!source.usable()) {
        return 1;
    }
    const runtime::PupPackCandidate& pack = source.packs[static_cast<std::size_t>(source.chosen)];
    std::cout << "pack: " << (pack.folder.empty() ? std::string("(top)") : pack.folder) << ", "
              << pack.mediaFiles << " media files\n";
    if (!source.captureFrom.empty()) {
        std::cout << "PuPCapture from " << source.captureFrom << '\n';
    }
    const runtime::PupPackOption* option = nullptr;
    std::string storage;
    for (std::size_t i = 0; i < source.options.size(); ++i) {
        const runtime::PupPackOption& candidate = source.options[i];
        const bool chosen =
            !optionArgument.empty() &&
            (optionArgument == std::to_string(i + 1) ||
             candidate.name.find(optionArgument) != std::string::npos);
        if (chosen && !option) {
            option = &candidate;
        }
        std::cout << (chosen && option == &candidate ? "* " : "  ") << "option " << i + 1
                  << ": " << candidate.name << " ("
                  << windowList(candidate.windows, &storage) << ")\n";
        for (const std::string& line : candidate.unknownLines) {
            std::cout << "    not applied: " << line << '\n';
        }
    }
    if (!source.options.empty() && !option) {
        std::cerr << (optionArgument.empty() ? "error: the pack has layout options: choose one "
                                               "with --option N\n"
                                             : "error: no option is " + optionArgument + '\n');
        return 2;
    }
    if (source.options.empty() && !optionArgument.empty()) {
        std::cerr << "error: the pack has no layout options\n";
        return 2;
    }
    std::vector<model::Asset> assets = runtime::pupPackAssets(source, option, "pack");
    runtime::PupPack pupPack = runtime::readPupPack(assets, "pack/");
    runtime::PupLayout layout = windows;
    // An overlay is one of the pack's by its name, else a picture of the user's own.
    const std::vector<std::string> overlays = runtime::pupOverlayImages(pupPack);
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        std::optional<std::string>& overlay = layout.monitor(window).overlay;
        if (!overlay || overlay->empty()) {
            continue;
        }
        const auto own = std::find_if(overlays.begin(), overlays.end(), [&](const auto& file) {
            return runtime::sameNameIgnoringCase(file, *overlay) ||
                   runtime::sameNameIgnoringCase(file.substr(file.find('/') + 1), *overlay);
        });
        if (own != overlays.end()) {
            overlay = *own;
            continue;
        }
        const std::filesystem::path file = io::pathFromUtf8(*overlay);
        const std::optional<std::string> bytes = io::readTextFile(file);
        const std::optional<runtime::PupOverlayInfo> info =
            bytes ? runtime::readPupOverlayInfo(*bytes) : std::nullopt;
        if (!info) {
            std::cerr << "error: " << *overlay
                      << (bytes ? " is no PNG\n"
                                : " is neither an overlay of the pack nor a file\n");
            return 2;
        }
        if (!info->transparency) {
            std::cerr << "warning: " << *overlay
                      << " has no transparent places: it covers the whole window\n";
        }
        overlay = runtime::addPupOverlay(assets, "pack/", io::utf8FromPath(file.filename()),
                                         *bytes);
    }
    if (!fullscreen.empty()) {
        layout.fullscreenFit = fullscreen == "fit" ? runtime::PupFit::Fit : runtime::PupFit::Fill;
        for (const runtime::PupWindow window : runtime::pupWindows()) {
            if (layout.monitor(window).shown) {
                for (const std::string& screen : runtime::pupMainScreens(pupPack, layout, window)) {
                    layout.fullscreen.insert(screen);
                }
            }
        }
        std::cout << "full screen (" << (fullscreen == "fit" ? "fit" : "fill") << "):";
        for (const std::string& screen : layout.fullscreen) {
            std::cout << ' ' << screen;
        }
        std::cout << (layout.fullscreen.empty() ? " no screen of the pack is placed in a window\n"
                                                : "\n");
    }

    assets = runtime::applyPupOverlays(std::move(assets), "pack/", layout);
    pupPack = runtime::readPupPack(assets, "pack/");
    for (const runtime::PupWindow window : runtime::pupWindows()) {
        const runtime::PupMonitor& monitor = layout.monitor(window);
        std::cout << runtime::pupWindowName(window) << ": "
                  << (monitor.shown ? std::to_string(monitor.width) + "x" +
                                          std::to_string(monitor.height)
                                    : std::string("off"));
        const std::string overlay = runtime::pupWindowOverlay(pupPack, layout, window);
        if (!overlay.empty()) {
            std::cout << ", overlay " << overlay;
        }
        std::cout << '\n';
    }
    for (const std::string& file : overlays) {
        std::cout << "  overlay of the pack: " << file << '\n';
    }
    if (dryRun) {
        const runtime::PupConversionPlan plan = runtime::planPupConversion(pupPack, layout);
        for (const runtime::PupScreenPlacement& placement : plan.placements) {
            std::cout << "screen " << placement.screen << " in the "
                      << runtime::pupWindowName(placement.window) << " at " << placement.width
                      << 'x' << placement.height << " +" << placement.x << '+' << placement.y
                      << (placement.fullscreen ? " (full screen)" : "") << '\n';
        }
        for (const std::string& screen : plan.screensOff) {
            std::cout << "screen " << screen << " switched off\n";
        }
        for (const runtime::PupFilePlan& item : plan.files) {
            switch (item.action) {
            case runtime::PupFileAction::Convert:
                std::cout << "convert  " << item.file << " at " << item.width << 'x'
                          << item.height
                          << (item.fit == runtime::PupFit::Fill  ? " (fill)"
                              : item.fit == runtime::PupFit::Fit ? " (fit)"
                                                                 : "")
                          << '\n';
                break;
            case runtime::PupFileAction::Copy:
                std::cout << "copy     " << item.file << '\n';
                break;
            case runtime::PupFileAction::LeaveOut:
                std::cout << "leave out " << item.file << '\n';
                break;
            }
        }
        return 0;
    }

    text::Message error;
    const runtime::PupMediaTools tools = runtime::ffmpegPupTools(ffmpeg, {}, &error, layout.codec);
    if (!tools.encode) {
        std::cerr << "error: " << text::render(error) << '\n';
        return 1;
    }
    const runtime::PupConvertReport report = runtime::convertPupPackAssets(
        assets, "pack/", target, layout, tools,
        [](const runtime::PupConvertProgress& progress) { printPupProgress(progress, ""); });
    for (const text::Message& note : report.notes) {
        std::cerr << "error: " << text::render(note) << '\n';
    }
    if (!report.notes.empty()) {
        return 1;
    }
    std::cout << report.converted << " converted, " << report.copied << " copied, "
              << report.unchanged << " unchanged, " << report.leftOut.size()
              << " left out\n";
    for (const std::string& file : report.alpha) {
        std::cout << "kept with its transparency, decoded in software: " << file << '\n';
    }
    for (const auto& [file, message] : report.failed) {
        std::cerr << "failed: " << file << ": " << message << '\n';
    }
    return report.failed.empty() ? 0 : 1;
}

} // namespace

int main(int argc, char** argv)
{
    std::vector<std::string> args(argv + 1, argv + argc);
    std::string author;
    std::string contentGame;
    std::string variant;
    std::string title;
    std::string rom;
    std::string role;
    int64_t weight = -1;
    bool update = false;
    bool write = false;
    std::string removeAddon;
    std::filesystem::path kit;
    std::filesystem::path checker = defaultChecker(argv[0]);
    runtime::PupLayout pupLayout;
    pupLayout.backglass = {true, 1920, 1080};
    std::filesystem::path ffmpeg;
    bool dryRun = false;
    std::string pupOption;
    std::string pupFullscreen;
    std::vector<std::string> positional;
    project::TablePacks packs = project::TablePacks::Included;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--author" && i + 1 < args.size()) {
            author = args[++i];
        } else if (args[i] == "--game" && i + 1 < args.size()) {
            contentGame = args[++i];
        } else if (args[i] == "--title" && i + 1 < args.size()) {
            title = args[++i];
        } else if (args[i] == "--rom" && i + 1 < args.size()) {
            rom = args[++i];
        } else if (args[i] == "--role" && i + 1 < args.size()) {
            role = args[++i];
        } else if (args[i] == "--weight" && i + 1 < args.size()) {
            try {
                weight = std::stoll(args[++i]);
            } catch (...) {
                return usage();
            }
        } else if (args[i] == "--update") {
            update = true;
        } else if (args[i] == "--without-packs") {
            packs = project::TablePacks::LeftOut;
        } else if (args[i] == "--write") {
            write = true;
        } else if (args[i] == "--variant" && i + 1 < args.size()) {
            variant = args[++i];
        } else if (args[i] == "--remove" && i + 1 < args.size()) {
            removeAddon = args[++i];
        } else if (args[i] == "--kit" && i + 1 < args.size()) {
            kit = io::pathFromUtf8(args[++i]);
        } else if (args[i] == "--libppuc-check" && i + 1 < args.size()) {
            checker = args[++i];
        } else if ((args[i] == "--backglass" || args[i] == "--scoreview" ||
                    args[i] == "--topper") &&
                   i + 1 < args.size()) {
            const std::optional<runtime::PupMonitor> monitor =
                runtime::parsePupMonitor(args[i + 1]);
            if (!monitor) {
                std::cerr << "error: " << args[i] << " takes WIDTHxHEIGHT or off, not "
                          << args[i + 1] << '\n';
                return 2;
            }
            (args[i] == "--backglass"   ? pupLayout.backglass
             : args[i] == "--scoreview" ? pupLayout.scoreView
                                        : pupLayout.topper) = *monitor;
            ++i;
        } else if (args[i] == "--ffmpeg" && i + 1 < args.size()) {
            ffmpeg = io::pathFromUtf8(args[++i]);
        } else if (args[i] == "--codec" && i + 1 < args.size()) {
            const std::optional<runtime::PupCodec> codec = runtime::parsePupCodec(args[++i]);
            if (!codec) {
                std::cerr << "error: --codec takes hevc or h264, not " << args[i] << '\n';
                return 2;
            }
            pupLayout.codec = *codec;
        } else if (args[i] == "--fullscreen") {
            pupFullscreen = "fill";
            if (i + 1 < args.size() && (args[i + 1] == "fill" || args[i + 1] == "fit")) {
                pupFullscreen = args[++i];
            }
        } else if ((args[i] == "--overlay" || args[i] == "--scoreview-overlay" ||
                    args[i] == "--topper-overlay") &&
                   i + 1 < args.size()) {
            const std::string file = args[i + 1] == "none" ? std::string() : args[i + 1];
            (args[i] == "--overlay"             ? pupLayout.backglass
             : args[i] == "--scoreview-overlay" ? pupLayout.scoreView
                                                : pupLayout.topper)
                .overlay = file;
            ++i;
        } else if (args[i] == "--option" && i + 1 < args.size()) {
            pupOption = args[++i];
        } else if (args[i] == "--dry-run") {
            dryRun = true;
        } else {
            positional.push_back(args[i]);
        }
    }
    if (author.empty()) {
        // As the window does without a name in its settings: a save without one blanked the
        // author of every component it changed.
        for (const char* variable : {"USER", "USERNAME"}) {
            if (const char* name = std::getenv(variable); name && *name) {
                author = name;
                break;
            }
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
        return exportGame(path(1), path(2), variant);
    }
    if (command == "stick" && positional.size() == 3) {
        return exportStick(path(1), path(2), ffmpeg);
    }
    if (command == "vpx" && positional.size() == 3) {
        return exportVpx(path(1), path(2), variant);
    }
    if (command == "table" && (positional.size() == 2 || positional.size() == 3)) {
        return exportTable(path(1), positional.size() == 3 ? path(2) : std::filesystem::path(),
                           variant, packs);
    }
    if (command == "wiring" && (positional.size() == 2 || positional.size() == 3)) {
        const std::optional<model::Game> game = open(path(1));
        if (!game) {
            return 1;
        }
        const std::string markdown = runtime::wiringDocument(*game);
        if (positional.size() == 2) {
            std::cout << markdown;
            return 0;
        }
        std::string error;
        if (!io::writeTextFile(path(2), markdown, &error)) {
            std::cerr << "error: " << error << '\n';
            return 1;
        }
        std::cout << "wrote " << io::utf8FromPath(path(2)) << '\n';
        return 0;
    }
    if (command == "wiring-diagram" && positional.size() == 3) {
        const std::optional<model::Game> game = open(path(1));
        if (!game) {
            return 1;
        }
        std::string variantId;
        if (!variant.empty()) {
            variantId = variantNamed(*game, variant);
            if (variantId.empty()) {
                return 1;
            }
        }
        std::string error;
        if (!io::writeTextFile(path(2),
                               runtime::wiringDiagramSvg(runtime::wiringDiagram(*game, variantId)),
                               &error)) {
            std::cerr << "error: " << error << '\n';
            return 1;
        }
        std::cout << "wrote " << io::utf8FromPath(path(2)) << '\n';
        return 0;
    }
    if (command == "check" && positional.size() == 2) {
        return check(path(1), checker);
    }
    if (command == "save" && positional.size() == 2) {
        return saveProject(path(1), author);
    }
    if (command == "add-variant" && positional.size() == 3) {
        return addVariant(path(1), path(2), title, author);
    }
    if (command == "new-variant" && positional.size() == 2 && !title.empty()) {
        return newVariant(path(1), title, rom, author);
    }
    if (command == "add-rule" && positional.size() == 2 && !title.empty()) {
        return addRule(path(1), title, variant, role, weight, author);
    }
    if (command == "addon" && (positional.size() == 2 || positional.size() == 3)) {
        return kitAddon(path(1), positional.size() == 3 ? path(2) : std::filesystem::path(),
                        variant, kit, removeAddon, author);
    }
    if (command == "blockly" && positional.size() == 2) {
        return blocklyRules(path(1), write, author);
    }
    if (command == "agents" && (positional.size() == 2 || positional.size() == 3)) {
        return writeAgents(path(1),
                           positional.size() == 3 ? path(2) : std::filesystem::path(), update);
    }
    if (command == "vpx-plugin" && (positional.size() == 2 || positional.size() == 3)) {
        return installVpxPlugin(path(1), positional.size() == 3 ? path(2)
                                                                : std::filesystem::path());
    }
    if (command == "pup-convert" && positional.size() == 3) {
        return pupConvert(path(1), path(2), pupLayout, ffmpeg, pupOption, pupFullscreen, dryRun);
    }
    if (command == "wizard" && positional.size() == 3) {
        return wizardGame(path(1), path(2), title, author);
    }
    return usage();
}
