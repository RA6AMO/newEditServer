#include "Lan/RowDelete/MillingToolCatalogHardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteService.h"

#include "Loger/Logger.h"
#include "Storage/MinioPlugin.h"

#include <drogon/drogon.h>

#include <string>

drogon::Task<HardDeleteResult> MillingToolCatalogHardDeleteExecutor::execute(const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    auto dbClient = drogon::app().getDbClient("default");

    auto catalogRows = co_await dbClient->execSqlCoro(
        "SELECT id FROM public.milling_tool_catalog WHERE id = $1",
        request.rowId);

    if (catalogRows.empty())
    {
        Logger::instance().error("HardDeleteService: milling_tool_catalog not found or already deleted: id=" +
                                 std::to_string(request.rowId));
        co_return result;
    }

    auto imageRows = co_await dbClient->execSqlCoro(
        "SELECT id, big_bucket, big_object_key, small_bucket, small_object_key "
        "FROM public.milling_tool_images WHERE tool_id = $1",
        request.rowId);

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

        auto deleteImagesBinder = (*trans << "DELETE FROM public.milling_tool_images WHERE tool_id = $1");
        deleteImagesBinder << request.rowId;
        (void)co_await drogon::orm::internal::SqlAwaiter(std::move(deleteImagesBinder));

        auto deleteToolBinder = (*trans << "DELETE FROM public.milling_tool_catalog WHERE id = $1");
        deleteToolBinder << request.rowId;
        (void)co_await drogon::orm::internal::SqlAwaiter(std::move(deleteToolBinder));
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
                Logger::instance().error("MillingToolCatalogHardDeleteExecutor rollback failed: " +
                                         std::string(rollbackError.what()));
            }
        }
        throw;
    }

    co_return result;
}
