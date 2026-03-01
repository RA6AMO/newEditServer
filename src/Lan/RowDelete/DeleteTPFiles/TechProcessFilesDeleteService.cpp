#include "Lan/RowDelete/DeleteTPFiles/TechProcessFilesDeleteService.h"

#include "Loger/Logger.h"
#include "Storage/MinioPlugin.h"

#include <drogon/drogon.h>
#include <drogon/orm/Exception.h>

#include <algorithm>
#include <cctype>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace
{
Json::Value makeFileJson(const TechProcessFileStorageRef &file)
{
    Json::Value item(Json::objectValue);
    item["fileId"] = static_cast<Json::Int64>(file.fileId);
    item["versionId"] = static_cast<Json::Int64>(file.versionId);
    item["bucket"] = file.bucket;
    item["objectKey"] = file.objectKey;
    return item;
}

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

std::string makeDeleteByIdsSql(size_t count)
{
    std::ostringstream sql;
    sql << "DELETE FROM public.tech_process_files WHERE id IN (";
    for (size_t i = 0; i < count; ++i)
    {
        if (i > 0)
        {
            sql << ", ";
        }
        sql << "$" << (i + 1);
    }
    sql << ") RETURNING id";
    return sql.str();
}
} // namespace

drogon::Task<TechProcessFilesDeleteResult> TechProcessFilesDeleteService::deleteByFileId(int64_t fileId)
{
    if (fileId <= 0)
    {
        throw TechProcessFilesDeleteError("bad_request",
                                          "Invalid request: fileId must be positive");
    }

    TechProcessFilesDeleteResult result;
    const auto files = co_await fetchByFileId(fileId);
    if (files.empty())
    {
        co_return result;
    }

    co_await deleteFromStorage(files, result);
    result.deletedCount = co_await deleteRowsByIds(files);

    if (result.deletedCount != static_cast<int64_t>(files.size()))
    {
        Json::Value warning(Json::objectValue);
        warning["code"] = "db_delete_count_mismatch";
        warning["message"] = "Storage objects were deleted, but database deleted count differs from selected rows";
        warning["expected"] = static_cast<Json::Int64>(files.size());
        warning["actual"] = static_cast<Json::Int64>(result.deletedCount);
        warning["fileId"] = static_cast<Json::Int64>(fileId);
        result.warnings.append(std::move(warning));
    }

    co_return result;
}

drogon::Task<TechProcessFilesDeleteResult> TechProcessFilesDeleteService::deleteByVersionId(int64_t versionId)
{
    if (versionId <= 0)
    {
        throw TechProcessFilesDeleteError("bad_request",
                                          "Invalid request: versionId must be positive");
    }

    TechProcessFilesDeleteResult result;
    const auto files = co_await fetchByVersionId(versionId);
    if (files.empty())
    {
        co_return result;
    }

    co_await deleteFromStorage(files, result);
    result.deletedCount = co_await deleteRowsByIds(files);

    if (result.deletedCount != static_cast<int64_t>(files.size()))
    {
        Json::Value warning(Json::objectValue);
        warning["code"] = "db_delete_count_mismatch";
        warning["message"] = "Storage objects were deleted, but database deleted count differs from selected rows";
        warning["expected"] = static_cast<Json::Int64>(files.size());
        warning["actual"] = static_cast<Json::Int64>(result.deletedCount);
        warning["versionId"] = static_cast<Json::Int64>(versionId);
        result.warnings.append(std::move(warning));
    }

    co_return result;
}

drogon::Task<std::vector<TechProcessFileStorageRef>> TechProcessFilesDeleteService::fetchByFileId(int64_t fileId)
{
    auto dbClient = drogon::app().getDbClient("default");
    auto binder = (*dbClient << "SELECT id, version_id, bucket, object_key "
                                "FROM public.tech_process_files "
                                "WHERE id = $1");
    binder << fileId;
    const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));

    std::vector<TechProcessFileStorageRef> files;
    files.reserve(rows.size());
    for (const auto &row : rows)
    {
        TechProcessFileStorageRef item;
        item.fileId = row["id"].as<int64_t>();
        item.versionId = row["version_id"].as<int64_t>();
        item.bucket = row["bucket"].as<std::string>();
        item.objectKey = row["object_key"].as<std::string>();
        files.push_back(std::move(item));
    }
    co_return files;
}

