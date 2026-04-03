#pragma once

#include "Lan/CellUpdate/CellUpdatePlanner.h"

#include <unordered_set>

// Generic update planner for simple soft-deletable tables without attachments.
// It updates exactly one whitelisted column and rejects server-managed fields.
class SimpleTableUpdatePlanner : public ITableCellUpdatePlanner
{
public:
    SimpleTableUpdatePlanner(std::string tableName,
                             std::string schema,
                             std::unordered_set<std::string> writableFields,
                             std::unordered_set<std::string> serverManagedFields,
                             std::unordered_set<std::string> requiredNonNullFields,
                             std::unordered_set<std::string> nonBlankTextFields = {});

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
    std::unordered_set<std::string> writableFields_;
    std::unordered_set<std::string> serverManagedFields_;
    std::unordered_set<std::string> requiredNonNullFields_;
    std::unordered_set<std::string> nonBlankTextFields_;
};
