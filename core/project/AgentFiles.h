#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace ppucconfig::project {

// What Claude Code and other coding agents read in a game's repository: AGENTS.md, the project's
// working rules, and the skills PPUC games are made by (.claude/skills/<name>/SKILL.md). Their
// text is config-tool-qt's agents/ folder, built in; `ppuc-config agents` writes them.

struct AgentFile {
    // Relative to the repository: "AGENTS.md", ".claude/skills/add-mode/SKILL.md".
    std::string path;
    std::string text;
    // A skill is the tool's and is written again on --update; AGENTS.md is the author's once
    // written.
    bool skill = false;
};

// The files for a game: {{TITLE}} and {{PROJECT}} (the project folder, relative to the
// repository; "." when it is the repository) filled in.
[[nodiscard]] std::vector<AgentFile> agentFiles(const std::string& title,
                                                const std::string& projectPath);

// The repository a project folder is in: the nearest folder up with .git, else the project
// folder itself.
[[nodiscard]] std::filesystem::path repositoryOf(const std::filesystem::path& projectFolder);

struct AgentWrite {
    std::vector<std::string> written;
    // There already and left as it is: AGENTS.md always, a skill without `updateSkills`.
    std::vector<std::string> kept;
    std::string error;
    [[nodiscard]] bool ok() const { return error.empty(); }
};

[[nodiscard]] AgentWrite writeAgentFiles(const std::filesystem::path& repository,
                                         const std::string& title,
                                         const std::string& projectPath, bool updateSkills);

// The project folder's path in the repository, as AGENTS.md names it: "Dirty_Harry", or empty
// when the project folder is the repository.
[[nodiscard]] std::string projectPathIn(const std::filesystem::path& repository,
                                        const std::filesystem::path& projectFolder);

// Whether the repository of the project folder (repositoryOf()) has an AGENTS.md.
[[nodiscard]] bool hasAgentsFile(const std::filesystem::path& projectFolder);

// writeAgentFiles() into the project folder's repository, as `ppuc-config agents` and the
// window write them.
[[nodiscard]] AgentWrite writeProjectAgentFiles(const std::filesystem::path& projectFolder,
                                                const std::string& title, bool updateSkills);

} // namespace ppucconfig::project
