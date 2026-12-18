// The text of `read_page` and `find` (add-ai-agent, design D6). See
// ax_text.h.

#include "vietbrowser/browser/ai_agent/ax_text.h"

#include <algorithm>
#include <utility>

#include "base/containers/fixed_flat_set.h"
#include "base/i18n/case_conversion.h"
#include "base/memory/raw_ref.h"
#include "base/strings/strcat.h"
#include "base/strings/string_number_conversions.h"
#include "base/strings/string_util.h"
#include "base/strings/utf_string_conversions.h"

namespace vietbrowser::ai_agent {

namespace {

// The longest name or value written, in characters.
constexpr size_t kMaxNameChars = 300;

constexpr auto kInteractiveRoles = base::MakeFixedFlatSet<std::string_view>({
    "button",           "checkbox",     "combobox",
    "link",             "listbox",      "menuitem",
    "menuitemcheckbox", "menuitemradio", "MenuListOption",
    "option",           "radio",        "searchbox",
    "slider",           "spinbutton",   "switch",
    "tab",              "textbox",      "treeitem",
});

// Containers that add nothing to the text: their children are written at
// their depth.
constexpr auto kPassThroughRoles = base::MakeFixedFlatSet<std::string_view>({
    "Abbr",          "code",          "emphasis",      "generic",
    "GenericContainer", "LayoutTable", "LayoutTableCell", "LayoutTableRow",
    "mark",          "none",          "paragraph",     "presentation",
    "Ruby",          "strong",        "subscript",     "superscript",
    "time",
});

// Left out with what they hold.
constexpr auto kSkippedRoles = base::MakeFixedFlatSet<std::string_view>({
    "InlineTextBox",
    "LineBreak",
    "ListMarker",
});

// Elements whose name already says what their children say.
constexpr auto kLeafRoles = base::MakeFixedFlatSet<std::string_view>({
    "button",   "checkbox", "heading", "image",    "link",
    "menuitem", "menuitemcheckbox", "menuitemradio", "MenuListOption",
    "option",   "radio",    "searchbox", "spinbutton", "switch",
    "tab",      "textbox",  "img",
});

std::string ValueText(const base::Value* value) {
  if (!value) {
    return std::string();
  }
  if (value->is_string()) {
    return value->GetString();
  }
  if (value->is_bool()) {
    return value->GetBool() ? "true" : "false";
  }
  if (value->is_int()) {
    return base::NumberToString(value->GetInt());
  }
  if (value->is_double()) {
    return base::NumberToString(value->GetDouble());
  }
  return std::string();
}

// The "value" of an AXValue dictionary.
std::string AxValueText(const base::DictValue* ax_value) {
  return ax_value ? ValueText(ax_value->Find("value")) : std::string();
}

// A name or value between double quotes, on one line, cut.
std::string Quoted(std::string_view text) {
  std::string one_line;
  base::ReplaceChars(text, "\r\n\t", " ", &one_line);
  std::u16string wide = base::UTF8ToUTF16(
      base::CollapseWhitespaceASCII(one_line, /*trim_sequences_with_line_breaks=*/true));
  bool cut = false;
  if (wide.size() > kMaxNameChars) {
    wide.resize(kMaxNameChars);
    cut = true;
  }
  std::string result = base::UTF16ToUTF8(wide);
  base::ReplaceSubstringsAfterOffset(&result, 0, "\\", "\\\\");
  base::ReplaceSubstringsAfterOffset(&result, 0, "\"", "\\\"");
  return base::StrCat({"\"", result, cut ? "…\"" : "\""});
}

bool IsTextRole(std::string_view role) {
  return role == "StaticText";
}

class TreeWriter {
 public:
  TreeWriter(const std::vector<AxNode>& nodes, const AxTextOptions& options)
      : nodes_(nodes), options_(options) {
    for (const AxNode& node : nodes) {
      by_id_.emplace(node.id, &node);
    }
    result_.ref_nodes.reserve(64);
  }

