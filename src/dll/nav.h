// The current world's collision, read in the background when a world starts (bot_contracts.md).
#pragma once
#include "nav/shogoworld.h"
#undef near // windows.h defines near/far as nothing
#undef far
#include "nav/collision.h"
#include <memory>

struct SbNav {
	shogo::World data;
	OpenBlood2::CollisionWorld collision;
};

void sb_nav_world_started(const char *name); // "Worlds\Multi\OF_NIGHT.dat"; null drops the current world
std::shared_ptr<const SbNav> sb_nav();       // null until it is ready
