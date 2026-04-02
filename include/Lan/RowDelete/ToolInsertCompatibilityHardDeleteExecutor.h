#pragma once

#include "Lan/RowDelete/HardDeleteExecutor.h"

class ToolInsertCompatibilityHardDeleteExecutor : public IHardDeleteExecutor
{
public:
    drogon::Task<HardDeleteResult> execute(const HardDeleteRequest &request) override;
};
