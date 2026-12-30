#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

inline const std::string kChildTypeIdColumn = "child_type_id";
inline const std::string kDefaultInstrumentTypeColumn = "cutter_type";

inline std::string normalizeInstrumentTypeBinding(std::string value)
{
    const auto isSpace = [](unsigned char ch) { return std::isspace(ch) != 0; };
    value.erase(value.begin(),
                std::find_if(value.begin(),
                             value.end(),
                             [&](char ch) { return !isSpace(static_cast<unsigned char>(ch)); }));
    value.erase(std::find_if(value.rbegin(),
                             value.rend(),
                             [&](char ch) { return !isSpace(static_cast<unsigned char>(ch)); })
                    .base(),
                value.end());

    for (char &ch : value)
    {
        const unsigned char uc = static_cast<unsigned char>(ch);
        if (uc <= 0x7F)
        {
            ch = static_cast<char>(std::tolower(uc));
        }
    }
    return value;
}

struct ChildTableSpec
{
    std::string parent;
    std::vector<std::string> exclude;
};

struct InstrumentVirtualChildSpec
{
    int nodeId = 0;
    std::string tableName;
    std::vector<std::string> exclude;
    std::vector<std::string> typeBindings;
};

struct InstrumentCatalogSpec
{
    int baseNodeId = 0;
    std::string baseTable;
    std::string imagesTable;
    std::string imageFkColumn;
    std::string objectType;
    std::string schema = "public";
    bool supportsSoftDelete = true;
    std::vector<InstrumentVirtualChildSpec> virtualChildren;
    std::unordered_map<std::string, std::vector<std::string>> enumAllowlist;
    std::string typeColumn = kDefaultInstrumentTypeColumn;
};

