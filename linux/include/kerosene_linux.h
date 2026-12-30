/**
 * included before every kerosene source on linux (-include)
 *
 * every system header kerosene uses and the vicehook sdk are read first, as linux headers. then _WIN32, _WIN64 and
 * _MSC_VER are defined, so kerosene's own code takes the paths of its windows game build, which the stand-ins in
 * linux/include and linux/src give it. a system header read after this would see them, so the list must hold every
 * one kerosene includes (tests/linux/headers.test.py checks it)
 */
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <cfloat>
#include <charconv>
#include <chrono>
#include <climits>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cwchar>
#include <cwctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include <x86intrin.h>

#include <vicehook/main.h>

#include "kero/fiber.h"

// kerosene's scripts, kept track of for GetCurrentFiber (kero/fiber.h)
#define scriptRegister(module, main) ::kero::fiber::add(module, main)
#define scriptWait(ms) ::kero::fiber::wait(ms)

// what upstream keeps for this build alone: pengvin's keys and names
#define KEROSENE_LINUX 1

#define _WIN32 1
#define _WIN64 1
#define _MSC_VER 1940
