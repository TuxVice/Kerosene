// the kept store: the shared page named for the process, named events and mappings, and the pages of processes gone
#include "kept.h"
#include "support/check.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

using namespace kero;

namespace {

bool inShm(const std::string& name) { return access(("/dev/shm/" + name).c_str(), F_OK) == 0; }

}  // namespace

int main() {
    // a page left by a process that's gone, found before the first use
    const std::string stale = "kerosene.2147483000.1";
    const int fd = shm_open(("/" + stale).c_str(), O_RDWR | O_CREAT, 0600);
    CHECK(fd >= 0);
    if (fd >= 0) close(fd);

    bool made = false;
    kept::Event* a = kept::namedEvent("kero-test", true, true, true, &made);
    CHECK(a && made && a->manual == 1 && a->state.load() == 1);
    CHECK(!inShm(stale));
    const std::string mine = "kerosene." + std::to_string(getpid()) + ".1";
    CHECK(inShm(mine));

    // the same name: the same event, as it was made
    kept::Event* b = kept::namedEvent("kero-test", false, false, true, &made);
    CHECK(b == a && !made && b->manual == 1);
    CHECK(kept::namedEvent("kero-other", false, false, false, &made) == nullptr);

    // the last reference frees it and its name
    kept::releaseEvent(b);
    CHECK(kept::namedEvent("kero-test", false, false, false, nullptr) == a);
    kept::releaseEvent(a);
    kept::releaseEvent(a);
    CHECK(kept::namedEvent("kero-test", false, false, false, nullptr) == nullptr);

    // a name too long for the table
    const std::string longName(kept::kNameMost + 1, 'n');
    CHECK(kept::namedEvent(longName.c_str(), false, false, true, &made) == nullptr);

    // a mapping: zeroed when made, the same memory and size after
    size_t have = 0;
    auto* m = static_cast<unsigned char*>(kept::namedMapping("kero-map", 100, &made, &have));
    CHECK(m && made && have >= 100 && m[0] == 0 && m[99] == 0);
    if (m) std::memset(m, 7, 100);
    auto* again = static_cast<unsigned char*>(kept::namedMapping("kero-map", 4000, &made, &have));
    CHECK(again == m && !made && have >= 100 && have < 4000 && again && again[50] == 7);

    // variables: set, cleared (hiding the real one), set again
    char* value = nullptr;
    size_t size = 0;
    CHECK(!kept::getVar("KERO_KEPT", &value, &size));
    CHECK(kept::setVar("KERO_KEPT", "one") && kept::getVar("kero_kept", &value, &size));
    CHECK(value && size == 3 && std::strcmp(value, "one") == 0);
    std::free(value);
    CHECK(kept::setVar("KERO_KEPT", nullptr) && kept::getVar("KERO_KEPT", &value, &size) && value == nullptr);
    RESULT();
}
