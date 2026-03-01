#include "Lan/RowDelete/HardDeletePlanner.h"
#include "Lan/allTableList.h"

#include <memory>
#include <string>

// TODO: реализовать конкретные планировщики (IHardDeletePlanner)
// для каждой поддерживаемой таблицы и зарегистрировать их
// в createDefaultHardDeletePlannerRegistry().

void HardDeletePlannerRegistry::registerPlanner(const std::string &tableName,
                                                std::shared_ptr<IHardDeletePlanner> planner)
{
    planners_[tableName] = std::move(planner);
}

std::shared_ptr<IHardDeletePlanner> HardDeletePlannerRegistry::getPlanner(const std::string &tableName) const
{
    auto it = planners_.find(tableName);
    if (it == planners_.end())
    {
        const std::string baseTable = resolveBaseTable(tableName);
        if (baseTable != tableName)
        {
            auto itBase = planners_.find(baseTable);
            if (itBase != planners_.end())
            {
                return itBase->second;
            }
        }
        return nullptr;
    }
    return it->second;
}

std::shared_ptr<HardDeletePlannerRegistry> createDefaultHardDeletePlannerRegistry()
{
    auto registry = std::make_shared<HardDeletePlannerRegistry>();
    // TODO: зарегистрировать планировщики для поддерживаемых таблиц.
    // registry->registerPlanner("table_name", std::make_shared<MyPlanner>());
    return registry;
}
