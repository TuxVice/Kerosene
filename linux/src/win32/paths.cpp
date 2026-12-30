// windows paths as linux has them: utf-8, / between parts, and found whatever their case
#include "paths.h"

#include "text.h"

#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>

#include <algorithm>

namespace kero::paths {

namespace {

bool exists(const std::string& path) {
    struct stat st;
    return lstat(path.c_str(), &st) == 0;
}

/**
 * the entry of a folder named NAME in any case
 *
 * @param folder the folder
 * @param name the name to look for
 *
 * @returns {std::string} the name it has, or "" when none
 */
std::string inAnyCase(const std::string& folder, const std::string& name) {
    DIR* d = opendir(folder.empty() ? "." : folder.c_str());
    if (!d) return "";
    std::string found;
    while (const dirent* e = readdir(d))
        if (strcasecmp(e->d_name, name.c_str()) == 0) {
            found = e->d_name;
            break;
        }
    closedir(d);
    return found;
}

}  // namespace

std::string native(const char* path) {
    if (!path) return "";
    std::string p(path);
    // \\?\ and \??\ name long and device paths on windows: what follows is the path
    if (p.rfind("\\\\?\\", 0) == 0 || p.rfind("\\??\\", 0) == 0) p.erase(0, 4);
    std::replace(p.begin(), p.end(), '\\', '/');
    if (p.empty() || exists(p)) return p;

    // part by part from the first, each in any case
    const bool absolute = p[0] == '/';
    std::string out = absolute ? "/" : "";
    size_t at = absolute ? 1 : 0;
    bool lost = false;
    while (at <= p.size()) {
        size_t end = p.find('/', at);
        if (end == std::string::npos) end = p.size();
        const std::string part = p.substr(at, end - at);
        at = end + 1;
        if (part.empty()) continue;
        const std::string& folder = out;
        std::string next = folder + (folder.empty() || folder.back() == '/' ? "" : "/");
        if (!lost && part != "." && part != ".." && !exists(next + part)) {
            const std::string other = inAnyCase(folder, part);
            if (!other.empty()) next += other;
            else next += part, lost = true;
        } else {
            next += part;
        }
        out = next;
    }
    if (!p.empty() && p.back() == '/' && (out.empty() || out.back() != '/')) out += '/';
    return out;
}

std::string native(const wchar_t* path) { return path ? native(text::utf8(path).c_str()) : ""; }

std::wstring windows(const std::string& path) {
    std::wstring w = text::wide(path);
    std::replace(w.begin(), w.end(), L'/', L'\\');
    return w;
}

}  // namespace kero::paths
