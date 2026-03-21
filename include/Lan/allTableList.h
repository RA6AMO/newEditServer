#pragma once

#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

inline const std::unordered_map<int, std::string> kTableNames = {
    {1, "milling_tool_catalog"},
    {1001, "mills_catalog"},
    {1002, "end_mills_catalog"},
    {1003, "ball_end_mills_catalog"},
    {1004, "corner_radius_end_mills_catalog"},
    {1005, "face_mills_catalog"},
    {1006, "slot_mills_catalog"},
    {1007, "chamfer_mills_catalog"},
    {1008, "taper_mills_catalog"},
    {3, "details_catalog"},
    {4, "blueprint_details"},
    {5, "tech_process_catalog"},
    {6, "tech_process_versions"}
};

inline const int kDefaultTableId = 1;
inline const std::string kChildTypeIdColumn = "child_type_id";

struct ChildTableSpec
{
    std::string parent;
    std::vector<std::string> exclude;
};

/*
Нужно раскомментировать/добавить:
{"mills_catalog", {"milling_tool_catalog", {"col_a", "col_b"}}},
mills_catalog — имя дочерней таблицы (логическое, для клиента).
milling_tool_catalog — родитель (реальная таблица в БД).
Вектор — список колонок, которые нужно скрыть для ребёнка. Если скрывать пока ничего не нужно, оставь пустой: {}.
То есть минимально:
{"mills_catalog", {"milling_tool_catalog", {}}},
После этого resolveBaseTable("mills_catalog") будет возвращать milling_tool_catalog, и SQL пойдёт в реальную таблицу.
*/

// Виртуальные "дети": используют таблицу parent, но скрывают указанные колонки.
inline const std::unordered_map<std::string, ChildTableSpec> kChildTables = {
     {"mills_catalog", {"milling_tool_catalog", {/*"taper_angle_deg"*/}}},
     {"end_mills_catalog", {"milling_tool_catalog", {}}},
     {"ball_end_mills_catalog", {"milling_tool_catalog", {}}},
     {"corner_radius_end_mills_catalog", {"milling_tool_catalog", {}}},
     {"face_mills_catalog", {"milling_tool_catalog", {}}},
     {"slot_mills_catalog", {"milling_tool_catalog", {}}},
     {"chamfer_mills_catalog", {"milling_tool_catalog", {}}},
     {"taper_mills_catalog", {"milling_tool_catalog", {}}},
};

inline const std::unordered_map<std::string, std::string> kTableMinioBySlot = {
    {"milling_tool_catalog", "milling_tool_images"},
    {"details_catalog", "detail_images"},
};

// Таблицы с поддержкой soft delete (is_deleted, deleted_at).
inline const std::unordered_set<std::string> kSoftDeleteTables = {
    "milling_tool_catalog",
    "details_catalog",
    "blueprint_details",
    "tech_process_catalog",
    "tech_process_versions"
};

// Маппинг базовой таблицы -> object_type для global_object_registry.
inline const std::unordered_map<std::string, std::string> kTableObjectTypes = {
    {"milling_tool_catalog", "milling_tool"},
    {"details_catalog", "detail"},
    {"blueprint_details", "blueprint_detail"},
    {"tech_process_catalog", "tech_process"},
    {"tech_process_versions", "tech_process_version"},
};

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