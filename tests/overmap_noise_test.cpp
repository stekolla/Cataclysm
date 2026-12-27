#include "catch/catch.hpp"
#include "coordinates.h"
#include "game_constants.h"
#include "overmap/overmap_noise.h"

#include <cmath>
#include <fstream>
#include <string>

static void export_raw_noise(
    const std::string& filename, const om_noise::om_noise_layer& noise, int width, int height) {
    std::ofstream testfile;
    testfile.open(filename, std::ofstream::trunc);
    testfile << "P2" << '\n';
    testfile << width << " " << height << '\n';
    testfile << "255" << '\n';

    for (int x = 0; x < width; x++) {
        for (int y = 0; y < height; y++) {
            testfile << static_cast<int>(noise.noise_at({x, y}) * 255) << " ";
        }
        testfile << '\n';
    }

    testfile.close();
}

static void export_interpreted_noise(
    const std::string& filename, const om_noise::om_noise_layer& noise, int width, int height,
    float threshold) {
    std::ofstream testfile;
    testfile.open(filename, std::ofstream::trunc);
    testfile << "P2" << '\n';
    testfile << width << " " << height << '\n';
    testfile << "255" << '\n';

    for (int x = 0; x < width; x++) {
        for (int y = 0; y < height; y++) {
            if (noise.noise_at({x, y}) > threshold) {
                testfile << 255 << " ";
            } else {
                testfile << 0 << " ";
            }
        }
        testfile << '\n';
    }

    testfile.close();
}

TEST_CASE("om_noise_layer_forest_export", "[integration][.]") {
    const om_noise::om_noise_layer_forest f(point_abs_omt(), 1920237457);
    export_raw_noise("forest-map-raw.pgm", f, OMAPX, OMAPY);
}

TEST_CASE("om_noise_layer_floodplain_export", "[integration][.]") {
    const om_noise::om_noise_layer_floodplain f(point_abs_omt(), 1920237457);
    export_raw_noise("floodplain-map-raw.pgm", f, OMAPX, OMAPY);
}

TEST_CASE("om_noise_layer_lake_export", "[integration][.]") {
    const om_noise::om_noise_layer_lake f(point_abs_omt(), 1920237457);
    export_raw_noise("lake-map-raw.pgm", f, OMAPX * 5, OMAPY * 5);
    export_interpreted_noise("lake-map-interp.pgm", f, OMAPX * 5, OMAPY * 5, 0.25);
}

TEST_CASE("lake_threshold_preserves_exact_classification", "[unit][overmap][regional_roads]") {
    const om_noise::om_noise_layer_lake lake(point_abs_omt{-180, -360}, 102);
    for (const auto p :
         {point_om_omt{-1, 70}, point_om_omt{0, 0}, point_om_omt{57, 29}, point_om_omt{109, 103},
          point_om_omt{180, 179}}) {
        const double exact = lake.noise_at(p);
        CHECK(lake.above(p, 0.25) == (exact > 0.25));
        CHECK_FALSE(lake.above(p, exact));
        CHECK(lake.above(p, std::nextafter(exact, -1.0)));
    }
}
