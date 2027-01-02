{
    // Use structural terrain from the authored layout. Furniture and nested
    // rooms stay off the overmap, leaving only public room names as cues.
    const roomSigns = [
        [/hospital|clinic/, teal, ["  #  ", "  #  ", "#####", "  #  ", "  #  "]],
        [/housing|living bays|suites|barracks|habitation|residential zone/, gold, ["#    ", "##   ", "#####", "#####", "#   #"]],
        [/armory|police station|jail|security zone/, amber, ["#####", "# # #", "# # #", " ### ", "  #  "]],
        [/motor pool|maintenance|maint\. bay|robotics|light industry/, silver, ["#   #", " ### ", "  #  ", "  #  ", "  #  "]],
        [/utilities/, teal, ["   ##", "  ## ", " ####", " ##  ", "##   "]],
        [/school|library|offices|courthouse|conference room/, silver, ["## ##", "## ##", "## ##", " ### ", "  #  "]],
        [/cafeteria|kitchen/, gold, ["# # #", "### #", " #  #", " #  #", " #  #"]],
        [/control|communications|labs|mainframe|research zone/, teal, [" # # ", "#####", " # # ", "#####", " # # "]],
        [/quartermasters|cargo zone/, amber, ["#####", "# # #", "#####", "#   #", "#####"]],
        [/entrance|visitor center|subway access/, silver, ["#####", "#   #", "# # #", "# # #", "#   #"]],
        [/gym/, teal, ["#   #", "#   #", "#####", "#   #", "#   #"]],
    ];

    function facilityFootprint(layout, style, sign) {
        base("#242f3b", 18);
        // Sample pixel centers to keep rotated seams the same width. Use only
        // structural materials, never furniture, contents or hidden stairs.
        const { cells, lookup, fill } = layout;
        const { floor, trim } = style;
        const sample = (n) => Math.floor(((n + 0.5) * 24) / 32);
        for (let y = 0; y < 32; y++) {
            for (let x = 0; x < 32; x++) {
                const cell = cells[sample(y)][sample(x)];
                if (style.walls) {
                    if (cell === style.rock) continue;
                    const color = style.walls.includes(cell) ? trim
                        : "<>".includes(cell) ? amber : style.details[cell];
                    r(x, y, 1, 1, color ?? floor);
                    continue;
                }
                let material = lookup[cell] ?? fill;
                while (Array.isArray(material)) material = material[0];
                if (material === "t_rock" || material === "t_open_air") continue;
                const color = /wall|bars$|column$|reinforced_glass|railing/.test(material) ? trim
                    : /^t_(?:sewage$|water_)/.test(material) ? "#386b69"
                    : material === "t_sewage_pipe" ? "#678b88"
                    : material === "t_pavement_y" ? "#c0ad7b"
                    : material === "t_pavement" ? "#323d4a"
                    : material === "t_metal_floor" ? "#526575"
                    : material === "t_rock_floor" ? "#3b4750"
                    : material === "t_railroad_track" ? "#836b55"
                    : floor;
                r(x, y, 1, 1, color);
            }
        }
        if (!sign) return;
        const [, color, glyph] = sign;
        let anchor;
        let closest = Infinity;
        for (let y = 4; y <= 27; y++) {
            for (let x = 4; x <= 27; x++) {
                const distance = (x - 15.5) ** 2 + (y - 15.5) ** 2;
                if (distance >= closest) continue;
                const area = grid.slice(y - 3, y + 4).flatMap((row) => row.slice(x - 3, x + 4));
                if (area.some((pixel) => pixel !== floor)) continue;
                closest = distance;
                anchor = { x, y };
            }
        }
        if (!anchor) return uprightFrames([]);
        return uprightFrames([{
            ...anchor,
            draw(x, y) {
                oval(x, y, 4, 4, "#152736");
                stamp(glyph, x - 2, y - 2, { "#": color });
            },
        }]);
    }

    const vaultStyle = { floor: "#434f58", trim: "#748791" };
    const cellarStyles = [
        [/^(?:mansion_|p_resort_)/, "#514544", "#b28a68"],
        [/^(?:prison_1_b_|mil_blacksite_zm1_)/, "#394746", "#829285"],
        [/^(?:haz_sar_b_|airliner_.*_-1$)/, "#414754", "#bf8d57"],
        [/^(?:railroad_station_under_|mall_a_.*basement|retirement_community_park_b_)/, "#405260", "#779ca0"],
        [/^(?:robofachq_|lab_[12]x|lab_res_|lab_health_|lab_maintenance_|lab_security_|underground_lab_central_|microlab_generic|microlab_portal_security|microlab_distorted_hallway)/, "#374d59", "#7b9caa"],
        [/^(?:lodge_basement_|retirement_community_b_|cathedral_b_|hotel_tower_b_|loffice_tower_|urban_)/, "#414b5b", "#8995a6"],
    ];
    const labStyle = {
        rock: "-",
        walls: "|AIRW",
        floor: "#425463",
        trim: "#829baa",
        details: { "+": "#849ba6", "=": "#849ba6", G: "#525e64" },
    };
    const militaryStyle = {
        rock: "@",
        walls: "/",
        floor: "#48525b",
        trim: "#778585",
        details: { i: "#6f8e8d" },
    };

    for (const [key, layout] of lowerLevels) {
        let style, sign;
        if (key.startsWith("mil_base_tunnels_")) style = militaryStyle;
        else if (key.startsWith("central_lab_") && layout.palettes.includes("central_lab_palette"))
            style = labStyle;
        else if (/^necropolis_[bcd]_/.test(key)) {
            style = vaultStyle;
            const name = names[key].toLowerCase();
            if (name.startsWith("vault - ")) sign = roomSigns.find(([pattern]) => pattern.test(name));
        } else {
            const match = cellarStyles.find(([pattern]) => pattern.test(key));
            if (!match || key.includes("_hidden") || key === "urban_subway") continue;
            if (/^(?:robofachq_|lab_|urban_)/.test(key))
                sign = roomSigns.find(([pattern]) => pattern.test(names[key].toLowerCase()));
            style = { floor: match[1], trim: match[2] };
        }
        const keys = [key];
        // The hidden prison shares its public silhouette with the ordinary one.
        if (/^prison_1_b_[789]$/.test(key))
            keys.push(key + (key.endsWith("8") ? "_hidden_lab_stairs" : "_hidden"));
        replaceArt(keys, () => facilityFootprint(layout, style, sign), {
            rotates: !terrain[key].includes("NO_ROTATE"), directional: Boolean(sign),
        });
    }
}
