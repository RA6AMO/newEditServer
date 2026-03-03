#pragma once

#include "Lan/RowDelete/HardDeleteService.h"

#include <drogon/utils/coroutine.h>

#include <cstdint>
#include <memory>
#include <string>

struct SoftDeletePurgerConfig
{
    std::string table = "milling_tool_catalog";
    int64_t retentionSeconds = 30 * 86400; // 30 days default
    int batchSize = 100;
    bool useAdvisoryLock = true;
    int64_t advisoryLockKey = 739001;
};

class SoftDeletePurger
{
public:
    SoftDeletePurger(SoftDeletePurgerConfig cfg, std::shared_ptr<HardDeleteService> deleteService);

    /// Выполнить один проход purge. Возвращает количество удалённых записей.
    drogon::Task<int> runOnce();

private:
    SoftDeletePurgerConfig cfg_;
    std::shared_ptr<HardDeleteService> deleteService_;
};
