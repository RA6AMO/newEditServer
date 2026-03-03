#include "Lan/RowDelete/BlueprintDetailsHardDeleteExecutor.h"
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

drogon::Task<HardDeleteResult> BlueprintDetailsHardDeleteExecutor::execute(const HardDeleteRequest &request)
{
    HardDeleteResult result;
    result.rowId = request.rowId;

    auto dbClient = drogon::app().getDbClient("default");

    auto rows = co_await dbClient->execSqlCoro(
        "SELECT id, bucket, object_key FROM public.blueprint_details WHERE id = $1",
        request.rowId);

    if (rows.empty())
    {
        Logger::instance().error("HardDeleteService: blueprint_details not found or already deleted: id=" +
                                std::to_string(request.rowId));
        co_return result;
    }

    const auto &row = rows[0];
    const std::string bucket = row["bucket"].isNull() ? std::string{} : row["bucket"].as<std::string>();
    const std::string objectKey = row["object_key"].isNull() ? std::string{} : row["object_key"].as<std::string>();

    if (isNonEmpty(bucket) && isNonEmpty(objectKey))
    {
        auto *minioPlugin = drogon::app().getPlugin<MinioPlugin>();
        if (!minioPlugin)
        {
            throw HardDeleteError("internal", "MinioPlugin is not initialized", drogon::k500InternalServerError);
        }

        MinioClient &minio = minioPlugin->client();
        if (!minio.deleteObject(bucket, objectKey))
        {
            const std::string minioError = minio.lastError();
            if (isStorageNotFoundError(minioError))
            {
                Json::Value warning(Json::objectValue);
                warning["code"] = "storage_object_not_found";
                warning["message"] = "Object is already missing in MinIO and treated as deleted";
                warning["minioError"] = minioError;
                warning["blueprintId"] = static_cast<Json::Int64>(request.rowId);
                result.warnings.append(std::move(warning));
            }
            else
            {
                Json::Value details(Json::objectValue);
                details["bucket"] = bucket;
                details["objectKey"] = objectKey;
                details["minioError"] = minioError;
                throw HardDeleteError("storage_error", "Failed to delete file from storage",
                                     drogon::k500InternalServerError, std::move(details));
            }
        }
    }

    auto delResult = co_await dbClient->execSqlCoro(
        "DELETE FROM public.blueprint_details WHERE id = $1",
        request.rowId);

    if (delResult.affectedRows() == 0)
    {
        Logger::instance().error("HardDeleteService: blueprint_details not found or already deleted: id=" +
                                std::to_string(request.rowId));
    }

    co_return result;
}
