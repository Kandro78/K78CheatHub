// Force-included (/FI) into every Kenshi.Cheats.dll source: KenshiLib's own API (DebugLog, AddHook, ...) is defined in
// shims.cpp, not imported from KenshiLib.dll, so KLIB_EXPORT must be empty before any KenshiLib header sets it.
#pragma once
#include <Defines.h>
#undef KLIB_EXPORT
#define KLIB_EXPORT
#ifndef TRAINER
#define TRAINER
#endif
