#include <drogon/drogon.h>
#include <drogon/utils/coroutine.h>

#include "Lan/RowDelete/SoftDeletePurgerPlugin.h"
#include "Loger/Logger.h"

#include <algorithm>
#include <string>

#define SOFT_DELETE_PURGER_DEFAULT_INTERVAL_MINUTES 60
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

void applyPurgerConfig(const Json::Value &config, SoftDeletePurgerConfig &cfg)
{
    if (config.isMember("table") && config["table"].isString())
    {
        cfg.table = config["table"].asString();
    }
    if (config.isMember("retention_days") && config["retention_days"].isInt())
    {
        cfg.retentionDays = clampPositiveInt(config["retention_days"].asInt(), cfg.retentionDays);
    }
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

    int intervalMinutes = SOFT_DELETE_PURGER_DEFAULT_INTERVAL_MINUTES;
    if (config.isMember("interval_minutes") && config["interval_minutes"].isInt())
    {
        intervalMinutes = clampPositiveInt(config["interval_minutes"].asInt(), intervalMinutes);
    }

    if (intervalMinutes > 0 && !purgers_.empty())
    {
        const double intervalSeconds = static_cast<double>(intervalMinutes) * SECONDS_PER_MINUTE;
        timerId_ = drogon::app().getLoop()->runEvery(
            intervalSeconds,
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
