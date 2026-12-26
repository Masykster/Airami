#pragma once

// Loads local credentials from airami_config.h when present; falls back to
// airami_config.example.h so CI / clean builds succeed without secrets.
// Named airami_config.h (not config.h) to avoid colliding with ESP-IDF SDK headers.
#if __has_include("airami_config.h")
#include "airami_config.h"
#else
#include "airami_config.example.h"
#endif

// Safe defaults so existing local airami_config.h files keep building without voice keys.
#ifndef VOICE_ENABLED
#define VOICE_ENABLED false
#endif
#ifndef VOICE_HOST
#define VOICE_HOST ""
#endif
#ifndef VOICE_PORT
#define VOICE_PORT 8765
#endif
#ifndef VOICE_TOKEN
#define VOICE_TOKEN ""
#endif
#ifndef VOICE_MAX_RECORD_MS
#define VOICE_MAX_RECORD_MS 10000
#endif
