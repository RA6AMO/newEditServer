#pragma once

#include "Lan/RowAdd/RowWriteTypes.h"

#include <drogon/orm/DbClient.h>
#include <json/json.h>

#include <optional>
#include <string>
#include <unordered_set>

namespace rowadd
{
inline constexpr size_t kDefaultMaxTextLength = 4096;

struct TextValidationIssue
{
    std::string message;
    Json::Value details = Json::Value(Json::objectValue);
};

void bindJsonValue(drogon::orm::internal::SqlBinder &binder, const Json::Value &value);

bool isTextLikeColumn(const Json::Value &columnMeta);
std::unordered_set<std::string> collectTextColumns(const Json::Value &columnsMeta);

std::optional<TextValidationIssue> validateTextValue(const std::string &fieldName,
                                                     const Json::Value &value,
                                                     size_t maxLength = kDefaultMaxTextLength);

std::optional<ValidationError> makeBadRequestValidationError(const std::string &message,
                                                             const Json::Value &details = Json::Value(Json::objectValue));

std::optional<ValidationError> validateInstrumentEnumFields(const Json::Value &fields,
                                                            const std::string &tableName,
                                                            const std::string &baseTable);

std::string trimAscii(const std::string &s);
std::string normalizeAsciiToken(const std::string &s);
} // namespace rowadd
