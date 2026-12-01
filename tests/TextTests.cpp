#include <fstream>
#include <regex>
#include <set>
#include <sstream>

#include "TestSupport.h"
#include "edit/History.h"
#include "runtime/RuntimePart.h"
#include "text/Message.h"
#include "validate/Validation.h"

using namespace ppucconfig;
using test::expect;

namespace {

void testRender()
{
    using text::message;
    expect(text::render(message("Add %1 LEDs", 3)) == "Add 3 LEDs", "a number fills in");
    expect(text::render(message("%2 before %1", "a", "b")) == "b before a",
           "placeholders in any order");
    expect(text::render(message("%1 and %1", "x")) == "x and x", "a placeholder twice");
    expect(text::render(message("50% of %1", "%2", "unused")) == "50% of %2",
           "a % that is no placeholder stays, and an argument is not filled in again");
    expect(text::render(message("%1 then %3", "a")) == "a then %3",
           "a placeholder without an argument stays");
    expect(text::render(message("%10", "a")) == "a0",
           "one digit only: a pattern has at most nine placeholders");
    expect(text::render(message("line %1: %2", 4, message("ppuc has no function %1", "ppuc.x"))) ==
               "line 4: ppuc has no function ppuc.x",
           "a message as an argument");
    expect(text::render(text::literal("%1 stays")) == "%1 stays", "data is shown as it is");
    expect(text::render(text::orList({text::literal("A"), text::literal("B"),
                                      text::literal("C")})) == "A or B or C",
           "a list joined with or");
    expect(text::render(text::andList({text::literal("A")})) == "A", "a list of one");
}

// Every text of the core in its English and as a message, the same.
void testEnglishKeptBeside()
{
    model::Game game = runtime::newGame("Texts");
    std::string id;
    const edit::Command added = edit::addComponent(game, model::ComponentKind::Switch, {}, &id);
    expect(added.label == "Add switch" && text::render(added.labelText) == added.label,
           "the label and its message: " + added.label);
    edit::History history;
    history.apply(game, added);
    expect(text::render(history.undoLabelText()) == history.undoLabel(), "the undo label");
    const std::vector<validate::Issue> issues = validate::validate(game);
    expect(!issues.empty(), "a switch on no board is an issue");
    for (const validate::Issue& issue : issues) {
        expect(!issue.text.empty() && text::render(issue.text) == issue.message,
               "the issue and its message: " + issue.message);
    }
}

std::string readFile(const std::filesystem::path& path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

std::string xmlText(std::string text)
{
    for (const auto& [entity, plain] :
         {std::pair{"&apos;", "'"}, std::pair{"&quot;", "\""}, std::pair{"&lt;", "<"},
          std::pair{"&gt;", ">"}, std::pair{"&amp;", "&"}}) {
        for (std::size_t at = text.find(entity); at != std::string::npos;
             at = text.find(entity, at + 1)) {
            text.replace(at, std::string(entity).size(), plain);
        }
    }
    return text;
}

// Every pattern marked for the context "ppucconfig::core" in the sources has a German
// translation: lupdate was run after the change, and the new texts were translated.
void testEveryPatternTranslated()
{
    const std::filesystem::path root = PPUC_CONFIG_SOURCE_DIR;
    const std::string ts = readFile(root / "translations" / "configtool_de.ts");
    const std::size_t start = ts.find("<name>ppucconfig::core</name>");
    expect(start != std::string::npos, "the German translation has the core's context");
    const std::string context = ts.substr(start, ts.find("</context>", start) - start);
    std::set<std::string> translated;
    const std::regex entry(R"(<source>([^<]*)</source>\s*<translation>([^<]+)</translation>)");
    for (auto it = std::sregex_iterator(context.begin(), context.end(), entry);
         it != std::sregex_iterator(); ++it) {
        translated.insert(xmlText((*it)[1]));
    }
    expect(context.find("type=\"unfinished\"") == std::string::npos,
           "no unfinished German text of the core");

    // QT_TRANSLATE_NOOP("ppucconfig::core", "a" "b"): the literals joined, escapes read.
    const std::regex marked(
        R"re(QT_TRANSLATE_NOOP\(\s*"ppucconfig::core",\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\))re");
    const std::regex literal(R"re("((?:[^"\\]|\\.)*)")re");
    int patterns = 0;
    for (const char* folder : {"core", "app"}) {
        for (const auto& file : std::filesystem::recursive_directory_iterator(root / folder)) {
            const std::string extension = file.path().extension().string();
            if (extension != ".cpp" && extension != ".h") {
                continue;
            }
            const std::string source = readFile(file.path());
            for (auto it = std::sregex_iterator(source.begin(), source.end(), marked);
                 it != std::sregex_iterator(); ++it) {
                const std::string literals = (*it)[1];
                std::string pattern;
                for (auto part = std::sregex_iterator(literals.begin(), literals.end(), literal);
                     part != std::sregex_iterator(); ++part) {
                    const std::string escaped = (*part)[1];
                    for (std::size_t i = 0; i < escaped.size(); ++i) {
                        pattern += escaped[i] == '\\' && i + 1 < escaped.size() ? escaped[++i]
                                                                                : escaped[i];
                    }
                }
                ++patterns;
                expect(translated.count(pattern) > 0,
                       "German for \"" + pattern + "\" (" + file.path().filename().string() +
                           "); run update_translations and translate it");
            }
        }
    }
    expect(patterns > 200, "the core's patterns are found: " + std::to_string(patterns));
}

} // namespace

void runTextTests()
{
    testRender();
    testEnglishKeptBeside();
    testEveryPatternTranslated();
    std::cout << "checked: the core's texts and their German\n";
}
