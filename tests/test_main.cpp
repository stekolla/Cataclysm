#ifdef _GLIBCXX_DEBUG
// Workaround to allow randomly ordered tests.  See
// https://github.com/catchorg/Catch2/issues/1384
// https://stackoverflow.com/questions/22915325/avoiding-self-assignment-in-stdshuffle/23691322
// https://gcc.gnu.org/bugzilla/show_bug.cgi?id=85828
#    include <iosfwd> // Any cheap-to-include stdlib header
#    ifdef __GLIBCXX__
#        include <debug/macros.h> // IWYU pragma: keep

#        undef __glibcxx_check_self_move_assign
#        define __glibcxx_check_self_move_assign(x)
#    endif // __GLIBCXX__
#endif     // _GLIBCXX_DEBUG

#ifdef CATA_CATCH_PCH
#    undef TWOBLUECUBES_SINGLE_INCLUDE_CATCH_HPP_INCLUDED
#    define CATCH_CONFIG_IMPL_ONLY
#endif
#define CATCH_CONFIG_RUNNER
#include "../src/cata_locale.h"
#include "../src/map/map.h"
#include "../src/overmap/overmap.h"
#include "../src/overmap/overmapbuffer.h"
#include "action_time_scale.h"
#include "avatar.h"
#include "calendar.h"
#include "catch/catch.hpp"
#include "color.h"
#include "coordinates.h"
#include "debug.h"
#include "distribution_grid.h"
#include "filesystem.h"
#include "game.h"
#include "game/active_world.h"
#include "game/reality_bubble_config.h"
#include "game/savegame_format.h"
#include "init.h"
#include "init_content.h"
#include "json.h"
#include "loading_ui.h"
#include "mod_manager.h"
#include "options.h"
#include "output.h"
#include "overmap/overmap_special.h"
#include "path_info.h"
#include "profession.h"
#include "rng.h"
#include "scenario.h"
#include "string_formatter.h"
#include "string_utils.h"
#include "test_performance.h"
#include "type_id.h"
#include "weather/weather.h"
#include "worldfactory.h"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#if defined(CATA_SDL)
#    if !defined(SDL_MAIN_HANDLED)
#        if defined(__clang__)
#            pragma clang diagnostic push
#            pragma clang diagnostic ignored "-Wunused-macros"
#        endif
#        define SDL_MAIN_HANDLED
#        if defined(__clang__)
#            pragma clang diagnostic pop
#        endif
#    endif
#    include "compute/gpu_platform.h"
#    include "platform/sdl_video.h"
#    include "preload_config.h"

#    include <SDL3/SDL.h>
#endif

/// Verifies that the production definition loader finalizes without creating a playable world.
TEST_CASE("game_data_loads_and_finalizes", "[data]") {
    CHECK(init::is_data_loaded());
    CHECK_FALSE(world_generator->active_world);
    CHECK(std::filesystem::is_empty(PATH_INFO::savedir()));
}

using test_performance::operation;
using test_performance::sample_memory;
using test_performance::scope;

namespace {
std::ofstream case_report;
}

using name_value_pair_t = std::pair<std::string, std::string>;
using option_overrides_t = std::vector<name_value_pair_t>;

#if defined(CATA_SDL)
namespace {

bool s_sdl_platform_initialized = false;

auto test_compute_accel() -> preload_config::compute_accel {
#    if defined(__EMSCRIPTEN__)
    return preload_config::compute_accel::cpu;
#    else
    auto const* const env_accel = std::getenv("CATA_TEST_COMPUTE_ACCELERATION");
    if (env_accel != nullptr && env_accel[0] != '\0') {
        return preload_config::compute_accel_from_string(env_accel);
    }

    if (get_options().has_option("COMPUTE_ACCELERATION")) {
        const auto accel = preload_config::compute_accel_from_string(
            get_options().get_option("COMPUTE_ACCELERATION").getValue());
        if (accel != preload_config::compute_accel::auto_select) { return accel; }
    }

    return preload_config::compute_accel::gpu_software;
#    endif
}

auto init_test_sdl_gpu() -> void {
    use_offscreen_video_driver_for_headless_sdl();

    if (!SDL_Init(SDL_InitFlags{SDL_INIT_VIDEO})) {
        throw std::runtime_error(string_format("SDL_Init failed: %s", SDL_GetError()));
    }
    s_sdl_platform_initialized = true;

    preload_config::load();
    const auto accel = test_compute_accel();
    preload_config::set_compute_accel(accel);

    cata_gpu::init();
    if (cata_gpu::get_device() == nullptr && accel != preload_config::compute_accel::cpu) {
        throw std::runtime_error(
            "SDL_GPU test initialization failed; install or enable the requested GPU compute "
            "backend, or set CATA_TEST_COMPUTE_ACCELERATION=cpu for CPU compute tests");
    }
}

auto shutdown_test_sdl_gpu() -> void {
    cata_gpu::shutdown();
    if (s_sdl_platform_initialized) {
        SDL_Quit();
        s_sdl_platform_initialized = false;
    }
}

} // namespace
#endif

