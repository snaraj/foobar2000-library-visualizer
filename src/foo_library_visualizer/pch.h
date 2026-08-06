// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#pragma once

#include "../shared/artwork_cache_policy.h"
#include "../shared/album_art_backdrop_policy.h"
#include "../shared/library_artwork_size_policy.h"
#include "../shared/component_identity.h"
#include "../shared/library_configuration.h"
#include "../shared/library_configuration_codec.h"
#include "../shared/library_background_policy.h"
#include "../shared/library_drilldown_policy.h"
#include "../shared/library_layout_policy.h"
#include "../shared/library_mosaic_policy.h"
#include "../shared/library_paint_policy.h"
#include "../shared/library_projection_model.h"
#include "../shared/library_model.h"
#include "../shared/library_numeric_policy.h"
#include "../shared/library_types.h"
#include "../shared/render_mode_state.h"
#include "../shared/resource_policy.h"
#include "../shared/virtualization_policy.h"

#include "artwork_cache_runtime.h"
#include "album_art_backdrop_runtime.h"
#include "background_raster_cache.h"
#include "library_runtime_model.h"

#include <Windows.h>
#include <helpers/foobar2000+atl.h>
#include <sdk/image.h>
#include <sdk/library_callbacks.h>
#include <sdk/threadPool.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <gdiplus.h>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
