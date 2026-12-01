#pragma once

#include <string>
#include <vector>

namespace ppucconfig::wizard {

// The instruction to paste into an AI chat together with the scanned manual pages, so that it
// answers with the wizard's JSON; config-tool's ExtractionPrompt.php, word for word. The wizard
// takes JSON rather than pictures on purpose: the format is the contract, and anything that can
// produce it will do.
//
// The parts that must match the parser (the section names, the solenoid types, the platform's
// own switch numbers, the diagram kinds and corners) come from the same tables the parser uses,
// so the prompt cannot describe a format that is not accepted.

// The pages the wizard needs, in the order a manual usually prints them.
[[nodiscard]] const std::vector<std::string>& requiredPages();
// The location pages, which only add positions; plenty of manuals have none.
[[nodiscard]] const std::vector<std::string>& optionalPages();

// The prompt for a game of the platform (WPC by default, as config-tool's form shows it).
[[nodiscard]] std::string extractionPrompt(const std::string& platform = "WPC");

} // namespace ppucconfig::wizard
