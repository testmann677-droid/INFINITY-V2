#pragma once
#include <string>

namespace app {
// Runs the built-in check suites in baseDir (a temp folder). Returns number of failed checks.
int RunSelfTest(const std::string& baseDir);
}
