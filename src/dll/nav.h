// The current world's navigation, built in the background when a world starts (bot_contracts.md).
#pragma once
#include <windows.h>
#undef near // windows.h defines near/far as nothing
#undef far
#include "nav/shogonav.h"
#include <memory>

using SbNav = shogo::Navigation;

void sb_nav_world_started(const char *name, float run_scale = 1); // "Worlds\Multi\OF_NIGHT.dat"; null drops the current world
std::shared_ptr<const SbNav> sb_nav();       // null until it is ready
