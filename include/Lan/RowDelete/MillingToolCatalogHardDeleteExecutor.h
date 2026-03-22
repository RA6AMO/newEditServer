#pragma once

#include "Lan/RowDelete/HardDeleteExecutor.h"

class MillingToolCatalogHardDeleteExecutor : public IHardDeleteExecutor
{
public:
    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) override;
};
