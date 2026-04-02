#pragma once

#include "Lan/CellUpdate/CellUpdatePlanner.h"

class ToolInsertCompatibilityUpdatePlanner : public ITableCellUpdatePlanner
{
public:
    ToolInsertCompatibilityUpdatePlanner(std::string tableName, std::string schema);

    drogon::Task<std::optional<ValidationError>>
    validate(const CellUpdateController::ParsedRequest &parsed) const override;

    RowWritePlan buildUpdatePlan(int64_t rowId,
                                 const CellUpdateController::ParsedRequest &parsed,
                                 const std::unordered_map<std::string, std::string> &objectKeys,
                                 const MinioClient::Config &minioConfig) const override;

private:
    std::string tableName_;
    std::string baseTable_;
    std::string schema_;
};
