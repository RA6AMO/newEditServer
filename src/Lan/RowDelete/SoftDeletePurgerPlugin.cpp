#include <drogon/drogon.h>
#include <drogon/utils/coroutine.h>

#include "Lan/RowDelete/SoftDeletePurgerPlugin.h"
#include "Loger/Logger.h"

#include <algorithm>
#include <cstdint>
#include <string>

#define SOFT_DELETE_PURGER_DEFAULT_INTERVAL_SECONDS (60 * 60)
#define RETENTION_MIN_SECONDS 30
#define SECONDS_PER_DAY 86400
#define SECONDS_PER_HOUR 3600
#define SECONDS_PER_MINUTE 60

namespace
{
int clampPositiveInt(int value, int fallback)
{
    if (value <= 0)
    {
        return fallback;
    }
    return value;
}

int64_t parseRetentionSeconds(const Json::Value &config, int64_t defaultSeconds)
{
    const auto getInt = [&config](const char *key) -> int64_t {
        if (config.isMember(key) && config[key].isInt())
        {
            return std::max(static_cast<int64_t>(0), config[key].asInt64());
        }
        return 0;
    };
    bool anySet = config.isMember("retention_days") || config.isMember("retention_hours") ||
                 config.isMember("retention_minutes") || config.isMember("retention_seconds");
    if (!anySet)
    {
        return defaultSeconds;
    }
    int64_t total = getInt("retention_days") * SECONDS_PER_DAY + getInt("retention_hours") * SECONDS_PER_HOUR +
                    getInt("retention_minutes") * SECONDS_PER_MINUTE + getInt("retention_seconds");
    if (total < RETENTION_MIN_SECONDS)
    {
        total = RETENTION_MIN_SECONDS;
    }
    return total;
}

int parseIntervalSeconds(const Json::Value &config, int defaultSeconds)
{
    const auto getInt = [&config](const char *key) -> int {
        if (config.isMember(key) && config[key].isInt())
        {
            return std::max(0, config[key].asInt());
        }
        return 0;
    };
    int total = getInt("interval_hours") * SECONDS_PER_HOUR + getInt("interval_minutes") * SECONDS_PER_MINUTE +
               getInt("interval_seconds");
    if (total <= 0)
    {
        return defaultSeconds;
    }
    return total;
}

void applyPurgerConfig(const Json::Value &config, SoftDeletePurgerConfig &cfg)
{
    if (config.isMember("table") && config["table"].isString())
    {
        cfg.table = config["table"].asString();
    }
    cfg.retentionSeconds = parseRetentionSeconds(config, cfg.retentionSeconds);
    if (config.isMember("batch_size") && config["batch_size"].isInt())
    {
        cfg.batchSize = clampPositiveInt(config["batch_size"].asInt(), cfg.batchSize);
    }
    if (config.isMember("use_advisory_lock") && config["use_advisory_lock"].isBool())
    {
        cfg.useAdvisoryLock = config["use_advisory_lock"].asBool();
    }
    if (config.isMember("advisory_lock_key") && config["advisory_lock_key"].isInt64())
    {
        cfg.advisoryLockKey = config["advisory_lock_key"].asInt64();
    }
}
} // namespace

void SoftDeletePurgerPlugin::initAndStart(const Json::Value &config)
{
    deleteService_ = std::make_shared<HardDeleteService>();

    if (config.isMember("purgers") && config["purgers"].isArray())
    {
        for (const auto &item : config["purgers"])
        {
            if (!item.isObject())
            {
                continue;
            }
            SoftDeletePurgerConfig cfg;
            applyPurgerConfig(item, cfg);
            purgers_.push_back(std::make_shared<SoftDeletePurger>(cfg, deleteService_));
        }
    }
    else
    {
        // Обратная совместимость: один purger из корневых ключей.
        SoftDeletePurgerConfig cfg;
        applyPurgerConfig(config, cfg);
        purgers_.push_back(std::make_shared<SoftDeletePurger>(cfg, deleteService_));
    }

    const int intervalSeconds = parseIntervalSeconds(config, SOFT_DELETE_PURGER_DEFAULT_INTERVAL_SECONDS);

    if (intervalSeconds > 0 && !purgers_.empty())
    {
        const double intervalSecondsD = static_cast<double>(intervalSeconds);
        timerId_ = drogon::app().getLoop()->runEvery(
            intervalSecondsD,
            drogon::async_func([this]() -> drogon::Task<void> {
                if (purgers_.empty())
                {
                    co_return;
                }
                try
                {
                    int totalPurged = 0;
                    for (const auto &p : purgers_)
                    {
                        totalPurged += co_await p->runOnce();
                    }
                    if (totalPurged > 0)
                    {
                        Logger::instance().info("SoftDeletePurgerPlugin: purged rows=" + std::to_string(totalPurged));
                    }
                }
                catch (const std::exception &e)
                {
                    Logger::instance().error("SoftDeletePurgerPlugin: runOnce failed: " + std::string(e.what()));
                }
                co_return;
            }));
    }
}

void SoftDeletePurgerPlugin::shutdown()
{
    if (timerId_ != trantor::InvalidTimerId)
    {
        drogon::app().getLoop()->invalidateTimer(timerId_);
        timerId_ = trantor::InvalidTimerId;
    }
    purgers_.clear();
    deleteService_.reset();
}

drogon::Task<int> SoftDeletePurgerPlugin::runOnce()
{
    if (purgers_.empty())
    {
        Logger::instance().error("SoftDeletePurgerPlugin: no purgers initialized");
        co_return 0;
    }
    int total = 0;
    for (const auto &p : purgers_)
    {
        total += co_await p->runOnce();
    }
    co_return total;
}
