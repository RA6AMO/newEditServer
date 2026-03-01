#pragma once

#include <drogon/HttpTypes.h>
#include <drogon/orm/DbClient.h>
#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct HardDeleteRequest
{
    std::string table;
    int64_t rowId = 0;
};

struct HardDeleteStorageOp
{
    std::string bucket;
    std::string objectKey;
};

struct HardDeleteDbOp
{
    std::string debugName;
    std::function<drogon::Task<void>(const std::shared_ptr<drogon::orm::Transaction> &)> exec;
};

struct HardDeletePlan
{
    std::vector<HardDeleteDbOp> dbOps;
    std::vector<HardDeleteStorageOp> storageDeletes;
    Json::Value warnings;
    Json::Value debug;
};

struct HardDeleteResult
{
    int64_t rowId = 0;
    Json::Value warnings;
};

struct HardDeleteValidationError
{
    std::string code;
    std::string message;
    Json::Value details;
    drogon::HttpStatusCode status = drogon::k400BadRequest;
};
