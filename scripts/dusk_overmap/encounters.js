// Each encounter leaves the original terrain visible around the scene.
{
    function disturbedGround(color = "#44343a") {
        weatheredGround(16, 18, 14, 12, ["#67544042", "#3b303995", color + "c9"]);
    }

    function fallen(x, y, coat, facing = 1) {
        oval(x, y + 2, 7, 4, "#1b1921c0");
        poly(ink, x - 7 * facing, y - 3, x - 1 * facing, y - 4, x + 5 * facing, y - 2,
            x + 7 * facing, y + 1, x + 3 * facing, y + 3, x - 6 * facing, y + 2);
        line(x - 5 * facing, y - 2, x, y - 1, coat, 2);
        line(x - 5 * facing, y + 1, x, y + 1, coat);
        oval(x + 4 * facing, y, 2, 2, "#bc967e");
        dash(x + 4 * facing - 1, y - 1, 2, "#dfbb98");
    }

    function supplyCase(x, y, fill, highlight) {
        r(x + 2, y + 3, 12, 8, "#201f28be");
        panel(x, y, 12, 8, fill, highlight, ink);
        dash(x + 3, y + 5, 6, slate);
        dash(x + 5, y + 4, 2, bone);
    }

    discovery("mx_collegekids", () => {
        disturbedGround("#554437");
        poly(ink, 3, 19, 10, 5, 21, 8, 24, 19);
        poly("#d29a55", 5, 18, 10, 7, 17, 18);
        poly("#9c5040", 10, 7, 20, 9, 22, 18, 17, 18);
        trail(bone, 5, 18, 10, 7, 17, 18);
        poly(deep, 8, 18, 11, 11, 14, 18);
        fallen(20, 24, "#677b90", -1);
        oval(6, 24, 3, 2, "#302934");
        dash(5, 23, 2, "#8db3aa");
    });

    discovery("mx_drugdeal", () => {
        disturbedGround();
        fallen(9, 10, "#73586c");
        fallen(22, 24, "#774f49", -1);
        panel(9, 11, 14, 10, "#453745", "#aa7b6a", ink);
        r(10, 16, 12, 4, "#26353f");
        for (const [x, y] of [[11, 14], [16, 15], [13, 18], [20, 18]]) {
            r(x, y, 4, 3, ink);
            dash(x, y, 3, "#e8dac8");
            dash(x + 1, y + 1, 2, "#a8969e");
        }
    });

    discovery("mx_military", () => {
        disturbedGround("#4d503c");
        fallen(11, 11, "#7f8652");
        fallen(21, 23, "#6e7961", -1);
        supplyCase(10, 13, "#596746", "#a7ac7b");
        r(14, 14, 1, 4, gold);
        dash(12, 15, 5, gold);
        oval(24, 9, 5, 3, ink);
        oval(24, 8, 4, 3, "#738365");
        dash(21, 8, 4, "#abb584");
        dash(20, 10, 8, deep);
    });

    discovery("mx_science", () => {
        disturbedGround("#3d444a");
        fallen(11, 13, "#c4c5bd");
        fallen(21, 23, "#9aaeb0", -1);
        supplyCase(12, 12, "#4b6370", "#bcd7d5");
        for (const [x, color] of [[15, teal], [19, "#d18ebf"], [23, "#9fc083"]]) {
            r(x - 1, 7, 4, 10, ink);
            r(x, 9, 2, 7, cold);
            r(x, 12, 2, 4, color);
            dash(x, 8, 2, silver);
        }
    });

    discovery("mx_survivor", () => {
        disturbedGround("#503b36");
        fallen(11, 12, "#a3654c");
        fallen(21, 24, "#687866", -1);
        panel(11, 11, 10, 13, "#8d634c", "#c79462", ink);
        tile(13, 13, 6, 4, "#ab8058");
        r(13, 17, 2, 5, "#55433b");
        r(17, 17, 2, 5, "#55433b");
        dash(15, 18, 2, gold);
        panel(22, 10, 5, 9, "#637d80", "#9ab9b7", ink);
    });

    discovery("mx_corpses", () => {
        disturbedGround("#45373c");
        fallen(10, 9, "#96908c");
        fallen(21, 16, "#7d9296", -1);
        fallen(11, 24, "#9b756b");
        dash(6, 11, 5, "#d1b4a1");
        dash(19, 18, 5, "#b3c7c4");
        dash(7, 25, 3, "#bfa59a");
    });

    discovery("mx_crawler", () => {
        disturbedGround("#4b303a");
        trail("#6a394699", 6, 23, 12, 20, 19, 20, 25, 12);
        trail("#a452537f", 7, 23, 14, 20, 20, 19, 24, 14);
        fallen(12, 22, "#a8867f", -1);
        fallen(20, 12, "#9b777d");
        for (const [x, y] of [[7, 15], [10, 17], [17, 9], [20, 25], [25, 21]]) {
            dash(x, y, 3, "#b75b5d");
        }
    });

    discovery("mx_casings", () => {
        disturbedGround("#4b4242");
        for (const [x, y] of [[9, 9], [20, 9], [15, 16], [23, 19], [9, 23], [17, 25]]) {
            trail(ink, x - 3, y + 2, x - 1, y + 3, x + 3, y - 1, x + 2, y - 3, x - 3, y + 2);
            line(x - 2, y + 1, x + 2, y - 3, "#ac734b", 2);
            line(x - 1, y + 1, x + 2, y - 2, gold);
            dash(x - 2, y + 2, 2, "#f2d3a3");
        }
    });

    discovery("mx_looters", () => {
        disturbedGround("#54483c");
        supplyCase(6, 18, "#83634f", "#bc9c74");
        poly(ink, 4, 18, 6, 11, 19, 12, 18, 18);
        poly("#604e42", 6, 16, 7, 12, 17, 13, 16, 17);
        r(8, 14, 3, 3, "#dab979");
        r(12, 14, 4, 2, "#92b4a2");
        oval(23, 20, 5, 4, "#20252c");
        poly(ink, 18, 20, 20, 12, 25, 11, 29, 19, 26, 26, 21, 26);
        line(22, 15, 25, 21, "#78576c", 4);
        oval(23, 11, 3, 3, "#bc947c");
        line(25, 17, 29, 14, silver, 2);
        dash(27, 13, 4, cold);
    });

    discovery("mx_grave", () => {
        weatheredGround(16, 19, 12, 10, ["#7464494f", "#6a5439b5", "#815c42"]);
        oval(16, 22, 9, 4, "#533e36");
        oval(16, 21, 8, 3, "#a47950");
        r(10, 11, 13, 8, ink);
        oval(16, 11, 6, 5, ink);
        r(11, 11, 10, 7, "#8a9490");
        oval(16, 11, 5, 4, "#b6bbb0");
        dash(13, 12, 7, cold);
        dash(14, 15, 5, slate);
        for (const [x, y] of [[10, 23], [12, 25], [22, 21]]) dash(x, y, 2, "#cc8767");
    });
}
