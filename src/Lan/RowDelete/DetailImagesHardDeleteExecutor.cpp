#include "Lan/RowDelete/DetailImagesHardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteService.h"

#include "Loger/Logger.h"
#include "Storage/MinioPlugin.h"

#include <drogon/drogon.h>

#include <algorithm>
#include <cctype>
#include <string>

namespace
{
std::string toLowerCopy(std::string value)
{
    std::transform(value.begin(),
                   value.end(),
                   value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool isStorageNotFoundError(const std::string &errorText)
{
    const std::string lower = toLowerCopy(errorText);
    return lower.find("nosuchkey") != std::string::npos ||
           lower.find("not found") != std::string::npos ||
           lower.find("does not exist") != std::string::npos;
}

bool isNonEmpty(const std::string &s)
{
    return !s.empty();
}
} // namespace

drogon::Task<HardDeleteResult> DetailImagesHardDeleteExecutor::execute(const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    auto dbClient = drogon::app().getDbClient("default");

    auto rows = co_await dbClient->execSqlCoro(
        "SELECT id, big_bucket, big_object_key, small_bucket, small_object_key "
        "FROM public.detail_images WHERE id = $1",
        request.rowId);

    if (rows.empty())
    {
        Logger::instance().error("HardDeleteService: detail_images not found or already deleted: id=" +
                               std::to_string(request.rowId));
        co_return result;
    }

    auto *minioPlugin = drogon::app().getPlugin<MinioPlugin>();
    if (!minioPlugin)
    {
        throw HardDeleteError("internal", "MinioPlugin is not initialized", drogon::k500InternalServerError);
    }

    MinioClient &minio = minioPlugin->client();
    const auto &row = rows[0];

    auto tryDeleteObject = [&minio, &result](const std::string &bucket,
                                             const std::string &objectKey,
                                             const std::string &label) {
        if (!isNonEmpty(bucket) || !isNonEmpty(objectKey))
        {
            return;
        }
        if (minio.deleteObject(bucket, objectKey))
        {
            return;
        }
        const std::string minioError = minio.lastError();
        if (isStorageNotFoundError(minioError))
        {
            Json::Value warning(Json::objectValue);
            warning["code"] = "storage_object_not_found";
            warning["message"] = "Object is already missing in MinIO and treated as deleted";
            warning["minioError"] = minioError;
            warning["label"] = label;
            result.warnings.append(std::move(warning));
            return;
        }
        Json::Value details(Json::objectValue);
        details["label"] = label;
        details["bucket"] = bucket;
        details["objectKey"] = objectKey;
        details["minioError"] = minioError;
        throw HardDeleteError("storage_error", "Failed to delete file from storage",
                             drogon::k500InternalServerError, std::move(details));
    };

    const std::string bigBucket =
        row["big_bucket"].isNull() ? std::string{} : row["big_bucket"].as<std::string>();
    const std::string bigObjectKey =
        row["big_object_key"].isNull() ? std::string{} : row["big_object_key"].as<std::string>();
    const std::string smallBucket =
        row["small_bucket"].isNull() ? std::string{} : row["small_bucket"].as<std::string>();
    const std::string smallObjectKey =
        row["small_object_key"].isNull() ? std::string{} : row["small_object_key"].as<std::string>();

    tryDeleteObject(bigBucket, bigObjectKey, "big");
    tryDeleteObject(smallBucket, smallObjectKey, "small");

    auto delResult = co_await dbClient->execSqlCoro(
        "DELETE FROM public.detail_images WHERE id = $1",
        request.rowId);

    if (delResult.affectedRows() == 0)
    {
        Logger::instance().error("HardDeleteService: detail_images not found or already deleted: id=" +
                                std::to_string(request.rowId));
    }

    co_return result;
}
