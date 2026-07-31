// Copyright (c) 2026 Samuel Naranjo <snaranjohoyos@gmail.com>
// SPDX-License-Identifier: MIT

#include "pch.h"

#include <sdk/componentversion.h>

DECLARE_COMPONENT_VERSION(
    "Library Visualizer",
    "0.2.27",
    "A scalable, artwork-led Media Library browser for foobar2000.\n\n"
    "Created by Samuel Naranjo <snaranjohoyos@gmail.com>.\n"
    "Built with the foobar2000 SDK.");

VALIDATE_COMPONENT_FILENAME("foo_library_visualizer.dll");
FOOBAR2000_IMPLEMENT_CFG_VAR_DOWNGRADE;