// If tag is found as a prefix of any argument in arg_vec, the argument is
// removed from arg_vec and the argument suffix after tag is returned.
// Otherwise, an empty string is returned and arg_vec is unchanged.
static auto extract_argument(std::vector<const char*>& arg_vec, const std::string& tag)
    -> std::string {
    std::string arg_rest;
    for (auto iter = arg_vec.begin(); iter != arg_vec.end(); iter++) {
        if (strncmp(*iter, tag.c_str(), tag.length()) == 0) {
            arg_rest = std::string(&(*iter)[tag.length()]);
            arg_vec.erase(iter);
            break;
        }
    }
    return arg_rest;
}

static auto extract_mod_selection(std::vector<const char*>& arg_vec) -> std::vector<mod_id> {
    std::string mod_string = extract_argument(arg_vec, "--mods=");

    std::vector<std::string> mod_names = string_split(mod_string, ',');
    std::vector<mod_id> ret;
    for (const std::string& mod_name : mod_names) {
        if (!mod_name.empty()) { ret.emplace_back(mod_name); }
    }
    // Always load test data mod
    ret.emplace_back("test_data");

    return ret;
}

static void init_global_game_state(
    const std::vector<mod_id>& mods, option_overrides_t& option_overrides,
    const std::string& user_dir, bool data_only) {
    {
        const scope measure(operation::filesystem_setup);
        if (!remove_tree(user_dir)) {
            assert(!"Unable to remove user_dir directory.  Check permissions.");
        }
        if (!assure_dir_exist(user_dir)) {
            assert(!"Unable to make user_dir directory.  Check permissions.");
        }

        PATH_INFO::init_base_path("");
        PATH_INFO::init_user_dir(user_dir);
        PATH_INFO::set_standard_filenames();
        PATH_INFO::set_config_dir(PATH_INFO::user_dir() + "config/");

        const auto test_data = std::filesystem::path("tests/data/TEST_DATA");
        if (!std::filesystem::is_regular_file(test_data / "modinfo.json")) {
            throw std::runtime_error("Missing test fixture pack: " + test_data.string());
        }
        const auto test_mod = std::filesystem::path(PATH_INFO::user_moddir()) / "TEST_DATA";
        std::filesystem::create_directories(test_mod);
        for (const auto& entry : std::filesystem::recursive_directory_iterator(test_data)) {
            const auto destination = test_mod / entry.path().lexically_relative(test_data);
            if (entry.is_directory()) {
                std::filesystem::create_directories(destination);
            } else if (!entry.is_regular_file()
                       || !copy_file(entry.path().string(), destination.string())) {
                throw std::runtime_error("Could not copy test fixture: " + entry.path().string());
            }
        }

        if (!assure_dir_exist(PATH_INFO::config_dir())) {
            assert(!"Unable to make config directory.  Check permissions.");
        }

        if (!assure_dir_exist(PATH_INFO::savedir())) {
            assert(!"Unable to make save directory.  Check permissions.");
        }
    }

    if (!init_locale()) { DebugLog(DL::Error, DC::Main) << "Failed to initialize process locale."; }

    get_options().init();
    get_options().load();

    if (!data_only) {
        // Keep game setup and save reloads aligned with the integration fixture's initial bubble.
        get_options().get_option("REALITY_BUBBLE_SIZE").setValue(g_reality_bubble_size);
    }

    // Apply command-line option overrides for test suite execution.
    if (!option_overrides.empty()) {
        for (const name_value_pair_t& option : option_overrides) {
            if (get_options().has_option(option.first)) {
                options_manager::cOpt& opt = get_options().get_option(option.first);
                opt.setValue(option.second);
            }
        }
    }

#if defined(CATA_SDL)
    if (!data_only) { init_test_sdl_gpu(); }
#endif
    init_colors();

    g = std::make_unique<game>();
    g->new_game = true;
    g->load_static_data();
    sample_memory("static_game_data_loaded");

    if (data_only) {
        loading_ui ui(false);
        const auto start = std::chrono::steady_clock::now();
        {
            const scope measure(operation::data_load);
            init::load_content_packs(ui, mods);
        }
        sample_memory("definitions_finalized");
        cata_printf(
            "Data load and finalization: %.3f seconds (no world or map)\n",
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
        return;
    }

    {
        const scope measure(operation::world_creation);
        world_generator->set_active_world(nullptr);
        world_generator->init();
        WORLDINFO* test_world = world_generator->make_new_world(mods);
        assert(test_world != nullptr);
        world_generator->set_active_world(test_world);
        assert(world_generator->active_world != nullptr);
    }

    sample_memory("world_created");

    calendar::set_eternal_season(get_option<bool>("ETERNAL_SEASON"));
    calendar::set_season_length(get_option<int>("SEASON_LENGTH"));

    loading_ui ui(false);
    {
        const scope measure(operation::data_load);
        init::load_world_modfiles(ui, get_active_world(), SAVE_ARTIFACTS);
    }

    sample_memory("definitions_finalized");

    ::get_avatar() = avatar();
    ::get_avatar().name = "Test Avatar";
    g->scen = scenario::generic();
    ::get_avatar().prof = profession::generic();
    ::get_avatar().str_max = 8;
    ::get_avatar().dex_max = 8;
    ::get_avatar().int_max = 8;
    ::get_avatar().per_max = 8;
    ::get_avatar().set_body();
    ::get_avatar().recalc_hp();
    ::get_avatar().reset_stats();

    sample_memory("avatar_initialized");

    reality_bubble::init_from_options();
    ::get_player_map().resize(g_mapsize);
    sample_memory("initial_map_allocated");
    disable_mapgen = true;

    {
        const scope measure(operation::initial_map);
        ::get_player_map().load(::get_player_map().get_abs_sub(), false);
    }

    sample_memory("initial_map_loaded");
    get_weather().update_weather();
}

// Checks if any of the flags are in container, removes them all
static auto check_remove_flags(
    std::vector<const char*>& cont, const std::vector<const char*>& flags) -> bool {
    bool has_any = false;
    auto iter = flags.begin();
    while (iter != flags.end()) {
        auto found = std::find_if(cont.begin(), cont.end(), [iter](const char* c) {
            return strcmp(c, *iter) == 0;
        });
        if (found == cont.end()) {
            iter++;
        } else {
            cont.erase(found);
            has_any = true;
        }
    }

    return has_any;
}

// Split s on separator sep, returning parts as a pair. Returns empty string as
// second value if no separator found.
static auto split_pair(const std::string& s, const char sep) -> name_value_pair_t {
    const size_t pos = s.find(sep);
    if (pos != std::string::npos) {
        return name_value_pair_t(s.substr(0, pos), s.substr(pos + 1));
    } else {
        return name_value_pair_t(s, "");
    }
}

static auto extract_option_overrides(std::vector<const char*>& arg_vec) -> option_overrides_t {
    option_overrides_t ret;
    std::string option_overrides_string = extract_argument(arg_vec, "--option_overrides=");
    if (option_overrides_string.empty()) { return ret; }
    const char delim = ',';
    const char sep = ':';
    size_t i = 0;
    size_t pos = option_overrides_string.find(delim);
    while (pos != std::string::npos) {
        std::string part = option_overrides_string.substr(i, pos);
        ret.emplace_back(split_pair(part, sep));
        i = ++pos;
        pos = option_overrides_string.find(delim, pos);
    }
    // Handle last part
    const std::string part = option_overrides_string.substr(i);
    ret.emplace_back(split_pair(part, sep));
    return ret;
}

static auto extract_user_dir(std::vector<const char*>& arg_vec) -> std::string {
    std::string option_user_dir = extract_argument(arg_vec, "--user-dir=");
    if (option_user_dir.empty()) { return "./test_user_dir/"; }
    if (!option_user_dir.ends_with("/")) { option_user_dir += "/"; }
    return option_user_dir;
}

struct CataListener: Catch::TestEventListenerBase {
    using TestEventListenerBase::TestEventListenerBase;

    void sectionStarting(Catch::SectionInfo const& sectionInfo) override {
        TestEventListenerBase::sectionStarting(sectionInfo);
        // Initialize the cata RNG with the Catch seed for reproducible tests
        rng_set_engine_seed(m_config->rngSeed());
        // Catch starts the root section once per run through a test case, one run per leaf section.
        if (sectionInfo.lineInfo == currentTestCaseInfo->lineInfo) {
            // A wait at TIME_ACTION_SCALE below 100 leaves a tick length above 1 for the next test
            action_time_scale::set_calendar_turns_this_tick(1);
            ++root_sections;
        }
    }

    auto assertionEnded(Catch::AssertionStats const& assertionStats) -> bool override {
#ifdef BACKTRACE
        Catch::AssertionResult const& result = assertionStats.assertionResult;

        if (result.getResultType() == Catch::ResultWas::FatalErrorCondition) {
            // We are in a signal handler for a fatal error condition, so print a
            // backtrace
            stream << "Stack trace at fatal error:\n";
            debug_write_backtrace(stream);
        }
#endif

        return TestEventListenerBase::assertionEnded(assertionStats);
    }

    auto testCaseStarting(Catch::TestCaseInfo const& info) -> void override {
        TestEventListenerBase::testCaseStarting(info);
        if (case_report.is_open()) {
            case_started = std::chrono::steady_clock::now();
            root_sections = 0;
        }
        error_seen_before_case = debug_has_error_been_observed();
        sample_memory("before_case", info.name);
    }

    /// Names the test case that failed or logged the first error, so CI can report it.
    auto testCaseEnded(Catch::TestCaseStats const& stats) -> void override {
        const auto error_logged = !error_seen_before_case && debug_has_error_been_observed();
        const auto assertion_failed = stats.totals.assertions.failed > 0;
        if (assertion_failed || error_logged) {
            cata_printf("Failed test case: %s (%s)\n", stats.testInfo.name.c_str(),
                        assertion_failed ? "assertion failed" : "error logged");
        }
        if (case_report.is_open()) {
            const std::chrono::duration<double> elapsed =
                std::chrono::steady_clock::now() - case_started;
            JsonOut json(case_report);
            json.start_object();
            json.member("name", stats.testInfo.name);
            auto tags = stats.testInfo.tags;
            std::erase(tags, std::string("cata-internal-test-selection"));
            json.member("tags", tags);
            json.member("seconds", elapsed.count());
            json.member("root_sections", root_sections);
            json.member("assertions", stats.totals.assertions.total());
            json.member(
                "result",
                assertion_failed || error_logged ? "failed"
                : stats.totals.testCases.failedButOk
                    ? "allowed_failure"
                    : "passed");
            json.end_object();
            case_report << std::endl;
        }
        sample_memory("after_case", stats.testInfo.name);
        TestEventListenerBase::testCaseEnded(stats);
    }

    bool error_seen_before_case = false;
    unsigned root_sections = 0;
    std::chrono::steady_clock::time_point case_started;
};

CATCH_REGISTER_LISTENER(CataListener)

static auto run_tests(std::vector<const char*> arg_vec) -> int {
    Catch::Session session;
    session.configData().showDurations = Catch::ShowDurations::Always;

    const auto discovery_path = extract_argument(arg_vec, "--test-discovery=");
    const auto manifest_path = extract_argument(arg_vec, "--test-manifest=");
    const auto unit_tests = check_remove_flags(arg_vec, {"--unit-tests"});
    const auto data_tests = check_remove_flags(arg_vec, {"--data-tests"});
    const auto integration_tests = check_remove_flags(arg_vec, {"--integration-tests"});
    const auto wasm_tests = check_remove_flags(arg_vec, {"--wasm-tests"});
    if (static_cast<int>(unit_tests) + data_tests + integration_tests + wasm_tests > 1) {
        return EXIT_FAILURE;
    }

    std::vector<mod_id> mods = extract_mod_selection(arg_vec);
    mod_id def_core_mod_id = mod_management::get_default_core_content_pack();
    if (std::find(mods.begin(), mods.end(), def_core_mod_id) == mods.end()) {
        mods.insert(mods.begin(), def_core_mod_id); // @todo move unit test items to core
    }

    option_overrides_t option_overrides_for_test_suite = extract_option_overrides(arg_vec);

    const bool dont_save = check_remove_flags(arg_vec, {"-D", "--drop-world"});

    std::string user_dir = extract_user_dir(arg_vec);

#if defined(CATA_SDL)
    std::string gpu_backend_override = extract_argument(arg_vec, "--gpu-backend=");
    if (!gpu_backend_override.empty()) {
        preload_config::set_gpu_backend_override(gpu_backend_override);
    }
#endif

    std::string error_fmt = extract_argument(arg_vec, "--error-format=");
    if (error_fmt == "github-action") {
        error_log_format = error_log_format_t::github_action;
    } else if (error_fmt == "human-readable" || error_fmt.empty()) {
        error_log_format = error_log_format_t::human_readable;
    } else {
        printf("Unknown format %s", error_fmt.c_str());
        return EXIT_FAILURE;
    }

    // Note: this must not be invoked before all DDA-specific flags are stripped from arg_vec!
    int result = session.applyCommandLine(arg_vec.size(), arg_vec.data());
    if (result != 0 || session.configData().showHelp) {
        cata_printf("Cataclysm-specific options:\n");
        cata_printf(
            "  --unit-tests                 Run isolated tests without loading game data.\n"
            "  --data-tests                 Load game data without initializing a world or map.\n");
        cata_printf(
            "  --mods=<mod1,mod2,…>         Loads the list of mods before executing "
            "tests.\n");
        cata_printf(
            "  --user-dir=<dir>             Set user dir (where test world will be "
            "created).\n");
        cata_printf(
            "                               Don't use any existing folder you care "
            "about,\n");
        cata_printf("                               all contents will be erased!\n");
        cata_printf("  -D, --drop-world             Don't save the world on test failure.\n");
        cata_printf("  --option_overrides=n:v[,…]   Name-value pairs of game options for tests.\n");
        cata_printf("                               (overrides config/options.json values)\n");
#if defined(CATA_SDL)
        cata_printf("  --gpu-backend=<driver>       Override SDL_GPU backend for diagnostics.\n");
#endif
        cata_printf(
            "  --error-format=<value>       Format of error messages.  Possible values "
            "are:\n");
        cata_printf("                                   human-readable (default)\n");
        cata_printf("                                   github-action\n");
        return result;
    }

    const auto& cases = Catch::getRegistryHub().getTestCaseRegistry().getAllTests();
    std::string classification_errors;
    for (const auto& test : cases) {
        const auto primary_count = std::ranges::count_if(test.lcaseTags, [](const auto& tag) {
            return tag == "unit" || tag == "data" || tag == "integration" || tag == "wasm";
        });
        if (primary_count != 1) {
            classification_errors += string_format(
                "  %s:%zu: %s (%s primary classification)\n", test.lineInfo.file,
                test.lineInfo.line, test.name, primary_count == 0 ? "missing" : "multiple");
        }
    }
    if (!classification_errors.empty()) {
        cata_print_stderr(
            "Each test must have exactly one primary classification: [unit], [data], "
            "[integration], or [wasm].\n"
            + classification_errors);
        return EXIT_FAILURE;
    }

    if (unit_tests || data_tests || integration_tests || wasm_tests || !discovery_path.empty()
        || !manifest_path.empty()) {
        const char* eligibility =
            unit_tests   ? "[unit]~[data]~[slow]~[wasm]~[.]"
            : data_tests ? "[data]~[unit]~[slow]~[wasm]~[.]"
            : wasm_tests ? "[wasm]~[unit]~[data]"
            : integration_tests
                ? "[integration]~[unit]~[data]~[slow]~[wasm]~[.]"
                : "";
        auto config_data = session.configData();
        config_data.testsOrTags = {eligibility};
        const Catch::Config suite(config_data);
        const auto& requested = session.config().testSpec();
        if (!requested.getInvalidArgs().empty()
            || (!session.configData().testsOrTags.empty() && !requested.hasFilters())) {
            cata_print_stderr("Invalid Catch2 test specification.\n");
            return EXIT_FAILURE;
        }
        std::unordered_set<std::string> manifest;
        if (!manifest_path.empty()) {
            std::ifstream input(manifest_path, std::ios::binary);
            std::string name;
            while (std::getline(input, name, '\0')) {
                if (input.eof() || !manifest.insert(name).second) {
                    cata_print_stderr("Invalid test manifest.\n");
                    return EXIT_FAILURE;
                }
            }
            if (input.bad() || manifest.empty()) {
                cata_print_stderr("Could not read test manifest.\n");
                return EXIT_FAILURE;
            }
        }

        std::unordered_set<std::string> names;
        for (const auto& test : cases) {
            if ((suite.testSpec().hasFilters() && !Catch::matchTest(test, suite.testSpec(), suite))
                || (requested.hasFilters()
                        ? !Catch::matchTest(test, requested, session.config())
                        : eligibility[0] == '\0' && test.isHidden())
                || (!manifest_path.empty() && !manifest.contains(test.name))) {
                continue;
            }
            names.insert(test.name);
        }
        if (names.empty() || (!manifest_path.empty() && names != manifest)) {
            cata_print_stderr("No tests matched or the manifest includes ineligible tests.\n");
            return EXIT_FAILURE;
        }
        if (!discovery_path.empty()) {
            std::ofstream output(discovery_path, std::ios::binary);
            JsonOut json(output);
            json.start_array();
            for (const auto& test : cases) {
                if (names.contains(test.name)) { json.write(test.name); }
            }
            json.end_array();
            output.close();
            return output ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (config_data.listTestNamesOnly) {
            for (const auto& test : cases) {
                if (names.contains(test.name)) { cata_printf("%s\n", test.name.c_str()); }
            }
            return EXIT_SUCCESS;
        }
        if (requested.hasFilters() || !manifest_path.empty()) {
            // Apply an internal selection tag to Catch's sorted cache, as Catch does for
            // filename tags. Passing names back through TestSpec would interpret wildcards.
            constexpr char selection_tag[] = "cata-internal-test-selection";
            auto& sorted = const_cast<std::vector<Catch::TestCase>&>(
                Catch::getAllTestCasesSorted(session.config()));
            for (auto& test : sorted) {
                auto tags = test.tags;
                if (std::ranges::find(test.lcaseTags, selection_tag) != test.lcaseTags.end()) {
                    cata_print_stderr("Reserved internal test tag is already in use.\n");
                    return EXIT_FAILURE;
                }
                if (names.contains(test.name)) {
                    tags.emplace_back(selection_tag);
                    Catch::setTags(test, tags);
                }
            }
            config_data.testsOrTags = {"[cata-internal-test-selection]"};
        }
        session.useConfigData(config_data);
    }

    if (session.configData().listTags || session.configData().listTests
        || session.configData().listTestNamesOnly || session.configData().listReporters) {
        return session.run();
    }

    test_mode = true;

    setupDebug(DebugOutput::std_err);

    // Set the seed for mapgen (the seed will also be reset before each test)
    const unsigned int seed = session.config().rngSeed();
    if (seed) {
        rng_set_engine_seed(seed);

        // If the run is terminated due to a crash during initialization, we won't
        // see the seed unless it's printed out in advance, so do that here.
        printf("Randomness seeded to: %u\n", seed);
    }
    DebugLog(DL::Info, DC::Main) << "Randomness seeded to: " << seed;

    if (unit_tests) {
        const auto start = std::chrono::steady_clock::now();
        {
            const scope measure(operation::execution);
            result = session.run();
        }
        cata_printf(
            "Selected tests: %.3f seconds (no game initialization)\n",
            std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
        return debug_has_error_been_observed() ? EXIT_FAILURE : result;
    }

    bool game_session_discarded = false;
    auto _on_out_of_scope = on_out_of_scope([&]() {
        const scope measure(operation::cleanup);
        sample_memory("before_process_cleanup");
#if defined(CATA_SDL)
        shutdown_test_sdl_gpu();
#endif
        g.reset();
        sample_memory("game_destroyed");
        if (!game_session_discarded) { DynamicDataLoader::get_instance().unload_data(); }
        sample_memory("after_process_cleanup");
    });
    const auto init_started = std::chrono::steady_clock::now();
    try {
        const scope measure(operation::initialization);
        init_global_game_state(mods, option_overrides_for_test_suite, user_dir, data_tests);
    } catch (const std::exception& err) {
        cata_print_stderr(string_format("Terminated: %s\n", err.what()));
        cata_print_stderr(
            "Make sure that you're in the correct working directory and your data "
            "isn't corrupted.\n");
        return EXIT_FAILURE;
    }

    cata_printf(
        "Test initialization: %.3f seconds\n",
        std::chrono::duration<double>(std::chrono::steady_clock::now() - init_started).count());
    bool error_during_initialization = debug_has_error_been_observed();

    const auto start = std::chrono::system_clock::now();
    std::time_t start_time = std::chrono::system_clock::to_time_t(start);
    // Leading newline in case there were debug messages during
    // initialization.
    cata_printf("\nStarting the actual test at %s", std::ctime(&start_time));
    {
        const scope measure(operation::execution);
        result = session.run();
    }
    const auto end = std::chrono::system_clock::now();
    std::time_t end_time = std::chrono::system_clock::to_time_t(end);

    if (!data_tests) {
        const scope measure(operation::cleanup);
        sample_memory("before_world_cleanup");
        auto world_name = world_generator->active_world->info->world_name;
        // Release world-owned buffers before unloading the definitions they reference.
        g->discard_game_session();
        game_session_discarded = true;
        sample_memory("game_session_discarded");
        if (result == 0 || dont_save) {
            const scope deletion(operation::world_deletion);
            if (!world_generator->delete_world(world_name)) { result = 1; }
        } else {
            cata_printf("Test world \"%s\" left for inspection.\n", world_name.c_str());
        }
        sample_memory("after_world_cleanup");
    }

    std::chrono::duration<double> elapsed_seconds = end - start;
    cata_printf("Ended test at %sThe test took %.3f seconds\n", std::ctime(&end_time),
                elapsed_seconds.count());

    if (seed) {
        // Also print the seed at the end so it can be easily found
        DebugLog(DL::Info, DC::Main) << "Randomness seeded to: " << seed;
    }

    if (error_during_initialization) {
        cata_printf("\nTreating result as failure due to error logged during initialization.\n");
        cata_printf("Randomness seeded to: %u\n", seed);
        return 1;
    }

    if (debug_has_error_been_observed()) {
        cata_printf("\nTreating result as failure due to error logged during tests.\n");
        cata_printf("Randomness seeded to: %u\n", seed);
        return 1;
    }

    cata_printf("\n");

    return result;
}

auto main(int argc, const char* argv[]) -> int {
    std::vector<const char*> args(argv, argv + argc);
    const bool detailed_memory = check_remove_flags(args, {"--profile-memory"});
    test_performance::enabled = check_remove_flags(args, {"--profile-tests"}) || detailed_memory;
    const auto report_path = extract_argument(args, "--test-report=");
    if (!report_path.empty()) {
        case_report.open(report_path);
        if (!case_report) {
            cata_print_stderr("Could not open the test report.\n");
            return EXIT_FAILURE;
        }
    }

    if (test_performance::enabled && case_report.is_open()) {
        test_performance::start_memory_profile(case_report, detailed_memory);
    }

    int result;
    {
        const scope measure(operation::total);
        result = run_tests(std::move(args));
    }
    if (test_performance::enabled) {
        test_performance::write_summary(case_report.is_open() ? &case_report : nullptr);
    }
    if (case_report.is_open()) {
        case_report.close();
        if (!case_report) {
            cata_print_stderr("Could not finish writing the test report.\n");
            return EXIT_FAILURE;
        }
    }
    return result;
}
