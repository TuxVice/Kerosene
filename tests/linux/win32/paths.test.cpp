// paths: windows paths found on linux whatever their case, and linux paths shown as windows has them
#include "support/check.h"
#include "paths.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

using namespace kero;

int main() {
    char tmpl[] = "/tmp/kerosene-paths-XXXXXX";
    const std::string dir = mkdtemp(tmpl);
    fs::create_directories(dir + "/Plugins/Kerosene");
    std::ofstream(dir + "/Plugins/Kerosene/Settings.ini") << "x";
    std::string win = dir;
    for (char& c : win)
        if (c == '/') c = '\\';

    // as written, and in another case
    CHECK(paths::native((dir + "/Plugins/Kerosene/Settings.ini").c_str()) == dir + "/Plugins/Kerosene/Settings.ini");
    CHECK(paths::native((win + "\\plugins\\KEROSENE\\settings.INI").c_str()) == dir + "/Plugins/Kerosene/Settings.ini");
    CHECK(paths::native((L"" + fs::path(win).wstring() + L"\\PLUGINS\\kerosene").c_str()) == dir + "/Plugins/Kerosene");

    // what isn't there yet: the parts found in their case, the rest as written
    CHECK(paths::native((win + "\\PLUGINS\\New\\File.txt").c_str()) == dir + "/Plugins/New/File.txt");

    // a long path's \\?\ goes, a folder's last slash stays
    CHECK(paths::native(("\\\\?\\" + win + "\\plugins").c_str()) == dir + "/Plugins");
    CHECK(paths::native((win + "\\plugins\\").c_str()) == dir + "/Plugins/");
    CHECK(paths::native(static_cast<const char*>(nullptr)).empty());

    // linux to windows
    CHECK(paths::windows("/a/b c/\xc3\xa9.txt") == L"\\a\\b c\\\u00e9.txt");

    fs::remove_all(dir);
    RESULT();
}
