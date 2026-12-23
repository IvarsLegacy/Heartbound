#pragma once
// Skyrim 1.7 beta build only: alandtse's CommonLibSSE-NG ships spdlog on std::format, without fmt.
#include <format>
namespace fmt { using std::format; }