  AxText Write() {
    if (!nodes_->empty()) {
      Visit(nodes_->front(), 0, /*depth_guard=*/0);
    }
    if (result_.text.size() > kMaxTreeTextChars) {
      result_.text.resize(kMaxTreeTextChars);
      // Not in the middle of a character.
      while (!result_.text.empty() &&
             (static_cast<unsigned char>(result_.text.back()) & 0xC0) == 0x80) {
        result_.text.pop_back();
      }
      if (!result_.text.empty() &&
          static_cast<unsigned char>(result_.text.back()) >= 0xC0) {
        result_.text.pop_back();
      }
      result_.cut = true;
    }
    return std::move(result_);
  }

 private:
  void Visit(const AxNode& node, int depth, int depth_guard) {
    // Pages can nest deeply; the text gains nothing past this.
    if (depth_guard > 200 || result_.text.size() > kMaxTreeTextChars) {
      return;
    }
    if (kSkippedRoles.contains(node.role)) {
      return;
    }
    bool written = false;
    if (!node.ignored && ShouldWrite(node)) {
      WriteLine(node, depth);
      written = true;
    }
    if (written && kLeafRoles.contains(node.role) && !node.name.empty()) {
      return;
    }
    const int child_depth =
        (written && !options_->interactive_only) ? depth + 1 : depth;
    for (const std::string& child_id : node.child_ids) {
      auto it = by_id_.find(child_id);
      if (it != by_id_.end()) {
        Visit(*it->second, child_depth, depth_guard + 1);
      }
    }
  }

  bool ShouldWrite(const AxNode& node) const {
    if (options_->interactive_only) {
      return IsInteractiveRole(node.role) && node.backend_node_id;
    }
    if (kPassThroughRoles.contains(node.role)) {
      return false;
    }
    if (IsTextRole(node.role)) {
      return !base::TrimWhitespaceASCII(node.name, base::TRIM_ALL).empty();
    }
    // Unnamed groups and sections add only depth.
    if ((node.role == "group" || node.role == "section" ||
         node.role == "Section" || node.role == "div") &&
        node.name.empty()) {
      return false;
    }
    return true;
  }

  void WriteLine(const AxNode& node, int depth) {
    std::string line(static_cast<size_t>(depth) * 2, ' ');
    if (IsTextRole(node.role)) {
      base::StrAppend(&line, {"- text ", Quoted(node.name), "\n"});
      result_.text += line;
      return;
    }
    const std::string_view role =
        node.role == "RootWebArea" ? std::string_view("document") : node.role;
    base::StrAppend(&line, {"- ", role});
    if (!node.name.empty()) {
      base::StrAppend(&line, {" ", Quoted(node.name)});
    }
    const bool is_private =
        node.backend_node_id &&
        options_->private_nodes.contains(*node.backend_node_id);
    if (is_private) {
      line += " value hidden";
    } else if (!node.value.empty() && node.value != node.name) {
      base::StrAppend(&line, {" value=", Quoted(node.value)});
    }
    AppendProperties(node, line);
    if (node.backend_node_id && node.role != "RootWebArea") {
      const int ref =
          options_->first_ref + static_cast<int>(result_.ref_nodes.size());
      result_.ref_nodes.push_back(*node.backend_node_id);
      base::StrAppend(&line, {" [ref=", base::NumberToString(ref), "]"});
    }
    line += "\n";
    result_.text += line;
  }

  static void AppendProperties(const AxNode& node, std::string& line) {
    auto property = [&node](std::string_view name) -> std::string {
      auto it = node.properties.find(std::string(name));
      return it == node.properties.end() ? std::string() : it->second;
    };
    const std::string checked = property("checked");
    if (checked == "true") {
      line += " checked";
    } else if (checked == "mixed") {
      line += " checked=mixed";
    } else if (checked == "false") {
      line += " unchecked";
    }
    if (property("selected") == "true") {
      line += " selected";
    }
    const std::string expanded = property("expanded");
    if (expanded == "true") {
      line += " expanded";
    } else if (expanded == "false") {
      line += " collapsed";
    }
    if (property("disabled") == "true") {
      line += " disabled";
    }
    if (property("required") == "true") {
      line += " required";
    }
    if (property("focused") == "true") {
      line += " focused";
    }
    const std::string level = property("level");
    if (!level.empty()) {
      base::StrAppend(&line, {" level=", level});
    }
    const std::string url = property("url");
    if (!url.empty() && node.role == "link") {
      base::StrAppend(&line, {" url=", Quoted(url)});
    }
  }

