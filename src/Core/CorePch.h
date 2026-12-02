#pragma once

// Core sources include "pch.h". In the normal WinUI build that header pulls in
// XAML and generated page headers. The test project defines VICTORY_CORE_TEST,
// so pch.h redirects here instead: only Win32 and the C++ standard library,
// which is all the tested core modules need.
#ifdef VICTORY_CORE_TEST

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <winver.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#endif
