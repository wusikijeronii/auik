#pragma once

#include <acul/assert.hpp>
#include <acul/scalars.hpp>
#include <acul/utility.hpp>
#include <acul/vector.hpp>

namespace auik::detail
{
    // owns node storage and links only. payload lifetime belongs to the container.
    // detached nodes retain their IDs and remain accessible for serialization.
    template <class N>
    class dock_tree
    {
    public:
        using node_id = u32;
        using node_type = N;
        static constexpr node_id invalid_node = 0xFFFFFFFFu;

        dock_tree() { reset(); }
        node_id root_node() const { return 0u; }
        acul::vector<node_type> &nodes() { return _nodes; }
        const acul::vector<node_type> &nodes() const { return _nodes; }
        node_type *get(node_id id) { return id < _nodes.size() ? &_nodes[id] : nullptr; }
        const node_type *get(node_id id) const { return id < _nodes.size() ? &_nodes[id] : nullptr; }
        bool attached(node_id id) const
        {
            return id < _nodes.size() && (id == root_node() || _nodes[id].parent != invalid_node);
        }

        node_id append(node_id parent, node_type node, size_t position = static_cast<size_t>(-1))
        {
            ACUL_ENSURE(parent < _nodes.size() && "parent dock node is invalid", invalid_node);
            const node_id id = static_cast<node_id>(_nodes.size());
            node.parent = parent;
            _nodes.push_back(acul::move(node));
            auto &children = _nodes[parent].children;
            if (position >= children.size()) children.push_back(id);
            else children.insert(children.begin() + position, id);
            return id;
        }

        void detach(node_id id)
        {
            auto *node = get(id);
            if (!node || id == root_node()) return;
            if (auto *parent = get(node->parent))
                for (size_t i = 0; i < parent->children.size(); ++i)
                    if (parent->children[i] == id)
                    {
                        parent->children.erase(parent->children.begin() + i);
                        break;
                    }
            node->parent = invalid_node;
        }

        // callers must dispose of owned payloads before resetting the tree.
        void reset()
        {
            _nodes.clear();
            node_type root{};
            root.parent = invalid_node;
            _nodes.push_back(acul::move(root));
        }

    private:
        acul::vector<node_type> _nodes;
    };
} // namespace auik::detail
