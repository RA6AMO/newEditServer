#pragma once

#include "Lan/RowDelete/HardDeleteTypes.h"

#include <drogon/utils/coroutine.h>

#include <memory>
#include <string>
#include <unordered_map>

/// Исполнитель hard delete для конкретной таблицы.
/// Для новой таблицы: наследуйте IHardDeleteExecutor, зарегистрируйте в реестре.
class IHardDeleteExecutor
{
public:
    virtual ~IHardDeleteExecutor() = default;
    virtual drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) = 0;
};

class HardDeleteExecutorRegistry
{
public:
    void registerExecutor(const std::string &tableName, std::shared_ptr<IHardDeleteExecutor> executor);
    std::shared_ptr<IHardDeleteExecutor> getExecutor(const std::string &tableName) const;

private:
    std::unordered_map<std::string, std::shared_ptr<IHardDeleteExecutor>> executors_;
};

std::shared_ptr<HardDeleteExecutorRegistry> createDefaultHardDeleteExecutorRegistry();