drogon::Task<std::vector<TechProcessFileStorageRef>> TechProcessFilesDeleteService::fetchByVersionId(int64_t versionId)
{
    auto dbClient = drogon::app().getDbClient("default");
    auto binder = (*dbClient << "SELECT id, version_id, bucket, object_key "
                                "FROM public.tech_process_files "
                                "WHERE version_id = $1 "
                                "ORDER BY id ASC");
    binder << versionId;
    const auto rows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));

    std::vector<TechProcessFileStorageRef> files;
    files.reserve(rows.size());
    for (const auto &row : rows)
    {
        TechProcessFileStorageRef item;
        item.fileId = row["id"].as<int64_t>();
        item.versionId = row["version_id"].as<int64_t>();
        item.bucket = row["bucket"].as<std::string>();
        item.objectKey = row["object_key"].as<std::string>();
        files.push_back(std::move(item));
    }
    co_return files;
}

drogon::Task<void> TechProcessFilesDeleteService::deleteFromStorage(
    const std::vector<TechProcessFileStorageRef> &files,
    TechProcessFilesDeleteResult &result)
{
    auto *minioPlugin = drogon::app().getPlugin<MinioPlugin>();
    if (!minioPlugin)
    {
        throw TechProcessFilesDeleteError("internal", "MinioPlugin is not initialized");
    }

    MinioClient &minio = minioPlugin->client();
    for (const auto &file : files)
    {
        if (minio.deleteObject(file.bucket, file.objectKey))
        {
            continue;
        }

        const std::string minioError = minio.lastError();
        if (isStorageNotFoundError(minioError))
        {
            Json::Value warning(Json::objectValue);
            warning["code"] = "storage_object_not_found";
            warning["message"] = "Object is already missing in MinIO and treated as deleted";
            warning["minioError"] = minioError;
            warning["file"] = makeFileJson(file);
            result.warnings.append(std::move(warning));
            continue;
        }

        Json::Value failedItem = makeFileJson(file);
        failedItem["minioError"] = minioError;
        result.failedItems.append(failedItem);

        LOG_ERROR(std::string("TechProcessFilesDeleteService storage delete failed: fileId=") +
                  std::to_string(file.fileId) +
                  " versionId=" + std::to_string(file.versionId) +
                  " bucket=" + file.bucket +
                  " objectKey=" + file.objectKey +
                  " minioError=" + minioError);

        Json::Value details(Json::objectValue);
        details["message"] = "Failed to delete one of MinIO objects";
        details["failedItems"] = result.failedItems;
        throw TechProcessFilesDeleteError("storage_error",
                                          "Failed to delete file from storage",
                                          details);
    }

    co_return;
}

drogon::Task<int64_t> TechProcessFilesDeleteService::deleteRowsByIds(
    const std::vector<TechProcessFileStorageRef> &files)
{
    if (files.empty())
    {
        co_return 0;
    }

    auto dbClient = drogon::app().getDbClient("default");
    std::shared_ptr<drogon::orm::Transaction> trans;
    try
    {
        trans = co_await dbClient->newTransactionCoro();

        auto binder = (*trans << makeDeleteByIdsSql(files.size()));
        for (const auto &file : files)
        {
            binder << file.fileId;
        }
        const auto deletedRows = co_await drogon::orm::internal::SqlAwaiter(std::move(binder));
        co_return static_cast<int64_t>(deletedRows.size());
    }
    catch (const drogon::orm::DrogonDbException &e)
    {
        if (trans)
        {
            try
            {
                trans->rollback();
            }
            catch (const std::exception &rollbackErr)
            {
                LOG_ERROR(std::string("TechProcessFilesDeleteService rollback failed: ") + rollbackErr.what());
            }
        }

        Json::Value failedItems(Json::arrayValue);
        for (const auto &file : files)
        {
            failedItems.append(makeFileJson(file));
        }

        LOG_CRITICAL(std::string("TechProcessFilesDeleteService db delete failed after storage delete: ") +
                     e.base().what());

        Json::Value details(Json::objectValue);
        details["dbError"] = e.base().what();
        details["failedItems"] = std::move(failedItems);
        throw TechProcessFilesDeleteError("db_error",
                                          "Database delete failed after successful storage delete",
                                          details);
    }
    catch (const std::exception &e)
    {
        if (trans)
        {
            try
            {
                trans->rollback();
            }
            catch (const std::exception &rollbackErr)
            {
                LOG_ERROR(std::string("TechProcessFilesDeleteService rollback failed: ") + rollbackErr.what());
            }
        }

        Json::Value failedItems(Json::arrayValue);
        for (const auto &file : files)
        {
            failedItems.append(makeFileJson(file));
        }

        LOG_CRITICAL(std::string("TechProcessFilesDeleteService unknown db delete failure after storage delete: ") +
                     e.what());

        Json::Value details(Json::objectValue);
        details["error"] = e.what();
        details["failedItems"] = std::move(failedItems);
        throw TechProcessFilesDeleteError("internal",
                                          "Unexpected error during database delete after successful storage delete",
                                          details);
    }
}
