#pragma once

// Loads local credentials from airami_config.h when present; falls back to
// airami_config.example.h so CI / clean builds succeed without secrets.
// Named airami_config.h (not config.h) to avoid colliding with ESP-IDF SDK headers.
#if __has_include("airami_config.h")
#include "airami_config.h"
#else
#include "airami_config.example.h"
#endif
