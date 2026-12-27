#include <iostream>

#include "TestSupport.h"

void runValueTests();
void runGameFolderImportTests();
void runProjectFileTests();
void runStackGameTests();
void runContentImportTests();
void runEditTests();
void runLuaTests();
void runArchiveTests();
void runWiringTests();
void runSimulatorTests();
void runRulesPreviewTests();
void runBusTests();
void runWizardTests();
void runTextTests();
void runVariantTests();
void runTableFolderTests();
void runTableImportTests();
void runBoardHardwareTests();
void runCpuLedTests();
void runLampTests();
void runLspTests();
void runKitAddonsTests();
void runVpxPluginTests();
void runPackEditTests();
void runPlatformTests();
void runPupConvertTests();

namespace ppucconfig::test {

bool sameDocument(const value::Value& a, const value::Value& b, std::string* where,
                  const std::string& path)
{
    using value::Value;
    auto differ = [&](const std::string& what) {
        if (where) {
            *where = (path.empty() ? std::string("(top)") : path) + ": " + what;
        }
        return false;
    };
    // PHP writes an empty array as {}, so config-tool's exports have empty lists that read as
    // empty maps.
    if (a.isEmpty() && b.isEmpty() && !a.isNull() && !b.isNull()) {
        return true;
    }
    if (a.type() != b.type()) {
        return differ("different types");
    }
    switch (a.type()) {
    case Value::Type::Null:
        return true;
    case Value::Type::Scalar:
        return a.text() == b.text() ? true : differ("'" + a.text() + "' vs '" + b.text() + "'");
    case Value::Type::List:
        if (a.items().size() != b.items().size()) {
            return differ(std::to_string(a.items().size()) + " vs " +
                          std::to_string(b.items().size()) + " items");
        }
        for (std::size_t i = 0; i < a.items().size(); ++i) {
            if (!sameDocument(a.items()[i], b.items()[i], where,
                              path + "[" + std::to_string(i) + "]")) {
                return false;
            }
        }
        return true;
    case Value::Type::Map:
        if (a.members().size() != b.members().size()) {
            for (const Value::Member& member : a.members()) {
                if (!b.find(member.first)) {
                    return differ("only the first has " + member.first);
                }
            }
            for (const Value::Member& member : b.members()) {
                if (!a.find(member.first)) {
                    return differ("only the second has " + member.first);
                }
            }
        }
        for (const Value::Member& member : a.members()) {
            const Value* other = b.find(member.first);
            if (!other) {
                return differ("only the first has " + member.first);
            }
            if (!sameDocument(member.second, *other, where, path + "." + member.first)) {
                return false;
            }
        }
        return true;
    }
    return true;
}

} // namespace ppucconfig::test

int main()
{
    runValueTests();
    runGameFolderImportTests();
    runProjectFileTests();
    runStackGameTests();
    runContentImportTests();
    runEditTests();
    runLuaTests();
    runArchiveTests();
    runWiringTests();
    runSimulatorTests();
    runRulesPreviewTests();
    runBusTests();
    runWizardTests();
    runTextTests();
    runVariantTests();
    runTableFolderTests();
    runTableImportTests();
    runBoardHardwareTests();
    runCpuLedTests();
    runLampTests();
    runLspTests();
    runKitAddonsTests();
    runVpxPluginTests();
    runPackEditTests();
    runPlatformTests();
    runPupConvertTests();
    std::cout << "all tests passed\n";
    return 0;
}
