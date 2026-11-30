#pragma once

#include "coordinates.h"
#include "type_id.h"

class game;
class monster;

/// Place a monster using the specified game's placement rules; return nullptr on failure.
auto place_critter_at(game& session, const mtype_id& id, const tripoint_bub_ms& pos) -> monster*;
