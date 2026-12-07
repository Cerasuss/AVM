#include "config.h"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <fstream>

#include "pal/path/path.h"

namespace avm {

namespace {

std::string trim_copy(const std::string& value)
{
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
        --end;
    }
    return value.substr(begin, end - begin);
}

std::string unquote_copy(const std::string& value)
{
    if (value.size() >= 2) {
        const char first = value.front();
        const char last = value.back();
        if ((first == '"' && last == '"') || (first == '\'' && last == '\'')) {
            return value.substr(1, value.size() - 2);
        }
    }
    return value;
}

// Removes a trailing comment: '#' at line start or preceded by whitespace, outside quotes.
std::string strip_comment(const std::string& line)
{
    bool in_single = false;
    bool in_double = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (c == '\'' && !in_double) {
            in_single = !in_single;
        } else if (c == '"' && !in_single) {
            in_double = !in_double;
        } else if (c == '#' && !in_single && !in_double) {
            if (i == 0 || std::isspace(static_cast<unsigned char>(line[i - 1])) != 0) {
                return line.substr(0, i);
            }
        }
    }
    return line;
}

// Position of the first ':' that acts as a key/value separator, or -1.
int find_key_separator(const std::string& text)
{
    bool in_single = false;
    bool in_double = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (c == '\'' && !in_double) {
            in_single = !in_single;
        } else if (c == '"' && !in_single) {
            in_double = !in_double;
        } else if (c == ':' && !in_single && !in_double) {
            if (i + 1 >= text.size() || text[i + 1] == ' ') {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

std::size_t leading_spaces(const std::string& line)
{
    std::size_t count = 0;
    while (count < line.size() && line[count] == ' ') {
        ++count;
    }
    return count;
}

void append_flow_list_items(ConfigNode* list_node, const std::string& value)
{
    std::size_t pos = 1; // skip '['
    const std::size_t end = value.size() - 1; // skip ']'
    while (pos < end) {
        std::size_t comma = value.find(',', pos);
        if (comma == std::string::npos || comma > end) {
            comma = end;
        }
        const std::string item = unquote_copy(trim_copy(value.substr(pos, comma - pos)));
        if (!item.empty()) {
            list_node->add_list_item()->set_item_scalar(item);
        }
        pos = comma + 1;
    }
}

} // namespace

bool ConfigNode::has(const std::string& key) const
{
    return scalars_.count(key) > 0 || children_.count(key) > 0;
}

bool ConfigNode::scalar(const std::string& key, std::string& out) const
{
    const std::string* value = find_scalar(key);
    if (value == nullptr) {
        return false;
    }
    out = *value;
    return true;
}

const std::string* ConfigNode::find_scalar(const std::string& key) const
{
    const auto it = scalars_.find(key);
    return it == scalars_.end() ? nullptr : &it->second;
}

const ConfigNode* ConfigNode::child(const std::string& key) const
{
    const auto it = children_.find(key);
    return it == children_.end() ? nullptr : it->second.get();
}

std::size_t ConfigNode::list_size() const
{
    return kind_ == Kind::List ? items_.size() : 0;
}

const ConfigNode* ConfigNode::list_item(std::size_t index) const
{
    if (kind_ != Kind::List || index >= items_.size()) {
        return nullptr;
    }
    return items_[index].get();
}

const std::string* ConfigNode::find_item_scalar(std::size_t index) const
{
    const ConfigNode* item = list_item(index);
    if (item == nullptr) {
        return nullptr;
    }
    return &item->item_value_;
}

void ConfigNode::for_each_scalar(const std::function<void(const std::string&, const std::string&)>& fn) const
{
    for (const auto& entry : scalars_) {
        fn(entry.first, entry.second);
    }
}

ConfigNode* ConfigNode::set_scalar(const std::string& key, const std::string& value)
{
    scalars_[key] = value;
    return this;
}

ConfigNode* ConfigNode::create_child(const std::string& key)
{
    auto node = std::make_shared<ConfigNode>();
    ConfigNode* raw = node.get();
    children_[key] = std::move(node);
    return raw;
}

ConfigNode* ConfigNode::add_list_item()
{
    auto node = std::make_shared<ConfigNode>();
    ConfigNode* raw = node.get();
    items_.push_back(std::move(node));
    return raw;
}

bool ConfigNode::is_empty_map() const
{
    return kind_ == Kind::Map && scalars_.empty() && children_.empty();
}

std::unique_ptr<ConfigNode> ConfigService::load_file(const std::string& path, std::string& error)
{
    std::ifstream file(path);
    if (!file.is_open()) {
        error = "cannot open config file: " + path;
        return nullptr;
    }

    auto root = std::make_unique<ConfigNode>();

    struct Frame {
        ConfigNode* node;
        int indent;
    };
    std::vector<Frame> stack;
    stack.push_back({root.get(), -1});

    std::string raw_line;
    int line_number = 0;
    while (std::getline(file, raw_line)) {
        ++line_number;
        while (!raw_line.empty() && (raw_line.back() == '\r' || raw_line.back() == '\n')) {
            raw_line.pop_back();
        }

        const std::string no_comment = strip_comment(raw_line);
        const std::string content = trim_copy(no_comment);
        if (content.empty()) {
            continue;
        }

        const std::size_t spaces = leading_spaces(raw_line);
        if (spaces < raw_line.size() && raw_line[spaces] == '\t') {
            error = "line " + std::to_string(line_number) + ": tab indentation is not supported";
            return nullptr;
        }
        const int indent = static_cast<int>(spaces);
        while (stack.size() > 1 && stack.back().indent >= indent) {
            stack.pop_back();
        }
        ConfigNode* parent = stack.back().node;

        if (content.size() >= 1 && content[0] == '-' && (content.size() == 1 || content[1] == ' ')) {
            if (!parent->is_list()) {
                if (!parent->is_empty_map()) {
                    error = "line " + std::to_string(line_number) + ": list item under non-list node";
                    return nullptr;
                }
                parent->mark_list();
            }
            ConfigNode* item = parent->add_list_item();

            const std::string rest = content.size() > 2 ? trim_copy(content.substr(2)) : std::string();
            const int separator = rest.empty() ? -1 : find_key_separator(rest);
            if (rest.empty() || separator < 0) {
                if (!rest.empty()) {
                    item->set_item_scalar(unquote_copy(rest));
                }
                stack.push_back({item, indent + 1});
            } else {
                const std::string key = trim_copy(rest.substr(0, static_cast<std::size_t>(separator)));
                const std::string value = trim_copy(rest.substr(static_cast<std::size_t>(separator) + 1));
                if (value.empty()) {
                    ConfigNode* child = item->create_child(key);
                    stack.push_back({item, indent + 1});
                    stack.push_back({child, indent + 2});
                } else if (value.front() == '[') {
                    ConfigNode* child = item->create_child(key);
                    child->mark_list();
                    append_flow_list_items(child, value);
                    stack.push_back({item, indent + 1});
                } else {
                    item->set_scalar(key, unquote_copy(value));
                    stack.push_back({item, indent + 1});
                }
            }
            continue;
        }

        const int separator = find_key_separator(content);
        if (separator < 0) {
            error = "line " + std::to_string(line_number) + ": expected 'key: value'";
            return nullptr;
        }
        const std::string key = trim_copy(content.substr(0, static_cast<std::size_t>(separator)));
        const std::string value = trim_copy(content.substr(static_cast<std::size_t>(separator) + 1));
        if (key.empty()) {
            error = "line " + std::to_string(line_number) + ": empty key";
            return nullptr;
        }

        if (value.empty()) {
            ConfigNode* child = parent->create_child(key);
            stack.push_back({child, indent});
        } else if (value.front() == '[') {
            ConfigNode* child = parent->create_child(key);
            child->mark_list();
            append_flow_list_items(child, value);
        } else {
            parent->set_scalar(key, unquote_copy(value));
        }
    }

    return root;
}

ConfigView::ConfigView(const ConfigNode* node)
    : node_(node)
{
}

const ConfigNode* ConfigView::resolve_path(const std::string& path) const
{
    if (node_ == nullptr || path.empty()) {
        return nullptr;
    }
    const ConfigNode* current = node_;
    std::size_t pos = 0;
    while (pos <= path.size()) {
        const std::size_t dot = path.find('.', pos);
        const std::string part = path.substr(pos, dot == std::string::npos ? std::string::npos : dot - pos);
        if (part.empty()) {
            return nullptr;
        }
        current = current->child(part);
        if (current == nullptr) {
            return nullptr;
        }
        if (dot == std::string::npos) {
            break;
        }
        pos = dot + 1;
    }
    return current;
}

bool ConfigView::get_string(const char* key, const char** out) const
{
    if (node_ == nullptr || key == nullptr || out == nullptr) {
        return false;
    }
    const std::string path(key);
    const std::size_t dot = path.rfind('.');
    const std::string leaf = dot == std::string::npos ? path : path.substr(dot + 1);
    const std::string branch = dot == std::string::npos ? std::string() : path.substr(0, dot);

    const ConfigNode* parent = branch.empty() ? node_ : resolve_path(branch);
    if (parent == nullptr) {
        return false;
    }
    const std::string* value = parent->find_scalar(leaf);
    if (value == nullptr) {
        return false;
    }
    *out = value->c_str();
    return true;
}

bool ConfigView::get_int(const char* key, std::int64_t* out) const
{
    const char* text = nullptr;
    if (!get_string(key, &text) || out == nullptr) {
        return false;
    }
    errno = 0;
    char* end = nullptr;
    const long long value = std::strtoll(text, &end, 10);
    if (end == text || *end != '\0' || errno == ERANGE) {
        return false;
    }
    *out = static_cast<std::int64_t>(value);
    return true;
}

bool ConfigView::get_bool(const char* key, bool* out) const
{
    const char* text = nullptr;
    if (!get_string(key, &text) || out == nullptr) {
        return false;
    }
    return config_value_to_bool(text, out);
}

std::size_t ConfigView::get_list_size(const char* key) const
{
    if (node_ == nullptr || key == nullptr) {
        return 0;
    }
    const ConfigNode* node = resolve_path(key);
    if (node == nullptr) {
        const ConfigNode* direct = node_->child(key);
        node = direct != nullptr ? direct : node;
    }
    return node != nullptr ? node->list_size() : 0;
}

bool ConfigView::get_list_item(const char* key, std::size_t index, const char** out) const
{
    if (node_ == nullptr || key == nullptr || out == nullptr) {
        return false;
    }
    const ConfigNode* node = resolve_path(key);
    if (node == nullptr) {
        node = node_->child(key);
    }
    if (node == nullptr) {
        return false;
    }
    const std::string* value = node->find_item_scalar(index);
    if (value == nullptr) {
        return false;
    }
    *out = value->c_str();
    return true;
}

const IConfigView* ConfigView::get_sub_view(const char* key) const
{
    if (node_ == nullptr || key == nullptr) {
        return nullptr;
    }
    const ConfigNode* node = resolve_path(key);
    if (node == nullptr) {
        node = node_->child(key);
    }
    if (node == nullptr) {
        return nullptr;
    }
    sub_views_.push_back(std::make_unique<ConfigView>(node));
    return sub_views_.back().get();
}

bool config_value_to_bool(const std::string& value, bool* out)
{
    std::string lowered;
    lowered.reserve(value.size());
    for (const char c : value) {
        lowered.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    if (lowered == "true" || lowered == "1" || lowered == "yes" || lowered == "on") {
        *out = true;
        return true;
    }
    if (lowered == "false" || lowered == "0" || lowered == "no" || lowered == "off") {
        *out = false;
        return true;
    }
    return false;
}

} // namespace avm
