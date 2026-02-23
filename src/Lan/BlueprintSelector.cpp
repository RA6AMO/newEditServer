#include "Lan/BlueprintSelector.h"

#include <drogon/orm/DbClient.h>

namespace
{
const char kSelectMainBlueprintByDetailIdSql[] =
    "SELECT id, global_id, detail_id, bucket, object_key, filename_original, mime_type "
    "FROM public.blueprint_details "
    "WHERE detail_id = $1 "
    "  AND is_deleted = false "
    "  AND bucket IS NOT NULL "
    "  AND object_key IS NOT NULL "
    "  AND bucket <> '' "
    "  AND object_key <> '' "
    "ORDER BY "
    "  CASE status "
    "    WHEN 'утвержден' THEN 1 "
    "    WHEN 'архив' THEN 2 "
    "    WHEN 'на согласовании' THEN 3 "
    "    WHEN 'черновик' THEN 4 "
    "    ELSE 5 "
    "  END ASC, "
    "  blueprint_version_num DESC, "
    "  id DESC "
    "LIMIT 1";

const char kSelectMainBlueprintIncludingBootstrapSql[] =
    "SELECT id, global_id, detail_id, bucket, object_key, filename_original, mime_type "
    "FROM public.blueprint_details "
    "WHERE detail_id = $1 "
    "  AND is_deleted = false "
    "ORDER BY "
    "  CASE status "
    "    WHEN 'утвержден' THEN 1 "
    "    WHEN 'архив' THEN 2 "
    "    WHEN 'на согласовании' THEN 3 "
    "    WHEN 'черновик' THEN 4 "
    "    ELSE 5 "
    "  END ASC, "
    "  blueprint_version_num DESC, "
    "  id DESC "
    "LIMIT 1";

const char kSelectBlueprintByGlobalIdSql[] =
    "SELECT id, global_id, detail_id, bucket, object_key, filename_original, mime_type "
    "FROM public.blueprint_details "
    "WHERE global_id = $1 "
    "  AND is_deleted = false "
    "  AND bucket IS NOT NULL "
    "  AND object_key IS NOT NULL "
    "  AND bucket <> '' "
    "  AND object_key <> '' "
    "LIMIT 1";

const char kSelectBlueprintByGlobalIdIncludingSoftDeletedSql[] =
    "SELECT id, global_id, detail_id, bucket, object_key, filename_original, mime_type "
    "FROM public.blueprint_details "
    "WHERE global_id = $1 "
    "  AND bucket IS NOT NULL "
    "  AND object_key IS NOT NULL "
    "  AND bucket <> '' "
    "  AND object_key <> '' "
    "LIMIT 1";

void fillMetaFromRow(BlueprintFileMeta &meta, const drogon::orm::Row &r)
{
    meta.id = r["id"].as<int64_t>();
    meta.globalId = r["global_id"].as<int64_t>();
    meta.detailId = r["detail_id"].as<int64_t>();
    if (!r["bucket"].isNull())
    {
        meta.bucket = r["bucket"].as<std::string>();
    }
    if (!r["object_key"].isNull())
    {
        meta.objectKey = r["object_key"].as<std::string>();
    }
    if (!r["filename_original"].isNull())
    {
        meta.filenameOriginal = r["filename_original"].as<std::string>();
    }
    if (!r["mime_type"].isNull())
    {
        meta.mimeType = r["mime_type"].as<std::string>();
    }
}
} // namespace

drogon::Task<std::optional<BlueprintFileMeta>> selectMainBlueprintByDetailId(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t detailId)
{
    auto binder = (*dbClient << kSelectMainBlueprintByDetailIdSql);
    binder << detailId;
    const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (result.empty())
    {
        co_return std::nullopt;
    }

    BlueprintFileMeta meta;
    fillMetaFromRow(meta, result[0]);
    co_return meta;
}

drogon::Task<std::optional<BlueprintFileMeta>> selectMainBlueprintByDetailIdIncludingBootstrap(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t detailId)
{
    auto binder = (*dbClient << kSelectMainBlueprintIncludingBootstrapSql);
    binder << detailId;
    const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (result.empty())
    {
        co_return std::nullopt;
    }

    BlueprintFileMeta meta;
    fillMetaFromRow(meta, result[0]);
    co_return meta;
}

drogon::Task<std::optional<BlueprintFileMeta>> selectBlueprintByGlobalId(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t blueprintGlobalId)
{
    auto binder = (*dbClient << kSelectBlueprintByGlobalIdSql);
    binder << blueprintGlobalId;
    const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (result.empty())
    {
        co_return std::nullopt;
    }

    BlueprintFileMeta meta;
    fillMetaFromRow(meta, result[0]);
    co_return meta;
}

drogon::Task<std::optional<BlueprintFileMeta>> selectBlueprintByGlobalIdIncludingSoftDeleted(
    const std::shared_ptr<drogon::orm::DbClient> &dbClient,
    int64_t blueprintGlobalId)
{
    auto binder = (*dbClient << kSelectBlueprintByGlobalIdIncludingSoftDeletedSql);
    binder << blueprintGlobalId;
    const auto result = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
    if (result.empty())
    {
        co_return std::nullopt;
    }

    BlueprintFileMeta meta;
    fillMetaFromRow(meta, result[0]);
    co_return meta;
}
