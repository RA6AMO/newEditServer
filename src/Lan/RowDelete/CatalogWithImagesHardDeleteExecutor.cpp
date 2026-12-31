#include "Lan/RowDelete/CatalogWithImagesHardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteService.h"

#include "Loger/Logger.h"
#include "Storage/MinioPlugin.h"

#include <drogon/drogon.h>

#include <cctype>
#include <string>

namespace
{
bool isSafeIdentifier(const std::string &name)
{
    if (name.empty())
    {
        return false;
    }
    for (const char c : name)
    {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_'))
        {
            return false;
        }
    }
    return true;
}

std::string quoteIdent(const std::string &name)
{
    return "\"" + name + "\"";
}
} // namespace

CatalogWithImagesHardDeleteExecutor::CatalogWithImagesHardDeleteExecutor(CatalogWithImagesDeleteSpec spec)
    : spec_(std::move(spec))
{
}

drogon::Task<HardDeleteResult> CatalogWithImagesHardDeleteExecutor::execute(const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    if (!isSafeIdentifier(spec_.schema) ||
        !isSafeIdentifier(spec_.catalogTable) ||
        !isSafeIdentifier(spec_.imagesTable) ||
        !isSafeIdentifier(spec_.imageFkColumn))
    {
        throw HardDeleteError("internal",
                              "Invalid catalog-with-images delete spec",
                              drogon::k500InternalServerError);
    }

    auto dbClient = drogon::app().getDbClient("default");

    const std::string catalogSql =
        "SELECT id, is_deleted, coalesce(qty_in_use,0) + coalesce(qty_on_stock,0)::bigint AS balance FROM " + quoteIdent(spec_.schema) + "." + quoteIdent(spec_.catalogTable) + " WHERE id = $1";
    auto catalogRows = co_await dbClient->execSqlCoro(catalogSql, request.rowId);

    if (catalogRows.empty())
    {
        Logger::instance().error("HardDeleteService: " + spec_.catalogTable +
                                 " not found or already deleted: id=" + std::to_string(request.rowId));
        co_return result;
    }

    if (!catalogRows[0]["is_deleted"].as<bool>() || catalogRows[0]["balance"].as<int64_t>() != 0)
        throw HardDeleteError("conflict", "Позиция активна или имеет остаток", drogon::k409Conflict);

    const std::string imagesSql =
        "SELECT id, big_bucket, big_object_key, small_bucket, small_object_key "
        "FROM " + quoteIdent(spec_.schema) + "." + quoteIdent(spec_.imagesTable) +
        " WHERE " + quoteIdent(spec_.imageFkColumn) + " = $1";
    auto imageRows = co_await dbClient->execSqlCoro(imagesSql, request.rowId);

    if (!imageRows.empty())
    {
        auto *minioPlugin = drogon::app().getPlugin<MinioPlugin>();
        if (!minioPlugin)
        {
            throw HardDeleteError("internal", "MinioPlugin is not initialized", drogon::k500InternalServerError);
        }

        MinioClient &minio = minioPlugin->client();
        for (const auto &row : imageRows)
        {
            const int64_t imageId = row["id"].as<int64_t>();

            const std::string bigBucket =
                row["big_bucket"].isNull() ? std::string{} : row["big_bucket"].as<std::string>();
            const std::string bigObjectKey =
                row["big_object_key"].isNull() ? std::string{} : row["big_object_key"].as<std::string>();
            const std::string smallBucket =
                row["small_bucket"].isNull() ? std::string{} : row["small_bucket"].as<std::string>();
            const std::string smallObjectKey =
                row["small_object_key"].isNull() ? std::string{} : row["small_object_key"].as<std::string>();

            if (!bigBucket.empty() && !bigObjectKey.empty() && !minio.deleteObject(bigBucket, bigObjectKey))
            {
                Json::Value details(Json::objectValue);
                details["imageId"] = static_cast<Json::Int64>(imageId);
                details["label"] = "big";
                details["bucket"] = bigBucket;
                details["objectKey"] = bigObjectKey;
                details["minioError"] = minio.lastError();
                throw HardDeleteError("storage_error",
                                      "Failed to delete file from storage",
                                      drogon::k500InternalServerError,
                                      std::move(details));
            }

            if (!smallBucket.empty() && !smallObjectKey.empty() && !minio.deleteObject(smallBucket, smallObjectKey))
            {
                Json::Value details(Json::objectValue);
                details["imageId"] = static_cast<Json::Int64>(imageId);
                details["label"] = "small";
                details["bucket"] = smallBucket;
                details["objectKey"] = smallObjectKey;
                details["minioError"] = minio.lastError();
                throw HardDeleteError("storage_error",
                                      "Failed to delete file from storage",
                                      drogon::k500InternalServerError,
                                      std::move(details));
            }
        }
    }

    std::shared_ptr<drogon::orm::Transaction> trans;
    try
    {
        trans = co_await dbClient->newTransactionCoro();

        auto deleteImagesBinder =
            (*trans << ("DELETE FROM " + quoteIdent(spec_.schema) + "." + quoteIdent(spec_.imagesTable) +
                        " WHERE " + quoteIdent(spec_.imageFkColumn) + " = $1"));
        deleteImagesBinder << request.rowId;
        (void)co_await drogon::orm::internal::SqlAwaiter(std::move(deleteImagesBinder));

        auto deleteCatalogBinder =
            (*trans << ("DELETE FROM " + quoteIdent(spec_.schema) + "." + quoteIdent(spec_.catalogTable) +
                        " WHERE id = $1"));
        deleteCatalogBinder << request.rowId;
        (void)co_await drogon::orm::internal::SqlAwaiter(std::move(deleteCatalogBinder));
    }
    catch (const std::exception &)
    {
        if (trans)
        {
            try
            {
                trans->rollback();
            }
            catch (const std::exception &rollbackError)
            {
                Logger::instance().error("CatalogWithImagesHardDeleteExecutor rollback failed: " +
                                         std::string(rollbackError.what()));
            }
        }
        throw;
    }

    co_return result;
}
