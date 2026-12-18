// The text of `read_page` and `find` (add-ai-agent, design D6): the page's
// accessibility tree, from CDP Accessibility.getFullAXTree, as indented
// lines whose elements carry reference numbers. No user interface and no
// browser state, for unit tests.
//
//   - document "Tin mới nhất"
//     - searchbox "Tìm kiếm" [ref=3]
//     - button "Tìm" [ref=4]
//     - heading "Thời sự" level=2 [ref=5]
//     - text "Bài viết hôm nay"
//
// The values of password and payment-card fields are never written (design
// D7, step 6): their elements are listed with "value hidden".

#ifndef VIETBROWSER_BROWSER_AI_AGENT_AX_TEXT_H_
#define VIETBROWSER_BROWSER_AI_AGENT_AX_TEXT_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "base/values.h"

namespace vietbrowser::ai_agent {

// The longest text read_page returns, in characters.
inline constexpr size_t kMaxTreeTextChars = 50000;
// The most elements find returns.
inline constexpr size_t kMaxFindResults = 30;

// One node of CDP's Accessibility.AXNode, reduced to what the text shows.
struct AxNode {
  AxNode();
  AxNode(const AxNode&);
  AxNode& operator=(const AxNode&);
  AxNode(AxNode&&);
  AxNode& operator=(AxNode&&);
  ~AxNode();

  std::string id;
  bool ignored = false;
  std::string role;
  std::string name;
  std::string value;
  std::optional<int> backend_node_id;
  // Properties, as text: "checked" -> "true", "level" -> "2".
  std::map<std::string, std::string> properties;
  std::vector<std::string> child_ids;
};

// The nodes of a getFullAXTree result's "nodes", in its order (the root
// first). Nodes it cannot read are left out.
std::vector<AxNode> ParseAxNodes(const base::ListValue& nodes);

// Whether an element of `role` is one the agent acts on: links, buttons,
// fields, boxes, options, tabs and menu items.
bool IsInteractiveRole(std::string_view role);

struct AxTextOptions {
  // Only the elements the agent acts on, as a flat list.
  bool interactive_only = false;
  // The DOM nodes (backendDOMNodeId) whose value is never written:
  // password and payment-card fields.
  std::set<int> private_nodes;
  // The number of the first reference given.
  int first_ref = 1;
};

struct AxText {
  AxText();
  AxText(AxText&&);
  AxText& operator=(AxText&&);
  ~AxText();

  std::string text;
  // The DOM node of each reference, from first_ref on.
  std::vector<int> ref_nodes;
  // The text was cut at kMaxTreeTextChars, or find had more results.
  bool cut = false;
};

// read_page's text.
AxText FormatAxTree(const std::vector<AxNode>& nodes,
                    const AxTextOptions& options);

// find's text: the elements whose name, value (when it may be read) or role
// holds `query`, ignoring case, at most kMaxFindResults of them.
AxText FindInAxTree(const std::vector<AxNode>& nodes,
                    std::string_view query,
                    const AxTextOptions& options);

}  // namespace vietbrowser::ai_agent

#endif  // VIETBROWSER_BROWSER_AI_AGENT_AX_TEXT_H_
