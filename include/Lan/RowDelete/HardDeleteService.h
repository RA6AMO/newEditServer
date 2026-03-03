#pragma once

#include "Lan/RowDelete/HardDeleteExecutor.h"
#include "Lan/RowDelete/HardDeleteTypes.h"

#include <drogon/utils/coroutine.h>
#include <json/json.h>

#include <exception>
#include <memory>
#include <string>

class HardDeleteError : public std::runtime_error
{
public:
    HardDeleteError(std::string code,
                    std::string message,
                    drogon::HttpStatusCode status,
                    Json::Value details = Json::nullValue)
        : std::runtime_error(message),
          code_(std::move(code)),
          status_(status),
          details_(std::move(details))
    {
    }

    const std::string &code() const noexcept { return code_; }
    drogon::HttpStatusCode status() const noexcept { return status_; }
    const Json::Value &details() const noexcept { return details_; }

private:
    std::string code_;
    drogon::HttpStatusCode status_;
    Json::Value details_;
};

class HardDeleteService
{
public:
    HardDeleteService();

    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request);

private:
    std::shared_ptr<HardDeleteExecutorRegistry> executorRegistry_;
};
