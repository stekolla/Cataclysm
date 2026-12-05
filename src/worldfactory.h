#pragma once

#include "pimpl.h"
#include "type_id.h"
#include "world.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

class JsonObject;
class mod_manager;

class worldfactory {
public:
    worldfactory();
    ~worldfactory();

    // Configure a new game without writing its metadata until character creation succeeds.
    auto make_new_world() -> WORLDINFO*;
    auto make_new_world(const std::string& seed) -> WORLDINFO*;
    // Used by the test and data validation runners.
    auto make_new_world(const std::vector<mod_id>& mods) -> WORLDINFO*;
    auto get_world(const std::string& name) -> WORLDINFO*;
    auto has_world(const std::string& name) const -> bool;

    void set_active_world(WORLDINFO* world);
    void init();

    std::unique_ptr<world> active_world;
    auto all_worldnames() const -> std::vector<std::string>;

    std::string last_world_name;
    std::string last_character_name;
    void save_last_world_info();

    auto get_mod_manager() -> mod_manager&;
    auto delete_world(const std::string& name) -> bool;
    auto delete_save(WORLDINFO& info, const save_t& save) -> bool;
    void show_active_world_mods(const std::vector<mod_id>& world_mods);

private:
    std::map<std::string, std::unique_ptr<WORLDINFO>> all_worlds;

    void load_last_world_info();
    auto add_world(std::unique_ptr<WORLDINFO> info) -> WORLDINFO*;
    pimpl<mod_manager> mman;
};

void load_world_option(const JsonObject& jo);
void load_external_option(const JsonObject& jo);

extern std::unique_ptr<worldfactory> world_generator;
