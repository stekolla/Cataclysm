#include "runtime_handlers.h"

#include "debug.h"
#include "game.h"
#include "init.h"
#include "ui/text_grid.h"

[[noreturn]]
void exit_handler(int status) {
    DynamicDataLoader::get_instance().unload_data();
    deinitDebug();
    g.reset();
    game_ui::shutdown();
    exit(status);
}
