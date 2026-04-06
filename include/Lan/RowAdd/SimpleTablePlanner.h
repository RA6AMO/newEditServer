#pragma once

#include "Lan/RowAdd/RowWritePlanner.h"

#include <unordered_set>

// Generic planner for simple tables without attachments or custom post-processing.
// It validates a small whitelist of writable fields and builds a plain INSERT.
class SimpleTablePlanner : public ITableRowWritePlanner
{
public:
    SimpleTablePlanner(std::string tableName,
                       std::string schema,
                       std::unordered_set<std::string> writableFields,
                       std::unordered_set<std::string> serverManagedFields,
                       std::unordered_set<std::string> ignoredInputFields,
                       std::unordered_set<std::string> requiredNonNullFields,
                       std::unordered_set<std::string> nonBlankTextFields = {});

    drogon::Task<std::optional<ValidationError>> validate(const RowController::ParsedRequest &parsed) const override;

    drogon::Task<int64_t> insertBaseRow(const RowController::ParsedRequest &parsed,
                                        const std::shared_ptr<drogon::orm::Transaction> &trans) const override;

    RowWritePlan buildWritePlan(int64_t rowId,
                                const RowController::ParsedRequest &parsed,
                                const std::unordered_map<std::string, std::string> &objectKeys,
                                const MinioClient::Config &minioConfig) const override;

private:
    std::string tableName_;
    std::string baseTable_;
    std::string schema_;
    std::unordered_set<std::string> writableFields_;
    std::unordered_set<std::string> serverManagedFields_;
    std::unordered_set<std::string> ignoredInputFields_;
    std::unordered_set<std::string> requiredNonNullFields_;
    std::unordered_set<std::string> nonBlankTextFields_;
};
