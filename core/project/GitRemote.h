#pragma once

#include <filesystem>
#include <string>

namespace ppucconfig::project {

// Where a project folder's git repository is and where it is pushed to, read from .git/config:
// git is not run, and nothing is asked over the network.
struct ProjectRepository {
    // The nearest folder up with .git; empty when the project is in none.
    std::filesystem::path folder;
    // The web address of the remote "origin" (webAddress()); empty without one.
    std::string webAddress;
};

[[nodiscard]] ProjectRepository projectRepository(const std::filesystem::path& projectFolder);

// The page of a repository for the address git uses: "git@github.com:owner/game.git",
// "ssh://git@github.com/owner/game.git" and "https://github.com/owner/game.git" are
// "https://github.com/owner/game". A user name or token in the address is left out. Empty for
// anything else, a folder say.
[[nodiscard]] std::string webAddress(const std::string& remote);

} // namespace ppucconfig::project
