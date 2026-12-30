#pragma once

#include <string>
#include <vector>

class Character;
class input_context;
class inventory_entry;

namespace inventory_browser {
auto carried_entries(Character& who) -> std::vector<inventory_entry>;
auto make_context() -> input_context;
auto shortcut(input_context& context, char key) -> std::string;
} // namespace inventory_browser
