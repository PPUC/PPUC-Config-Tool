#include "project/AgentFiles.h"

#include <system_error>

#include "io/Utf8Path.h"
#include "io/Yaml.h"

namespace ppucconfig::project {

struct EmbeddedAgentFile {
    const char* path;
    const char* text;
};
// Generated from agents/ by core/CMakeLists.txt (AgentTexts.cpp).
const std::vector<EmbeddedAgentFile>& embeddedAgentFiles();

namespace {

void replaceAll(std::string& text, const std::string& from, const std::string& to)
{
    for (std::size_t pos = 0; (pos = text.find(from, pos)) != std::string::npos;
         pos += to.size()) {
        text.replace(pos, from.size(), to);
    }
}

} // namespace

std::vector<AgentFile> agentFiles(const std::string& title, const std::string& projectPath)
{
    std::vector<AgentFile> files;
    for (const EmbeddedAgentFile& embedded : embeddedAgentFiles()) {
        AgentFile file;
        const std::string path = embedded.path;
        file.skill = path.rfind("skills/", 0) == 0;
        file.path = file.skill ? ".claude/" + path : path;
        file.text = embedded.text;
        replaceAll(file.text, "{{TITLE}}", title);
        replaceAll(file.text, "{{PROJECT}}", projectPath.empty() ? "." : projectPath);
        files.push_back(std::move(file));
    }
    return files;
}

std::filesystem::path repositoryOf(const std::filesystem::path& projectFolder)
{
    std::error_code code;
    const std::filesystem::path start = std::filesystem::absolute(projectFolder, code);
    for (std::filesystem::path folder = start; !folder.empty(); folder = folder.parent_path()) {
        if (std::filesystem::exists(folder / ".git", code)) {
            return folder;
        }
        if (folder == folder.parent_path()) {
            break;
        }
    }
    return start;
}

AgentWrite writeAgentFiles(const std::filesystem::path& repository, const std::string& title,
                           const std::string& projectPath, bool updateSkills)
{
    AgentWrite result;
    for (const AgentFile& file : agentFiles(title, projectPath)) {
        const std::filesystem::path target = repository / io::pathFromUtf8(file.path);
        std::error_code code;
        if (std::filesystem::exists(target, code) && (!file.skill || !updateSkills)) {
            result.kept.push_back(file.path);
            continue;
        }
        std::filesystem::create_directories(target.parent_path(), code);
        std::string error;
        if (!io::writeTextFile(target, file.text, &error)) {
            result.error = error.empty() ? "cannot write " + io::utf8FromPath(target) : error;
            return result;
        }
        result.written.push_back(file.path);
    }
    return result;
}

std::string projectPathIn(const std::filesystem::path& repository,
                          const std::filesystem::path& projectFolder)
{
    std::error_code code;
    const std::filesystem::path relative =
        std::filesystem::absolute(projectFolder, code).lexically_normal().lexically_relative(
            std::filesystem::absolute(repository, code).lexically_normal());
    std::string path = io::utf8FromPath(relative);
    while (!path.empty() && path.back() == '/') {
        path.pop_back();
    }
    return path == "." ? std::string() : path;
}

bool hasAgentsFile(const std::filesystem::path& projectFolder)
{
    std::error_code code;
    return std::filesystem::exists(repositoryOf(projectFolder) / "AGENTS.md", code);
}

AgentWrite writeProjectAgentFiles(const std::filesystem::path& projectFolder,
                                  const std::string& title, bool updateSkills)
{
    const std::filesystem::path repository = repositoryOf(projectFolder);
    return writeAgentFiles(repository, title, projectPathIn(repository, projectFolder),
                           updateSkills);
}

} // namespace ppucconfig::project
