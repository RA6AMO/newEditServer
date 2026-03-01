#pragma once

#include "Lan/RowDelete/SoftDeletePurger.h"

#include <drogon/plugins/Plugin.h>
#include <json/json.h>

#include <memory>
#include <vector>

class SoftDeletePurgerPlugin : public drogon::Plugin<SoftDeletePurgerPlugin>
{
public:
    void initAndStart(const Json::Value &config) override;
    void shutdown() override;

    drogon::Task<int> runOnce();

private:
    std::shared_ptr<HardDeleteService> deleteService_;
    /// Несколько purger'ов (по одному на таблицу). Порядок не влияет на FK для milling_tool_catalog и details_catalog;
    /// при добавлении purger для blueprint_details его можно ставить перед details_catalog.
    std::vector<std::shared_ptr<SoftDeletePurger>> purgers_;
    trantor::TimerId timerId_{trantor::InvalidTimerId};
};