  const raw_ref<const std::vector<AxNode>> nodes_;
  const raw_ref<const AxTextOptions> options_;
  std::map<std::string, const AxNode*> by_id_;
  AxText result_;
};

}  // namespace

AxNode::AxNode() = default;
AxNode::AxNode(const AxNode&) = default;
AxNode& AxNode::operator=(const AxNode&) = default;
AxNode::AxNode(AxNode&&) = default;
AxNode& AxNode::operator=(AxNode&&) = default;
AxNode::~AxNode() = default;

AxText::AxText() = default;
AxText::AxText(AxText&&) = default;
AxText& AxText::operator=(AxText&&) = default;
AxText::~AxText() = default;

std::vector<AxNode> ParseAxNodes(const base::ListValue& nodes) {
  std::vector<AxNode> result;
  for (const base::Value& value : nodes) {
    const base::DictValue* dict = value.GetIfDict();
    const std::string* id = dict ? dict->FindString("nodeId") : nullptr;
    if (!id) {
      continue;
    }
    AxNode node;
    node.id = *id;
    node.ignored = dict->FindBool("ignored").value_or(false);
    node.role = AxValueText(dict->FindDict("role"));
    node.name = AxValueText(dict->FindDict("name"));
    node.value = AxValueText(dict->FindDict("value"));
    node.backend_node_id = dict->FindInt("backendDOMNodeId");
    if (const base::ListValue* properties = dict->FindList("properties")) {
      for (const base::Value& property : *properties) {
        const base::DictValue* p = property.GetIfDict();
        const std::string* name = p ? p->FindString("name") : nullptr;
        if (name) {
          node.properties[*name] = AxValueText(p->FindDict("value"));
        }
      }
    }
    if (const base::ListValue* children = dict->FindList("childIds")) {
      for (const base::Value& child : *children) {
        if (child.is_string()) {
          node.child_ids.push_back(child.GetString());
        }
      }
    }
    result.push_back(std::move(node));
  }
  return result;
}

bool IsInteractiveRole(std::string_view role) {
  return kInteractiveRoles.contains(role);
}

AxText FormatAxTree(const std::vector<AxNode>& nodes,
                    const AxTextOptions& options) {
  return TreeWriter(nodes, options).Write();
}

AxText FindInAxTree(const std::vector<AxNode>& nodes,
                    std::string_view query,
                    const AxTextOptions& options) {
  AxText result;
  const std::u16string folded_query =
      base::i18n::FoldCase(base::UTF8ToUTF16(query));
  if (folded_query.empty()) {
    return result;
  }
  auto matches = [&folded_query](std::string_view text) {
    return !text.empty() &&
           base::i18n::FoldCase(base::UTF8ToUTF16(text)).find(folded_query) !=
               std::u16string::npos;
  };
  for (const AxNode& node : nodes) {
    if (node.ignored || !node.backend_node_id || IsTextRole(node.role) ||
        kSkippedRoles.contains(node.role) || node.role == "RootWebArea") {
      continue;
    }
    const bool is_private =
        options.private_nodes.contains(*node.backend_node_id);
    if (!matches(node.name) && !matches(node.role) &&
        (is_private || !matches(node.value))) {
      continue;
    }
    if (result.ref_nodes.size() == kMaxFindResults) {
      result.cut = true;
      break;
    }
    const int ref = options.first_ref + static_cast<int>(result.ref_nodes.size());
    result.ref_nodes.push_back(*node.backend_node_id);
    std::string line = base::StrCat({"- ", node.role});
    if (!node.name.empty()) {
      base::StrAppend(&line, {" ", Quoted(node.name)});
    }
    if (is_private) {
      line += " value hidden";
    } else if (!node.value.empty() && node.value != node.name) {
      base::StrAppend(&line, {" value=", Quoted(node.value)});
    }
    base::StrAppend(&line, {" [ref=", base::NumberToString(ref), "]\n"});
    result.text += line;
  }
  return result;
}

}  // namespace vietbrowser::ai_agent
