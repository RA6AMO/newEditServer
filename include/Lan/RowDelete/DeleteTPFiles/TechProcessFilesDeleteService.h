#pragma once

#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

struct TechProcessFileStorageRef
{
    int64_t fileId = 0;
    int64_t versionId = 0;
    std::string bucket;
    std::string objectKey;
};

struct TechProcessFilesDeleteResult
{
    bool ok = true;
    int64_t deletedCount = 0;
    Json::Value warnings = Json::Value(Json::arrayValue);
    Json::Value failedItems = Json::Value(Json::arrayValue);
};

class TechProcessFilesDeleteError : public std::runtime_error
{
public:
    TechProcessFilesDeleteError(std::string code,
                                std::string message,
                                Json::Value details = Json::Value(Json::objectValue))
        : std::runtime_error(message),
          code_(std::move(code)),
          details_(std::move(details))
    {
    }

    const std::string &code() const noexcept { return code_; }
    const Json::Value &details() const noexcept { return details_; }

private:
    std::string code_;
    Json::Value details_;
};

class TechProcessFilesDeleteService
{
public:
    drogon::Task<TechProcessFilesDeleteResult> deleteByFileId(int64_t fileId);
    drogon::Task<TechProcessFilesDeleteResult> deleteByVersionId(int64_t versionId);

private:
    drogon::Task<std::vector<TechProcessFileStorageRef>> fetchByFileId(int64_t fileId);
    drogon::Task<std::vector<TechProcessFileStorageRef>> fetchByVersionId(int64_t versionId);
    drogon::Task<void> deleteFromStorage(const std::vector<TechProcessFileStorageRef> &files,
                                         TechProcessFilesDeleteResult &result);
    drogon::Task<int64_t> deleteRowsByIds(const std::vector<TechProcessFileStorageRef> &files);
};
