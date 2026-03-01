#pragma once

#include "Lan/RowDelete/HardDeleteTypes.h"
#include "Storage/MinioClient.h"

#include <drogon/utils/coroutine.h>

#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

/// Интерфейс планировщика безвозвратного удаления для конкретной таблицы.
/// Для новой таблицы: наследуйте IHardDeletePlanner, зарегистрируйте
/// в HardDeletePlannerRegistry (см. createDefaultHardDeletePlannerRegistry()).
class IHardDeletePlanner
{
public:
    virtual ~IHardDeletePlanner() = default;

    virtual drogon::Task<std::optional<HardDeleteValidationError>> validate(const HardDeleteRequest &request) const = 0;

    /// Строит план удаления (DB-операции + ключи MinIO-объектов).
    virtual drogon::Task<HardDeletePlan> buildPlan(const HardDeleteRequest &request,
                                                   const std::shared_ptr<drogon::orm::Transaction> &trans,
                                                   const MinioClient::Config &minioConfig) const = 0;
};

class HardDeletePlannerRegistry
{
public:
    void registerPlanner(const std::string &tableName, std::shared_ptr<IHardDeletePlanner> planner);
    std::shared_ptr<IHardDeletePlanner> getPlanner(const std::string &tableName) const;

private:
    std::unordered_map<std::string, std::shared_ptr<IHardDeletePlanner>> planners_;
};

std::shared_ptr<HardDeletePlannerRegistry> createDefaultHardDeletePlannerRegistry();
