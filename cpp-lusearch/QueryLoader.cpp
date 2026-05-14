#include "QueryLoader.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace cpplusearch {

// "query" (5) + at least one digit (1) + ".txt" (4) = 10.
// "query.txt" (9 chars) alone is not a valid match.
static constexpr std::size_t kMinQueryFilenameLen = 10;

static bool isQueryFile(const std::string& name) {
    if (name.size() < kMinQueryFilenameLen) return false;
    if (name.substr(0, 5) != "query") return false;
    if (name.substr(name.size() - 4) != ".txt") return false;
    return true;
}

std::vector<QuerySet> loadQuerySets(const std::string& queryDir, int maxSets) {
    DIR* d = opendir(queryDir.c_str());
    if (!d) {
        throw std::runtime_error(
            "loadQuerySets: cannot open directory '" + queryDir + "': " +
            std::strerror(errno));
    }

    std::vector<std::string> filenames;
    while (auto* ent = readdir(d)) {
        std::string name = ent->d_name;
        if (isQueryFile(name)) filenames.push_back(std::move(name));
    }
    closedir(d);

    std::sort(filenames.begin(), filenames.end());

    int loadCount = std::min(static_cast<int>(filenames.size()), maxSets);
    std::vector<QuerySet> sets;
    sets.reserve(static_cast<size_t>(loadCount));

    for (int i = 0; i < loadCount; i++) {
        QuerySet qs;
        qs.filename = filenames[static_cast<size_t>(i)];
        std::string path = queryDir + "/" + qs.filename;
        std::ifstream f(path);
        if (!f) {
            throw std::runtime_error("loadQuerySets: cannot read " + path);
        }
        std::string line;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            qs.lines.push_back(std::move(line));
        }
        sets.push_back(std::move(qs));
    }
    return sets;
}

}  // namespace cpplusearch
