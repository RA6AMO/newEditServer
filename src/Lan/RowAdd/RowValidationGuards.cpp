#include "Lan/RowAdd/RowValidationGuards.h"
#include "Lan/allTableList.h"

#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace
{
bool hasForbiddenControlChars(const std::string &s, int *badCharCode)
{
    for (unsigned char c : s)
    {
        if (c < 0x20 && c != '\t' && c != '\n' && c != '\r')
        {
            if (badCharCode)
            {
                *badCharCode = static_cast<int>(c);
            }
            return true;
        }
    }
    return false;
}

using EnumAllowlistByField = std::unordered_map<std::string, std::unordered_set<std::string>>;

std::unordered_map<std::string, EnumAllowlistByField> buildInstrumentEnumAllowlists()
{
    std::unordered_map<std::string, EnumAllowlistByField> out;
    for (const auto &spec : kInstrumentCatalogSpecs)
    {
        EnumAllowlistByField byField;
        for (const auto &entry : spec.enumAllowlist)
        {
            auto &allowedValues = byField[entry.first];
            for (const auto &value : entry.second)
            {
                const std::string normalized = rowadd::normalizeAsciiToken(value);
                if (!normalized.empty())
                {
                    allowedValues.emplace(normalized);
                }
            }
        }

        const std::string &typeColumn = spec.typeColumn.empty() ? kDefaultInstrumentTypeColumn : spec.typeColumn;
        auto &typeValues = byField[typeColumn];
        for (const auto &child : spec.virtualChildren)
        {
            for (const auto &binding : child.typeBindings)
            {
                const std::string normalized = rowadd::normalizeAsciiToken(binding);
                if (!normalized.empty())
                {
                    typeValues.emplace(normalized);
                }
            }
        }

        out.emplace(spec.baseTable, std::move(byField));
    }
    return out;
}
} // namespace

namespace rowadd
{
void bindJsonValue(drogon::orm::internal::SqlBinder &binder, const Json::Value &value)
{
    if (value.isNull())
    {
        binder << nullptr;
    }
    else if (value.isBool())
    {
        binder << value.asBool();
    }
    else if (value.isInt() || value.isInt64() || value.isUInt() || value.isUInt64() || value.isDouble())
    {
        // Pass numbers as text to avoid binary-format mismatch between C++ and PG numeric types.
        binder << value.asString();
    }
    else if (value.isString())
    {
        binder << value.asString();
    }
    else
    {
        throw std::runtime_error("Invalid field value type: expected scalar");
    }
}

bool isTextLikeColumn(const Json::Value &columnMeta)
{
    if (!columnMeta.isObject())
    {
        return false;
    }

    const std::string type = normalizeAsciiToken(columnMeta.isMember("type") && columnMeta["type"].isString()
                                                     ? columnMeta["type"].asString()
                                                     : "");
    const std::string udt = normalizeAsciiToken(columnMeta.isMember("udt_name") && columnMeta["udt_name"].isString()
                                                    ? columnMeta["udt_name"].asString()
                                                    : "");

    static const std::unordered_set<std::string> kTextTypes = {
        "text",
        "character varying",
        "character",
        "citext",
        "name"};
    static const std::unordered_set<std::string> kTextUdts = {
        "text",
        "varchar",
        "bpchar",
        "citext",
        "name"};

    return kTextTypes.find(type) != kTextTypes.end() || kTextUdts.find(udt) != kTextUdts.end();
}

std::unordered_set<std::string> collectTextColumns(const Json::Value &columnsMeta)
{
    std::unordered_set<std::string> out;
    if (!columnsMeta.isArray())
    {
        return out;
    }
    for (const auto &column : columnsMeta)
    {
        if (!column.isObject() || !column.isMember("name") || !column["name"].isString())
        {
            continue;
        }
        if (isTextLikeColumn(column))
        {
            out.emplace(column["name"].asString());
        }
    }
    return out;
}

std::optional<TextValidationIssue> validateTextValue(const std::string &fieldName,
                                                     const Json::Value &value,
                                                     size_t maxLength)
{
    if (value.isNull())
    {
        return std::nullopt;
    }
    if (!value.isString())
    {
        TextValidationIssue issue;
        issue.message = "Invalid payload: text field must be string or null";
        issue.details["field"] = fieldName;
        issue.details["expected"] = "string|null";
        return issue;
    }

    const std::string text = value.asString();
    if (text.size() > maxLength)
    {
        TextValidationIssue issue;
        issue.message = "Invalid payload: text field is too long";
        issue.details["field"] = fieldName;
        issue.details["maxLength"] = static_cast<Json::UInt64>(maxLength);
        issue.details["actualLength"] = static_cast<Json::UInt64>(text.size());
        return issue;
    }

    int badChar = -1;
    if (hasForbiddenControlChars(text, &badChar))
    {
        TextValidationIssue issue;
        issue.message = "Invalid payload: text field contains forbidden control character";
        issue.details["field"] = fieldName;
        issue.details["charCode"] = badChar;
        return issue;
    }

    return std::nullopt;
}

std::optional<ValidationError> makeBadRequestValidationError(const std::string &message,
                                                             const Json::Value &details)
{
    ValidationError err;
    err.code = "bad_request";
    err.message = message;
    err.details = details;
    return err;
}

std::optional<ValidationError> validateInstrumentEnumFields(const Json::Value &fields,
                                                            const std::string &tableName,
                                                            const std::string &baseTable)
{
    static const auto kAllowlistsByTable = buildInstrumentEnumAllowlists();
    const auto tableIt = kAllowlistsByTable.find(baseTable);
    if (tableIt == kAllowlistsByTable.end())
    {
        return std::nullopt;
    }

    for (const auto &entry : tableIt->second)
    {
        const std::string &fieldName = entry.first;
        if (!fields.isMember(fieldName) || fields[fieldName].isNull())
        {
            continue;
        }

        const Json::Value &value = fields[fieldName];
        if (!value.isString())
        {
            ValidationError err;
            err.code = "bad_request";
            err.message = "Invalid payload: enum field must be string or null";
            err.details["field"] = fieldName;
            err.details["expected"] = "string|null";
            err.details["table"] = tableName;
            return err;
        }

        const std::string normalized = normalizeAsciiToken(value.asString());
        if (normalized.empty() || entry.second.find(normalized) == entry.second.end())
        {
            ValidationError err;
            err.code = "bad_request";
            err.message = "Invalid payload: unsupported enum value";
            err.details["field"] = fieldName;
            err.details["value"] = value.asString();
            err.details["table"] = tableName;
            return err;
        }
    }
    return std::nullopt;
}

std::string trimAscii(const std::string &s)
{
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start])))
    {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1])))
    {
        --end;
    }
    return s.substr(start, end - start);
}

std::string normalizeAsciiToken(const std::string &s)
{
    std::string out = trimAscii(s);
    for (char &c : out)
    {
        unsigned char uc = static_cast<unsigned char>(c);
        if (uc <= 0x7F)
        {
            c = static_cast<char>(std::tolower(uc));
        }
    }
    return out;
}
} // namespace rowadd
