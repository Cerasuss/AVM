#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "avm/services.h"

namespace avm {

// Minimal configuration tree parsed from a YAML subset:
// nested maps, lists of maps ("- key: value"), scalar lists ("[a, b]") and scalars.
class ConfigNode {
public:
    bool has(const std::string& key) const;
    bool scalar(const std::string& key, std::string& out) const;
    const std::string* find_scalar(const std::string& key) const;
    const ConfigNode* child(const std::string& key) const;

    bool is_list() const { return kind_ == Kind::List; }
    std::size_t list_size() const;
    const ConfigNode* list_item(std::size_t index) const;
    const std::string* find_item_scalar(std::size_t index) const;

    void for_each_scalar(const std::function<void(const std::string&, const std::string&)>& fn) const;

    // Builder API used by the parser.
    ConfigNode* set_scalar(const std::string& key, const std::string& value);
    ConfigNode* create_child(const std::string& key);
    ConfigNode* add_list_item();
    void mark_list() { kind_ = Kind::List; }
    void set_item_scalar(const std::string& value) { item_value_ = value; }
    bool is_empty_map() const;

private:
    enum class Kind { Map, List };

    Kind kind_ = Kind::Map;
    std::map<std::string, std::string> scalars_;
    std::map<std::string, std::shared_ptr<ConfigNode>> children_;
    std::vector<std::shared_ptr<ConfigNode>> items_;
    std::string item_value_;
};

class ConfigService {
public:
    // Returns nullptr on failure and fills `error` with a diagnostic message.
    static std::unique_ptr<ConfigNode> load_file(const std::string& path, std::string& error);
};

// IConfigView implementation over a ConfigNode using dotted paths ("cameras.front").
class ConfigView final : public IConfigView {
public:
    explicit ConfigView(const ConfigNode* node);

    bool get_string(const char* key, const char** out) const override;
    bool get_int(const char* key, std::int64_t* out) const override;
    bool get_bool(const char* key, bool* out) const override;
    std::size_t get_list_size(const char* key) const override;
    bool get_list_item(const char* key, std::size_t index, const char** out) const override;
    const IConfigView* get_sub_view(const char* key) const override;

private:
    const ConfigNode* resolve_path(const std::string& path) const;

    const ConfigNode* node_ = nullptr;
    mutable std::vector<std::unique_ptr<ConfigView>> sub_views_;
};

// Shared scalar conversion helpers.
bool config_value_to_bool(const std::string& value, bool* out);

} // namespace avm
