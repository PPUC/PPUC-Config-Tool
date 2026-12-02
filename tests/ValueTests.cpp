#include "TestSupport.h"
#include "io/Ini.h"
#include "io/Json.h"
#include "io/Yaml.h"
#include "model/Schema.h"

using namespace ppucconfig;
using test::expect;
using value::Value;

namespace {

void testYamlKeepsStringsAndOrder()
{
    const io::YamlParseResult parsed = io::parseYaml(
        "b: 1\na: '1'\nc: true\nd: Left Outlane\nlist:\n  - {x: 1, y: 'no'}\nempty: {  }\n");
    expect(parsed.error.empty(), "the YAML parses: " + parsed.error);
    const Value& document = parsed.document;
    expect(document.members().front().first == "b", "maps keep the order of the file");
    expect(!document.find("b")->isString(), "a plain scalar is not a string");
    expect(document.find("a")->isString(), "a quoted scalar is a string");
    expect(document.find("c")->toBool() == true, "true reads as a flag");
    expect(document.find("empty")->isMap() && document.find("empty")->isEmpty(),
           "an empty flow map is an empty map");

    const std::string written = io::writeYaml(document);
    const io::YamlParseResult again = io::parseYaml(written);
    expect(again.error.empty(), "what is written parses again: " + again.error);
    expect(again.document == document, "a document survives writing and reading:\n" + written);
    expect(again.document.find("a")->isString(), "'1' stays a string when written again");
    expect(again.document.find("list")->items()[0].find("y")->isString(),
           "'no' stays a string, not a flag");
    expect(io::writeYaml(again.document) == written, "writing is deterministic");
}

void testYamlQuoting()
{
    for (const char* text : {"", "1", "0x1F", "true", "No", "~", "- dash", "a: b", "x #y",
                             " lead", "trail ", "multi\nline", "'quote"}) {
        Value document = Value::map();
        document.set("k", Value::string(text));
        const io::YamlParseResult parsed = io::parseYaml(io::writeYaml(document));
        expect(parsed.error.empty(), std::string("quoted text parses: ") + text);
        expect(parsed.document.find("k")->text() == text,
               std::string("the text comes back unchanged: ") + text);
    }
}

void testJsonRoundTrip()
{
    Value document = Value::map();
    document.set("id", Value::string("8d8b5f0e-0000-4000-8000-000000000001"));
    document.set("number", Value::integer(23));
    document.set("flag", Value::boolean(true));
    document.set("text", Value::string("a \"quoted\"\nline\twith\\ and \x01"));
    document.set("numberAsText", Value::string("23"));
    document.set("empty", Value::list());
    Value nested = Value::list();
    nested.push(Value::map());
    nested.items()[0].set("x", Value::plain("0.25"));
    document.set("nested", nested);

    const io::YamlParseResult parsed = io::parseJson(io::writeJson(document));
    expect(parsed.error.empty(), "the JSON parses: " + parsed.error);
    expect(parsed.document == document, "a document survives JSON");
    expect(parsed.document.find("numberAsText")->isString(), "a string of digits stays a string");
    expect(!parsed.document.find("number")->isString(), "a number stays a number");
}

void testIni()
{
    const Value sections =
        io::parseIni("; comment\n[Game]\nRom = tmwrp_l2\nEngine=pinmame\n\n[Runtime]\nX=\n");
    expect(model::textField(*sections.find("Game"), "Rom") == "tmwrp_l2", "keys are trimmed");
    expect(sections.find("Runtime")->find("X")->text().empty(), "an empty value is kept");
    expect(io::writeIni(sections) == "[Game]\nRom=tmwrp_l2\nEngine=pinmame\n\n[Runtime]\nX=\n",
           "the INI is written as config-tool writes it");
}

} // namespace

// 8-bit levels as percentages: 0 is 0 %, 255 is 100 %, and every percentage survives the
// trip to a byte and back.
void testLevelPercent()
{
    expect(model::byteToPercent(0) == 0 && model::byteToPercent(255) == 100 &&
               model::percentToByte(0) == 0 && model::percentToByte(100) == 255 &&
               model::percentToByte(50) == 128,
           "0 and 255 are 0 and 100 %");
    for (int percent = 0; percent <= 100; ++percent) {
        expect(model::byteToPercent(model::percentToByte(percent)) == percent,
               "the percentage " + std::to_string(percent) + " survives");
    }
    const model::FieldSpec* power = model::fieldSpec(model::ComponentKind::Output, "power");
    expect(power && power->percent, "an output's power is a percentage");
}

void runValueTests()
{
    testLevelPercent();
    testYamlKeepsStringsAndOrder();
    testYamlQuoting();
    testJsonRoundTrip();
    testIni();
}