/*
Центральное описание family инструментальных catalog-таблиц.

Как добавить новый инструментальный каталог:
1. Создать физическую catalog-таблицу и её таблицу изображений в SQL-миграциях.
2. Добавить сюда новый InstrumentCatalogSpec:
   - baseNodeId: id базовой logical table для клиента;
   - baseTable: физическая таблица каталога;
   - imagesTable: таблица image-slots;
   - imageFkColumn: FK из imagesTable в catalog;
   - objectType: тип для global_object_registry;
   - schema: обычно "public";
   - supportsSoftDelete: есть ли is_deleted/deleted_at;
   - virtualChildren: logical children этой базы.
   - enumAllowlist: допустимые enum-like текстовые значения по колонкам (например typeColumn/mounting_type).
   - typeColumn: имя доменного discriminator-поля (например cutter_type/drill_type).
3. Для каждого virtual child указать:
   - nodeId: id logical table для клиента;
   - tableName: logical table name;
   - exclude: какие колонки скрываем у ребёнка;
   - typeBindings: какие значения доменного type-поля из typeColumn должны маппиться в этого ребёнка
     при вставке в base table.
4. Больше не добавляйте вручную записи в planner/executor registries для instrument family:
   add/update/delete берут конфигурацию из этого spec.
*/
inline const std::vector<InstrumentCatalogSpec> kInstrumentCatalogSpecs = {
    {
        1,
        "milling_tool_catalog",
        "milling_tool_images",
        "tool_id",
        "milling_tool",
        "public",
        true,
        {
            {
                1001,
                "end_mills_catalog",
                {},
                {"end_mill", "Концевые", "концевые", "Концевая", "концевая"},
            },
            {
                1002,
                "ball_end_mills_catalog",
                {},
                {"ball_end_mill", "Шаровые", "шаровые", "Шаровая", "шаровая"},
            },
            {
                1003,
                "corner_radius_end_mills_catalog",
                {},
                {"corner_radius_end_mill", "Радиусные", "радиусные", "Радиусная", "радиусная"},
            },
            {
                1004,
                "face_mills_catalog",
                {"neck_diameter_mm", "neck_length_mm"},
                {"face_mill", "Торцевые", "торцевые", "Торцевая", "торцевая"},
            },
            {
                1005,
                "chamfer_mills_catalog",
                {},
                {"chamfer_mill", "Фасочные", "фасочные", "Фасочная", "фасочная"},
            },
            // {
            //     1006,
            //     "slot_mills_catalog",
            //     {},
            //     {"slot_mill", "Пазовые", "пазовые", "Пазовая", "пазовая"},
            // },
            // {
            //     1007,
            //     "taper_mills_catalog",
            //     {},
            //     {"taper_mill", "Конические", "конические", "Коническая", "коническая"},
            // },
        },
        {
            {"cutter_type",
             {
                 "end_mill",
                 "ball_end_mill",
                 "corner_radius_end_mill",
                 "face_mill",
                 "slot_mill",
                 "chamfer_mill",
                 "taper_mill",
             }},
            {"tool_construction", {"solid", "indexable"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
    },
    {
        2,
        "special_milling_tool_catalog",
        "special_milling_tool_images",
        "tool_id",
        "special_milling_tool",
        "public",
        true,
        {
            {
                2001,
                "disc_mills_catalog",
                {
                    "barrel_radius_mm",
                    "effective_radius_mm",
                    "profile_height_mm",
                    "contact_width_mm",
                    "head_diameter_mm",
                    "neck_diameter_mm",
                    "neck_length_mm",
                    "reach_length_mm",
                    "undercut_depth_mm",
                },
                {"disc_mill", "Дисковые", "дисковые", "Дисковая", "дисковая"},
            },
            {
                2002,
                "barrel_mills_catalog",
                {
                    "arbor_hole_diameter_mm",
                    "hub_diameter_mm",
                    "head_diameter_mm",
                    "reach_length_mm",
                    "undercut_depth_mm",
                    "cutting_width_mm",
                },
                {"barrel_mill", "Бочковые", "бочковые", "Бочковая", "бочковая"},
            },
            {
                2003,
                "mushroom_mills_catalog",
                {
                    "arbor_hole_diameter_mm",
                    "hub_diameter_mm",
                    "barrel_radius_mm",
                    "effective_radius_mm",
                    "profile_height_mm",
                    "contact_width_mm",
                },
                {"mushroom_mill", "Грибковые", "грибковые", "Грибковая", "грибковая"},
            },
            {
                2004,
                "t_slot_mills_catalog",
                {
                    "arbor_hole_diameter_mm",
                    "hub_diameter_mm",
                    "barrel_radius_mm",
                    "effective_radius_mm",
                    "profile_height_mm",
                    "contact_width_mm",
                },
                {"t_slot_mill", "t-slot", "Т-пазовые", "т-пазовые", "Т-пазовая", "т-пазовая"},
            },
            {
                2005,
                "woodruff_mills_catalog",
                {
                    "arbor_hole_diameter_mm",
                    "hub_diameter_mm",
                    "barrel_radius_mm",
                    "effective_radius_mm",
                    "profile_height_mm",
                    "contact_width_mm",
                },
                {"woodruff_mill", "woodruff", "Шпоночные", "шпоночные", "Шпоночная", "шпоночная"},
            },
            {
                2006,
                "lollipop_mills_catalog",
                {
                    "arbor_hole_diameter_mm",
                    "hub_diameter_mm",
                    "barrel_radius_mm",
                    "effective_radius_mm",
                    "profile_height_mm",
                    "contact_width_mm",
                    "cutting_width_mm",
                    "undercut_depth_mm",
                },
                {"lollipop_mill", "lollipop", "Леденцовые", "леденцовые", "Леденцовая", "леденцовая"},
            },
        },
        {
            {"cutter_type",
             {
                 "disc_mill",
                 "barrel_mill",
                 "mushroom_mill",
                 "t_slot_mill",
                 "woodruff_mill",
                 "lollipop_mill",
             }},
            {"tool_construction", {"solid", "indexable"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
    },
    {
        7,
        "drilling_tool_catalog",
        "drilling_tool_images",
        "tool_id",
        "drilling_tool",
        "public",
        true,
        {
            {
                3001,
                "twist_drills_catalog",
                {
                    "pilot_diameter_mm",
                    "pilot_length_mm",
                    "countersink_angle_deg",
                    "min_diameter_mm",
                    "step_increment_mm",
                    "step_count",
                },
                {"twist_drill", "twist", "Спиральные", "спиральные", "Спиральное", "спиральное"},
            },
            {
                3002,
                "spot_drills_catalog",
                {"neck_diameter_mm", "neck_length_mm",
                    "pilot_diameter_mm",
                    "pilot_length_mm",
                    "countersink_angle_deg",
                    "min_diameter_mm",
                    "step_increment_mm",
                    "step_count",
                },
                {"spot_drill", "spotting_drill", "spot", "Засверловочные", "засверловочные", "Засверловочное", "засверловочное"},
            },
            {
                3003,
                "center_drills_catalog",
                {"neck_diameter_mm", "neck_length_mm",
                    "min_diameter_mm",
                    "step_increment_mm",
                    "step_count",
                },
                {"center_drill", "centre_drill", "center", "centre", "Центровочные", "центровочные", "Центровочное", "центровочное"},
            },
            {
                3004,
                "step_drills_catalog",
                {"neck_diameter_mm", "neck_length_mm",
                    "pilot_diameter_mm",
                    "pilot_length_mm",
                    "countersink_angle_deg",
                },
                {"step_drill", "step", "Ступенчатые", "ступенчатые", "Ступенчатое", "ступенчатое"},
            },
            {
                3005,
                "gun_drills_catalog",
                {"neck_diameter_mm", "neck_length_mm",
                    "pilot_diameter_mm",
                    "pilot_length_mm",
                    "countersink_angle_deg",
                    "min_diameter_mm",
                    "step_increment_mm",
                    "step_count",
                },
                {"gun_drill", "gundrill", "gun", "Пушечные", "пушечные", "Пушечное", "пушечное", "Ружейные", "ружейные", "Ружейное", "ружейное"},
            },
        },
        {
            {"drill_type",
             {
                 "twist_drill",
                 "spot_drill",
                 "center_drill",
                 "step_drill",
                 "gun_drill",
             }},
            {"tool_construction", {"solid", "indexable"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
        "drill_type",
    },
    {
        8,
        "reamer_tool_catalog",
        "reamer_tool_images",
        "tool_id",
        "reamer_tool",
        "public",
        true,
        {
            {
                4001,
                "machine_reamers_catalog",
                {},
                {"machine_reamer", "Machine Reamers", "machine reamers", "Machine Reamer", "machine reamer", "Машинные", "машинные", "Машинная", "машинная"},
            },
            {
                4002,
                "hand_reamers_catalog",
                {},
                {"hand_reamer", "Hand Reamers", "hand reamers", "Hand Reamer", "hand reamer", "Ручные", "ручные", "Ручная", "ручная"},
            },
        },
        {
            {"reamer_type", {"machine_reamer", "hand_reamer"}},
            {"reamer_profile", {"straight", "taper"}},
            {"flute_type", {"straight", "spiral"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
        "reamer_type",
    },
    {
        9,
        "countersink_tool_catalog",
        "countersink_tool_images",
        "tool_id",
        "countersink_tool",
        "public",
        true,
        {
            {
                5001,
                "conical_countersinks_catalog",
                {},
                {"conical_countersink", "Conical Countersinks", "conical countersinks", "Conical Countersink", "conical countersink", "Конические", "конические", "Коническая", "коническая"},
            },
            {
                5002,
                "piloted_countersinks_catalog",
                {},
                {"piloted_countersink", "Piloted Countersinks", "piloted countersinks", "Piloted Countersink", "piloted countersink", "С направляющей", "с направляющей"},
            },
            {
                5003,
                "back_countersinks_catalog",
                {},
                {"back_countersink", "Back Countersinks", "back countersinks", "Back Countersink", "back countersink", "Обратные", "обратные", "Обратная", "обратная"},
            },
        },
        {
            {"countersink_type", {"conical_countersink", "piloted_countersink", "back_countersink"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
        "countersink_type",
    },
    {
        10,
        "counterbore_tool_catalog",
        "counterbore_tool_images",
        "tool_id",
        "counterbore_tool",
        "public",
        true,
        {},
        {
            {"counterbore_type", {"counterbore", "piloted_counterbore"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
        "counterbore_type",
    },
    {
        11,
        "tap_tool_catalog",
        "tap_tool_images",
        "tool_id",
        "tap_tool",
        "public",
        true,
        {
            {
                7001,
                "blind_hole_taps_catalog",
                {},
                {"blind", "Blind", "blind hole", "Blind Hole", "Для глухих", "для глухих"},
            },
            {
                7002,
                "through_hole_taps_catalog",
                {},
                {"through", "Through", "through hole", "Through Hole", "Для сквозных", "для сквозных"},
            },
            {
                7003,
                "universal_taps_catalog",
                {},
                {"universal", "Universal", "Универсальные", "универсальные", "Универсальная", "универсальная"},
            },
        },
        {
            {"tap_type", {"cutting_tap", "forming_tap"}},
            {"thread_standard_family", {"metric", "inch_un", "pipe_g", "pipe_rc", "npt"}},
            {"hole_type", {"blind", "through", "universal"}},
            {"thread_form", {"straight", "taper"}},
            {"thread_direction", {"right", "left"}},
            {"flute_type", {"straight", "spiral", "spiral_point", "none"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
        "hole_type",
    },
    {
        12,
        "turning_holder_catalog",
        "turning_holder_images",
        "tool_id",
        "turning_holder",
        "public",
        true,
        {
            {
                8001,
                "external_turning_holders_catalog",
                {
                    "bar_diameter_mm",
                    "min_bore_diameter_mm",
                    "max_reach_mm",
                    "cutting_width_mm",
                    "max_cut_depth_mm",
                    "holder_head_width_mm",
                    "internal_external",
                },
                {"external_turning_holder",
                 "external_turning",
                 "external",
                 "External Turning Holders",
                 "external turning holders",
                 "External Turning Holder",
                 "external turning holder",
                 "Наружные",
                 "наружные",
                 "Наружный",
                 "наружный"},
            },
            {
                8002,
                "boring_bars_catalog",
                {
                    "shank_height_mm",
                    "shank_width_mm",
                    "cutting_width_mm",
                    "max_cut_depth_mm",
                    "holder_head_width_mm",
                    "internal_external",
                },
                {"boring_bar",
                 "boring",
                 "Boring Bars",
                 "boring bars",
                 "Boring Bar",
                 "boring bar",
                 "Расточные",
                 "расточные",
                 "Расточная",
                 "расточная"},
            },
            {
                8003,
                "grooving_holders_catalog",
                {},
                {"grooving_holder",
                 "grooving",
                 "groove",
                 "Grooving Holders",
                 "grooving holders",
                 "Grooving Holder",
                 "grooving holder",
                 "Канавочные",
                 "канавочные",
                 "Канавочная",
                 "канавочная"},
            },
            {
                8004,
                "parting_holders_catalog",
                {},
                {"parting_holder",
                 "parting",
                 "cutoff",
                 "cut_off",
                 "Parting Holders",
                 "parting holders",
                 "Parting Holder",
                 "parting holder",
                 "Отрезные",
                 "отрезные",
                 "Отрезная",
                 "отрезная"},
            },
            {
                8005,
                "threading_holders_catalog",
                {
                    "cutting_width_mm",
                    "max_cut_depth_mm",
                    "holder_head_width_mm",
                },
                {"threading_holder",
                 "threading",
                 "thread_holder",
                 "Threading Holders",
                 "threading holders",
                 "Threading Holder",
                 "threading holder",
                 "Резьбовые",
                 "резьбовые",
                 "Резьбовая",
                 "резьбовая"},
            },
            {
                8006,
                "profiling_holders_catalog",
                {
                    "cutting_width_mm",
                    "max_cut_depth_mm",
                    "holder_head_width_mm",
                },
                {"profiling_holder",
                 "profiling",
                 "profile",
                 "Profiling Holders",
                 "profiling holders",
                 "Profiling Holder",
                 "profiling holder",
                 "Профильные",
                 "профильные",
                 "Профильная",
                 "профильная"},
            },
        },
        {
            {"holder_type",
             {
                 "external_turning_holder",
                 "boring_bar",
                 "grooving_holder",
                 "parting_holder",
                 "threading_holder",
                 "profiling_holder",
             }},
            {"mounting_type", {"square_shank", "cylindrical_shank", "capto", "vdi", "hsk_t", "modular"}},
            {"clamping_system", {"top_clamp", "lever_lock", "screw_clamp", "pin_lock", "wedge_clamp", "cartridge"}},
            {"hand", {"right", "left", "neutral"}},
            {"internal_external", {"external", "internal"}},
        },
        "holder_type",
    },
    {
        21,
        "spindle_tool_holder_catalog",
        "spindle_tool_holder_images",
        "tool_id",
        "spindle_tool_holder",
        "public",
        true,
        {
            {
                21001,
                "er_collet_chucks_catalog",
                {
                    "torque_capacity_nm",
                    "anti_pullout",
                    "set_screw_count",
                },
                {
                    "er_collet_chuck",
                    "ER Collet Chucks",
                    "er collet chucks",
                    "ER Collet Chuck",
                    "er collet chuck",
                    "ER-патроны",
                    "er-патроны",
                    "ER патроны",
                    "er патроны",
                    "ER цанговые патроны",
                    "er цанговые патроны",
                    "ER цанговый патрон",
                    "er цанговый патрон",
                },
            },
            {
                21002,
                "power_chucks_catalog",
                {
                    "collet_series",
                    "nut_type",
                    "sealing_capable",
                    "slim_design",
                    "set_screw_count",
                },
                {
                    "power_chuck",
                    "Power Chucks",
                    "power chucks",
                    "Power Chuck",
                    "power chuck",
                    "Силовые патроны",
                    "силовые патроны",
                    "Силовой патрон",
                    "силовой патрон",
                },
            },
            {
                21003,
                "hydraulic_chucks_catalog",
                {
                    "collet_series",
                    "nut_type",
                    "sealing_capable",
                    "torque_capacity_nm",
                    "anti_pullout",
                    "set_screw_count",
                },
                {
                    "hydraulic_chuck",
                    "Hydraulic Chucks",
                    "hydraulic chucks",
                    "Hydraulic Chuck",
                    "hydraulic chuck",
                    "Гидропатроны",
                    "гидропатроны",
                    "Гидропатрон",
                    "гидропатрон",
                },
            },
            {
                21004,
                "shrink_fit_holders_catalog",
                {
                    "collet_series",
                    "nut_type",
                    "sealing_capable",
                    "torque_capacity_nm",
                    "anti_pullout",
                    "set_screw_count",
                },
                {
                    "shrink_fit_holder",
                    "Shrink Fit Holders",
                    "shrink fit holders",
                    "Shrink Fit Holder",
                    "shrink fit holder",
                    "Термопатроны",
                    "термопатроны",
                    "Термопатрон",
                    "термопатрон",
                },
            },
            {
                21005,
                "weldon_holders_catalog",
                {
                    "collet_series",
                    "nut_type",
                    "sealing_capable",
                    "torque_capacity_nm",
                    "slim_design",
                },
                {
                    "weldon_holder",
                    "Weldon Holders",
                    "weldon holders",
                    "Weldon Holder",
                    "weldon holder",
                    "Weldon",
                    "weldon",
                    "Weldon оправки",
                    "weldon оправки",
                    "Weldon оправка",
                    "weldon оправка",
                },
            },
        },
        {
            {"holder_type",
             {
                 "er_collet_chuck",
                 "power_chuck",
                 "hydraulic_chuck",
                 "shrink_fit_holder",
                 "weldon_holder",
             }},
        },
        "holder_type",
    },
    {
        22,
        "spindle_collet_catalog",
        "spindle_collet_images",
        "tool_id",
        "spindle_collet",
        "public",
        true,
        {
            {
                22001,
                "er_collets_catalog",
                {
                    "sealing_capable",
                    "tap_square_size_mm",
                },
                {
                    "er_collet",
                    "ER Collets",
                    "er collets",
                    "ER Collet",
                    "er collet",
                    "ER-цанги",
                    "er-цанги",
                    "ER цанги",
                    "er цанги",
                    "ER цанга",
                    "er цанга",
                },
            },
            {
                22002,
                "sealed_er_collets_catalog",
                {
                    "tap_square_size_mm",
                },
                {
                    "sealed_er_collet",
                    "Sealed ER Collets",
                    "sealed er collets",
                    "Sealed ER Collet",
                    "sealed er collet",
                    "Герметичные ER цанги",
                    "герметичные er цанги",
                    "Герметичная ER цанга",
                    "герметичная er цанга",
                },
            },
            {
                22003,
                "tap_collets_catalog",
                {
                    "sealing_capable",
                },
                {
                    "tap_collet",
                    "Tap Collets",
                    "tap collets",
                    "Tap Collet",
                    "tap collet",
                    "Tapping Collets",
                    "tapping collets",
                    "Tapping Collet",
                    "tapping collet",
                    "Цанги для метчиков",
                    "цанги для метчиков",
                    "Цанга для метчика",
                    "цанга для метчика",
                },
            },
        },
        {
            {"collet_type",
             {
                 "er_collet",
                 "sealed_er_collet",
                 "tap_collet",
             }},
        },
        "collet_type",
    },
    {
        23,
        "spindle_arbor_catalog",
        "spindle_arbor_images",
        "tool_id",
        "spindle_arbor",
        "public",
        true,
        {
            {
                23001,
                "shell_mill_arbors_catalog",
                {},
                {
                    "shell_mill_arbor",
                    "Shell Mill Arbors",
                    "shell mill arbors",
                    "Shell Mill Arbor",
                    "shell mill arbor",
                    "Оправки для насадных фрез",
                    "оправки для насадных фрез",
                    "Оправка для насадной фрезы",
                    "оправка для насадной фрезы",
                },
            },
            {
                23002,
                "face_mill_arbors_catalog",
                {},
                {
                    "face_mill_arbor",
                    "Face Mill Arbors",
                    "face mill arbors",
                    "Face Mill Arbor",
                    "face mill arbor",
                    "Оправки для торцевых фрез",
                    "оправки для торцевых фрез",
                    "Оправка для торцевой фрезы",
                    "оправка для торцевой фрезы",
                },
            },
            {
                23003,
                "slitting_saw_arbors_catalog",
                {},
                {
                    "slitting_saw_arbor",
                    "Slitting Saw Arbors",
                    "slitting saw arbors",
                    "Slitting Saw Arbor",
                    "slitting saw arbor",
                    "Оправки для прорезных пил",
                    "оправки для прорезных пил",
                    "Оправка для прорезной пилы",
                    "оправка для прорезной пилы",
                },
            },
            {
                23004,
                "disc_mill_arbors_catalog",
                {},
                {
                    "disc_mill_arbor",
                    "Disc Mill Arbors",
                    "disc mill arbors",
                    "Disc Mill Arbor",
                    "disc mill arbor",
                    "Оправки для дисковых фрез",
                    "оправки для дисковых фрез",
                    "Оправка для дисковой фрезы",
                    "оправка для дисковой фрезы",
                },
            },
        },
        {
            {"arbor_type",
             {
                 "shell_mill_arbor",
                 "face_mill_arbor",
                 "slitting_saw_arbor",
                 "disc_mill_arbor",
             }},
        },
        "arbor_type",
    },
    {
        24,
        "spindle_adapter_catalog",
        "spindle_adapter_images",
        "tool_id",
        "spindle_adapter",
        "public",
        true,
        {
            {
                24001,
                "extensions_catalog",
                {},
                {
                    "extension",
                    "Extensions",
                    "extensions",
                    "Extension",
                    "Удлинители",
                    "удлинители",
                    "Удлинитель",
                    "удлинитель",
                },
            },
            {
                24002,
                "reducing_adapters_catalog",
                {},
                {
                    "reducing_adapter",
                    "Reducing Adapters",
                    "reducing adapters",
                    "Reducing Adapter",
                    "reducing adapter",
                    "Редукционные переходники",
                    "редукционные переходники",
                    "Редукционный переходник",
                    "редукционный переходник",
                },
            },
            {
                24003,
                "morse_sleeves_catalog",
                {},
                {
                    "morse_sleeve",
                    "Morse Sleeves",
                    "morse sleeves",
                    "Morse Sleeve",
                    "morse sleeve",
                    "Втулки Морзе",
                    "втулки морзе",
                    "Втулка Морзе",
                    "втулка морзе",
                },
            },
            {
                24004,
                "interface_to_interface_adapters_catalog",
                {},
                {
                    "interface_to_interface_adapter",
                    "Interface to Interface Adapters",
                    "interface to interface adapters",
                    "Interface to Interface Adapter",
                    "interface to interface adapter",
                    "Переходники между интерфейсами",
                    "переходники между интерфейсами",
                    "Переходник между интерфейсами",
                    "переходник между интерфейсами",
                },
            },
            {
                24005,
                "reduction_sleeves_catalog",
                {},
                {
                    "reduction_sleeve",
                    "Reduction Sleeves",
                    "reduction sleeves",
                    "Reduction Sleeve",
                    "reduction sleeve",
                    "Редукционные втулки",
                    "редукционные втулки",
                    "Редукционная втулка",
                    "редукционная втулка",
                },
            },
        },
        {
            {"adapter_type",
             {
                 "extension",
                 "reducing_adapter",
                 "morse_sleeve",
                 "interface_to_interface_adapter",
                 "reduction_sleeve",
             }},
        },
        "adapter_type",
    },
    {
        13,
        "turning_insert_catalog",
        "turning_insert_images",
        "tool_id",
        "turning_insert",
        "public",
        true,
        {
            {
                9001,
                "turning_inserts_catalog",
                {
                    "cutting_width_mm",
                    "max_cut_depth_mm",
                    "thread_profile",
                    "thread_pitch_min_mm",
                    "thread_pitch_max_mm",
                    "full_profile",
                    "internal_external",
                },
                {"turning_insert",
                 "turning",
                 "Turning Inserts",
                 "turning inserts",
                 "Turning Insert",
                 "turning insert",
                 "Токарные",
                 "токарные",
                 "Токарная",
                 "токарная"},
            },
            {
                9002,
                "grooving_inserts_catalog",
                {
                    "thread_profile",
                    "thread_pitch_min_mm",
                    "thread_pitch_max_mm",
                    "full_profile",
                },
                {"grooving_insert",
                 "grooving",
                 "groove",
                 "Grooving Inserts",
                 "grooving inserts",
                 "Grooving Insert",
                 "grooving insert",
                 "Канавочные",
                 "канавочные",
                 "Канавочная",
                 "канавочная"},
            },
            {
                9003,
                "parting_inserts_catalog",
                {
                    "thread_profile",
                    "thread_pitch_min_mm",
                    "thread_pitch_max_mm",
                    "full_profile",
                },
                {"parting_insert",
                 "parting",
                 "cutoff",
                 "cut_off",
                 "Parting Inserts",
                 "parting inserts",
                 "Parting Insert",
                 "parting insert",
                 "Отрезные",
                 "отрезные",
                 "Отрезная",
                 "отрезная"},
            },
            {
                9004,
                "threading_inserts_catalog",
                {
                    "cutting_width_mm",
                    "max_cut_depth_mm",
                },
                {"threading_insert",
                 "thread_insert",
                 "threading",
                 "Threading Inserts",
                 "threading inserts",
                 "Threading Insert",
                 "threading insert",
                 "Резьбовые",
                 "резьбовые",
                 "Резьбовая",
                 "резьбовая"},
            },
        },
        {
            {"insert_type", {"turning_insert", "grooving_insert", "parting_insert", "threading_insert"}},
            {"application_group", {"P", "M", "K", "N", "S", "H", "p", "m", "k", "n", "s", "h"}},
            {"internal_external", {"external", "internal"}},
            {"thread_profile", {"metric_60", "unified_60", "whitworth_55", "trapezoidal", "acme"}},
        },
        "insert_type",
    },
    {
        14,
        "thread_milling_tool_catalog",
        "thread_milling_tool_images",
        "tool_id",
        "thread_milling_tool",
        "public",
        true,
        {},
        {
            {"thread_mill_type",
             {
                 "thread_mill",
                 "Thread Mills",
                 "thread mills",
                 "Thread Mill",
                 "thread mill",
                 "Резьбофрезы",
                 "резьбофрезы",
                 "Резьбофреза",
                 "резьбофреза",
             }},
            {"tool_construction", {"solid", "indexable"}},
            {"thread_standard_family", {"metric", "inch_un", "pipe_g", "pipe_rc", "npt"}},
            {"thread_profile", {"metric_60", "unified_60", "whitworth_55", "trapezoidal", "acme"}},
            {"thread_form", {"straight", "taper"}},
            {"thread_direction", {"right", "left"}},
            {"mounting_type", {"shank", "arbor", "shell_mill_arbor", "modular"}},
            {"rotation_direction", {"right", "left", "neutral"}},
            {"internal_external", {"external", "internal", "universal"}},
        },
        "thread_mill_type",
    },
    {
        15,
        "milling_insert_catalog",
        "milling_insert_images",
        "tool_id",
        "milling_insert",
        "public",
        true,
        {},
        {
            {"insert_type",
             {
                 "milling_insert",
                 "face_milling_insert",
                 "shoulder_milling_insert",
                 "high_feed_insert",
                 "chamfer_milling_insert",
             }},
            {"application_group", {"P", "M", "K", "N", "S", "H", "p", "m", "k", "n", "s", "h"}},
        },
        "insert_type",
    },
    {
        16,
        "thread_mill_insert_catalog",
        "thread_mill_insert_images",
        "tool_id",
        "thread_mill_insert",
        "public",
        true,
        {},
        {
            {"insert_type",
             {
                 "thread_mill_insert",
                 "internal_thread_mill_insert",
                 "external_thread_mill_insert",
                 "universal_thread_mill_insert",
                 "taper_thread_mill_insert",
             }},
            {"application_group", {"P", "M", "K", "N", "S", "H", "p", "m", "k", "n", "s", "h"}},
            {"thread_standard_family", {"metric", "inch_un", "pipe_g", "pipe_rc", "npt"}},
            {"thread_profile", {"metric_60", "unified_60", "whitworth_55", "trapezoidal", "acme"}},
            {"thread_form", {"straight", "taper"}},
            {"thread_direction", {"right", "left"}},
            {"internal_external", {"external", "internal", "universal"}},
        },
        "insert_type",
    },
    {
        17,
        "drilling_insert_catalog",
        "drilling_insert_images",
        "tool_id",
        "drilling_insert",
        "public",
        true,
        {},
        {
            {"insert_type",
             {
                 "drilling_insert",
                 "drill_insert",
                 "indexable_drill_insert",
                 "indexable_drill",
                 "Drilling Inserts",
                 "drilling inserts",
                 "Drilling Insert",
                 "drilling insert",
                 "Пластины для свёрл",
                 "пластины для свёрл",
                 "Пластины для сверл",
                 "пластины для сверл",
                 "Пластина для сверла",
                 "пластина для сверла",
                 "Сверловые пластины",
                 "сверловые пластины",
                 "Сверловая пластина",
                 "сверловая пластина",
             }},
            {"application_group", {"P", "M", "K", "N", "S", "H", "p", "m", "k", "n", "s", "h"}},
            {"rotation_direction", {"right", "left", "neutral"}},
        },
        "insert_type",
    },
};

inline const int kDefaultTableId =
    kInstrumentCatalogSpecs.empty() ? 0 : kInstrumentCatalogSpecs.front().baseNodeId;

inline const InstrumentCatalogSpec *findInstrumentCatalogSpecByBaseTable(const std::string &baseTable)
{
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        if (spec.baseTable == baseTable)
        {
            return &spec;
        }
    }
    return nullptr;
}

inline const std::string &getInstrumentTypeColumn(const InstrumentCatalogSpec &spec)
{
    return spec.typeColumn.empty() ? kDefaultInstrumentTypeColumn : spec.typeColumn;
}

inline bool tryResolveInstrumentChildTableByTypeValue(const std::string &baseTable,
                                                      const std::string &typeValue,
                                                      std::string &outChildTable)
{
    const InstrumentCatalogSpec *spec = findInstrumentCatalogSpecByBaseTable(baseTable);
    if (!spec)
    {
        return false;
    }
    for (const auto &child : spec->virtualChildren)
    {
        for (const auto &binding : child.typeBindings)
        {
            if (normalizeInstrumentTypeBinding(binding) == normalizeInstrumentTypeBinding(typeValue))
            {
                outChildTable = child.tableName;
                return true;
            }
        }
    }
    return false;
}

inline std::unordered_map<int, std::string> buildTableNames()
{
    std::unordered_map<int, std::string> out;
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        out.emplace(spec.baseNodeId, spec.baseTable);
        for (const auto &child : spec.virtualChildren)
        {
            out.emplace(child.nodeId, child.tableName);
        }
    }
    out.emplace(3, "details_catalog");
    out.emplace(4, "blueprint_details");
    out.emplace(5, "tech_process_catalog");
    out.emplace(6, "tech_process_versions");
    out.emplace(18, "tool_insert_compatibility_catalog");
    out.emplace(19, "interface_catalog");
    out.emplace(20, "object_interface_binding");
    return out;
}

inline std::unordered_map<std::string, ChildTableSpec> buildChildTables()
{
    std::unordered_map<std::string, ChildTableSpec> out;
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        for (const auto &child : spec.virtualChildren)
        {
            out.emplace(child.tableName, ChildTableSpec{spec.baseTable, child.exclude});
        }
    }
    return out;
}

inline std::unordered_map<std::string, std::string> buildTableMinioBySlot()
{
    std::unordered_map<std::string, std::string> out;
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        out.emplace(spec.baseTable, spec.imagesTable);
    }
    out.emplace("details_catalog", "detail_images");
    return out;
}

inline std::unordered_set<std::string> buildSoftDeleteTables()
{
    std::unordered_set<std::string> out;
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        if (spec.supportsSoftDelete)
        {
            out.emplace(spec.baseTable);
        }
    }
    out.emplace("details_catalog");
    out.emplace("blueprint_details");
    out.emplace("tech_process_catalog");
    out.emplace("tech_process_versions");
    out.emplace("tool_insert_compatibility_catalog");
    out.emplace("interface_catalog");
    out.emplace("object_interface_binding");
    return out;
}

inline std::unordered_map<std::string, std::string> buildTableObjectTypes()
{
    std::unordered_map<std::string, std::string> out;
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        out.emplace(spec.baseTable, spec.objectType);
    }
    out.emplace("details_catalog", "detail");
    out.emplace("blueprint_details", "blueprint_detail");
    out.emplace("tech_process_catalog", "tech_process");
    out.emplace("tech_process_versions", "tech_process_version");
    // Link/reference tables without their own global_id entries in global_object_registry
    // intentionally have no object_type mapping here:
    // - tool_insert_compatibility_catalog
    // - interface_catalog
    // - object_interface_binding
    return out;
}

inline const std::unordered_map<int, std::string> kTableNames = buildTableNames();

// Виртуальные "дети": используют parent-таблицу, но при выдаче схемы скрывают exclude-колонки.
inline const std::unordered_map<std::string, ChildTableSpec> kChildTables = buildChildTables();

inline const std::unordered_map<std::string, std::string> kTableMinioBySlot = buildTableMinioBySlot();

// Таблицы с поддержкой soft delete (is_deleted, deleted_at).
inline const std::unordered_set<std::string> kSoftDeleteTables = buildSoftDeleteTables();

// Маппинг базовой таблицы -> object_type для global_object_registry.
inline const std::unordered_map<std::string, std::string> kTableObjectTypes = buildTableObjectTypes();

inline bool tryGetTableNameById(int nodeId, std::string &outName)
{
    auto it = kTableNames.find(nodeId);
    if (it == kTableNames.end())
    {
        return false;
    }
    outName = it->second;
    return true;
}

inline bool tryGetTableIdByName(const std::string &name, int &outId)
{
    for (const auto &entry : kTableNames)
    {
        if (!entry.second.empty() && entry.second == name)
        {
            outId = entry.first;
            return true;
        }
    }
    return false;
}

inline bool tryGetChildSpec(const std::string &name, ChildTableSpec &outSpec)
{
    auto it = kChildTables.find(name);
    if (it == kChildTables.end())
    {
        return false;
    }
    outSpec = it->second;
    return true;
}

inline bool tryGetObjectTypeByTableName(const std::string &tableName, std::string &outType)
{
    auto it = kTableObjectTypes.find(tableName);
    if (it == kTableObjectTypes.end())
    {
        return false;
    }
    outType = it->second;
    return true;
}

inline bool tryGetTableNameByObjectType(const std::string &objectType, std::string &outTableName)
{
    for (const auto &entry : kTableObjectTypes)
    {
        if (entry.second == objectType)
        {
            outTableName = entry.first;
            return true;
        }
    }
    return false;
}

inline bool resolveChildChain(const std::string &name,
                              std::string &outBase,
                              std::vector<std::string> &outExclude)
{
    outBase = name;
    outExclude.clear();
    std::unordered_set<std::string> seen;
    while (true)
    {
        auto it = kChildTables.find(outBase);
        if (it == kChildTables.end())
        {
            break;
        }
        if (seen.find(outBase) != seen.end())
        {
            break;
        }
        seen.insert(outBase);
        const auto &spec = it->second;
        outExclude.insert(outExclude.end(), spec.exclude.begin(), spec.exclude.end());
        outBase = spec.parent;
    }
    return outBase != name;
}

inline std::string resolveBaseTable(const std::string &name)
{
    std::string base;
    std::vector<std::string> exclude;
    resolveChildChain(name, base, exclude);
    return base;
}

inline std::string formatTableIdRange()
{
    if (kTableNames.empty())
    {
        return "0";
    }

    std::vector<int> ids;
    ids.reserve(kTableNames.size());
    for (const auto &entry : kTableNames)
    {
        ids.push_back(entry.first);
    }
    std::sort(ids.begin(), ids.end());

    if (ids.size() == 1)
    {
        return std::to_string(ids.front());
    }

    bool contiguous = true;
    for (size_t i = 1; i < ids.size(); ++i)
    {
        if (ids[i] != ids[i - 1] + 1)
        {
            contiguous = false;
            break;
        }
    }

    if (contiguous)
    {
        return std::to_string(ids.front()) + ".." + std::to_string(ids.back());
    }

    std::string result;
    for (size_t i = 0; i < ids.size(); ++i)
    {
        if (i > 0)
        {
            result += ",";
        }
        result += std::to_string(ids[i]);
    }
    return result;
}