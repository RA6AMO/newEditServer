#pragma once

#include <drogon/drogon.h>
#include <drogon/utils/coroutine.h>

#include <optional>
#include <memory>
#include <string>

struct BlueprintFileMeta
{
    int64_t id{};
    int64_t globalId{};
    int64_t detailId{};
    std::string bucket;
    std::string objectKey;
    std::string filenameOriginal;
    std::string mimeType;
};

/// Для выдачи файла: только чертежи с загруженным файлом.
drogon::Task<std::optional<BlueprintFileMeta>> selectMainBlueprintByDetailId(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t detailId);

/// Для обновления: главный чертёж, в т.ч. bootstrap без файла.
drogon::Task<std::optional<BlueprintFileMeta>> selectMainBlueprintByDetailIdIncludingBootstrap(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t detailId);

/// Выдача по global_id чертежа.
drogon::Task<std::optional<BlueprintFileMeta>> selectBlueprintByGlobalId(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t blueprintGlobalId);

/// Выдача конкретного чертежа по global_id, включая soft-deleted.
drogon::Task<std::optional<BlueprintFileMeta>> selectBlueprintByGlobalIdIncludingSoftDeleted(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t blueprintGlobalId);
