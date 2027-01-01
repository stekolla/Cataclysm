#include "distraction_manager.h"

#include "cata_utility.h"
#include "debug.h"
#include "fstream_utils.h"
#include "json.h"
#include "path_info.h"
#include "translations.h"
#include "ui/settings_list.h"

#include <fstream>
#include <string>

namespace io {
template <> std::string enum_to_string<distraction_type>(distraction_type data) {
    switch (data) {
            // *INDENT-OFF*
        case distraction_type::alert:
            return "Alert";
        case distraction_type::noise:
            return "Noise";
        case distraction_type::pain:
            return "Pain";
        case distraction_type::attacked:
            return "Attacked";
        case distraction_type::hostile_spotted_far:
            return "Hostile Far";
        case distraction_type::hostile_spotted_near:
            return "Hostile Near";
        case distraction_type::talked_to:
            return "Talk";
        case distraction_type::asthma:
            return "Asthma";
        case distraction_type::weather_change:
            return "Weather Change";
            // *INDENT-ON*
        case distraction_type::num_distraction_type:
            break;
    }
    debugmsg("Invalid distraction_type");
    abort();
}
} // namespace io

namespace distraction_manager {

static const std::map<distraction_type, std::pair<std::string, std::string>> distraction_desc = {
    {distraction_type::noise,
     {translate_marker("Noise"), translate_marker("Interrupts you if you hear a noise.")}},
    {distraction_type::pain,
     {translate_marker("Pain"), translate_marker("Interrupts you if you feel pain.")}},
    {distraction_type::attacked,
     {translate_marker("Attacked"), translate_marker("Interrupts you if you are hurt.")}},
    {distraction_type::hostile_spotted_far,
     {translate_marker("Hostile Spotted"),
      translate_marker("Interrupts you if you see an enemy.")}},
    {distraction_type::hostile_spotted_near,
     {translate_marker("Hostile Dangerously Close"),
      translate_marker("Interrupts you if an enemy comes within 5 squares.")}},
    {distraction_type::talked_to,
     {translate_marker("Conversation"),
      translate_marker("Interrupts you if someone starts a conversation.")}},
    {distraction_type::asthma,
     {translate_marker("Asthma"),
      translate_marker("Interrupts you if you have an asthma attack.")}},
    {distraction_type::weather_change,
     {translate_marker("Weather change"),
      translate_marker("Interrupts you if the weather becomes dangerous.")}}};

void distraction_manager_gui::show() {
    auto menu = settings_list(
        _("Distractions"), "DISTRACTION_MANAGER",
        {.max_width = 64, .label_percent = 65, .description_rows = 2});
    for (const auto& [type, info] : distraction_desc) {
        // The saved flag means "ignore", while the control enables interruptions.
        auto& ignored = distractions[type];
        menu.add_row(
            {_(info.first.c_str()),
             settings_list::boolean{
                 [&ignored] { return !ignored; }, [&ignored](bool enabled) { ignored = !enabled; }},
             [&info] { return _(info.second.c_str()); }});
    }
    menu.run();
    save();
}

bool distraction_manager_gui::is_ignored(distraction_type& distract) {
    // If it doesn't exist it'll create one with a null/false value which works fine for us.
    return distractions[distract];
}

bool distraction_manager_gui::save() {
    auto file = PATH_INFO::distraction();

    return write_to_file(
        file,
        [&](std::ostream& fout) {
            JsonOut jout(fout, true);
            distraction_manager_gui::serialize(jout);
        },
        _("distraction manager configuration"));
}

void distraction_manager_gui::load() {
    distractions.clear();
    for (int i = 0; i < static_cast<int>(distraction_type::num_distraction_type); ++i) {
        distractions.emplace(static_cast<distraction_type>(i), false);
    }

    std::ifstream distr;
    std::string file = PATH_INFO::distraction();

    distr.open(file.c_str(), std::ifstream::in | std::ifstream::binary);

    if (distr.good()) {
        try {
            JsonIn jsin(distr);
            deserialize(jsin);
        } catch (const JsonError& e) {
            debugmsg("Error while loading distraction manager settings: %s", e.what());
        }
    }

    distr.close();
}

void distraction_manager_gui::serialize(JsonOut& json) const {
    json.start_array();

    for (auto& elem : distractions) {
        json.start_object();

        json.member("Distraction Type", io::enum_to_string<distraction_type>(elem.first));
        json.member("Bool", elem.second);

        json.end_object();
    }

    json.end_array();
}

void distraction_manager_gui::deserialize(JsonIn& jsin) {
    jsin.start_array();
    while (!jsin.end_array()) {
        JsonObject jo = jsin.get_object();

        if (!jo.has_string("Distraction Type")) { continue; }

        const distraction_type type_id = jo.get_enum_value<distraction_type>("Distraction Type");
        const bool boolean = jo.get_bool("Bool");

        distractions[type_id] = boolean;
    }
}

} // namespace distraction_manager

distraction_manager::distraction_manager_gui& get_distraction_manager() {
    static distraction_manager::distraction_manager_gui staticSettings;
    return staticSettings;
}
