#ifndef KIZTREE_TREEENGINE_H
#define KIZTREE_TREEENGINE_H

#include <vector>
#include <cstdint>
#include <unordered_map>
#include <algorithm>
#include "ScannerEngine.h"

namespace TreeEngine {

    struct TreeNode {
        uint32_t recordIdx = 0xFFFFFFFF;   // Index into SearchDatabase::records
        uint32_t parentNodeIdx = 0xFFFFFFFF; // Index into TreeEngine::nodes
        uint64_t totalSize = 0;             // Recursive total size (files + subdirs)
        uint64_t fileCount = 0;             // Recursive file count
        uint64_t subdirCount = 0;           // Recursive subdirectory count
        double percentOfParent = 0.0;       // Percentage of parent directory size
        std::vector<uint32_t> children;     // Indices into TreeEngine::nodes
    };

    struct TreeDatabase {
        std::vector<TreeNode> nodes;
        std::vector<uint32_t> recordToNodeIdx; // Map from record index -> node index
        uint32_t rootNodeIdx = 0xFFFFFFFF;
        uint64_t totalDriveSize = 0;   // Total size of the scanned drive
        uint64_t usedDriveSize = 0;    // Used space on the drive

        /**
         * Build tree from the flat FileRecord array.
         * This creates a TreeNode for every directory, and assigns children.
         * File sizes are accumulated up the tree.
         */
        void buildFromDatabase(const ScannerEngine::SearchDatabase& db) {
            nodes.clear();
            recordToNodeIdx.assign(db.records.size(), 0xFFFFFFFF);
            if (db.records.empty()) return;

            // Map from record index -> node index
            std::unordered_map<uint32_t, uint32_t> recordToNode;
            recordToNode.reserve(db.records.size() / 4); // heuristic: ~25% dirs

            // Phase 1: Create nodes for all directories
            for (uint32_t i = 0; i < static_cast<uint32_t>(db.records.size()); ++i) {
                const auto& rec = db.records[i];
                if (rec.isDir) {
                    TreeNode node;
                    node.recordIdx = i;
                    uint32_t nodeIdx = static_cast<uint32_t>(nodes.size());
                    nodes.push_back(node);
                    recordToNode[i] = nodeIdx;
                    recordToNodeIdx[i] = nodeIdx;
                }
            }

            // Phase 2: Build parent-child relationships between directories
            for (uint32_t i = 0; i < static_cast<uint32_t>(nodes.size()); ++i) {
                auto& node = nodes[i];
                const auto& rec = db.records[node.recordIdx];
                if (rec.parentRecordIdx != 0xFFFFFFFF && rec.parentRecordIdx != node.recordIdx) {
                    auto parentIt = recordToNode.find(rec.parentRecordIdx);
                    if (parentIt != recordToNode.end()) {
                        node.parentNodeIdx = parentIt->second;
                        nodes[parentIt->second].children.push_back(i);
                    } else {
                        node.parentNodeIdx = 0xFFFFFFFF;
                    }
                } else {
                    node.parentNodeIdx = 0xFFFFFFFF;
                }
            }

            // Find root node (the one with empty name and no parent, or first node with no parent)
            rootNodeIdx = 0xFFFFFFFF;
            for (uint32_t i = 0; i < static_cast<uint32_t>(nodes.size()); ++i) {
                const auto& rec = db.records[nodes[i].recordIdx];
                if (rec.nameLen == 0 && nodes[i].parentNodeIdx == 0xFFFFFFFF) {
                    rootNodeIdx = i;
                    break;
                }
            }
            if (rootNodeIdx == 0xFFFFFFFF) {
                for (uint32_t i = 0; i < static_cast<uint32_t>(nodes.size()); ++i) {
                    if (nodes[i].parentNodeIdx == 0xFFFFFFFF) {
                        rootNodeIdx = i;
                        break;
                    }
                }
            }

            // Attach any other orphaned directory nodes to rootNodeIdx (if root is valid)
            if (rootNodeIdx != 0xFFFFFFFF) {
                for (uint32_t i = 0; i < static_cast<uint32_t>(nodes.size()); ++i) {
                    if (i != rootNodeIdx && nodes[i].parentNodeIdx == 0xFFFFFFFF) {
                        nodes[i].parentNodeIdx = rootNodeIdx;
                        nodes[rootNodeIdx].children.push_back(i);
                    }
                }
            }

            // Phase 3: Accumulate file sizes into directories and add file children
            for (uint32_t i = 0; i < static_cast<uint32_t>(db.records.size()); ++i) {
                const auto& rec = db.records[i];
                if (!rec.isDir && rec.parentRecordIdx != 0xFFFFFFFF) {
                    auto parentIt = recordToNode.find(rec.parentRecordIdx);
                    if (parentIt != recordToNode.end()) {
                        nodes[parentIt->second].totalSize += rec.size;
                        nodes[parentIt->second].fileCount += 1;
                        nodes[parentIt->second].children.push_back(i | 0x80000000);
                    } else if (rootNodeIdx != 0xFFFFFFFF) {
                        nodes[rootNodeIdx].totalSize += rec.size;
                        nodes[rootNodeIdx].fileCount += 1;
                        nodes[rootNodeIdx].children.push_back(i | 0x80000000);
                    }
                } else if (!rec.isDir && rootNodeIdx != 0xFFFFFFFF) {
                    nodes[rootNodeIdx].totalSize += rec.size;
                    nodes[rootNodeIdx].fileCount += 1;
                    nodes[rootNodeIdx].children.push_back(i | 0x80000000);
                }
            }

            // Phase 4: Bottom-up accumulation of subdirectory sizes
            // Calculate depth for each node
            std::vector<uint32_t> depth(nodes.size(), 0);
            for (uint32_t i = 0; i < static_cast<uint32_t>(nodes.size()); ++i) {
                uint32_t d = 0;
                uint32_t current = i;
                while (nodes[current].parentNodeIdx != 0xFFFFFFFF && d < 1000) {
                    current = nodes[current].parentNodeIdx;
                    d++;
                }
                depth[i] = d;
            }

            // Sort indices by depth descending (leaves first)
            std::vector<uint32_t> sortedIndices(nodes.size());
            std::iota(sortedIndices.begin(), sortedIndices.end(), 0);
            std::sort(sortedIndices.begin(), sortedIndices.end(),
                [&](uint32_t a, uint32_t b) { return depth[a] > depth[b]; });

            // Accumulate upward
            for (uint32_t idx : sortedIndices) {
                auto& node = nodes[idx];
                // Count subdirectories (only directory children, i.e., those without MSB set)
                node.subdirCount = 0;
                for (uint32_t childIdx : node.children) {
                    if (!(childIdx & 0x80000000)) {
                        node.subdirCount += 1 + nodes[childIdx].subdirCount;
                    }
                }
                // Propagate size and file count up to parent
                if (node.parentNodeIdx != 0xFFFFFFFF) {
                    nodes[node.parentNodeIdx].totalSize += node.totalSize;
                    nodes[node.parentNodeIdx].fileCount += node.fileCount;
                }
            }

            // Phase 5: Calculate percentages
            uint64_t rootSize = (rootNodeIdx != 0xFFFFFFFF) ? nodes[rootNodeIdx].totalSize : 1;
            if (rootSize == 0) rootSize = 1;

            // Use drive size if available, otherwise use root total
            uint64_t referenceSize = (totalDriveSize > 0) ? totalDriveSize : rootSize;
            if (referenceSize == 0) referenceSize = 1;

            for (auto& node : nodes) {
                node.percentOfParent = (static_cast<double>(node.totalSize) / static_cast<double>(referenceSize)) * 100.0;
            }

            // Sort children by size descending for each node (mixing folders and files)
            for (auto& node : nodes) {
                std::sort(node.children.begin(), node.children.end(),
                    [this, &db](uint32_t a, uint32_t b) {
                        uint64_t sizeA = (a & 0x80000000) ? db.records[a & 0x7FFFFFFF].size : nodes[a].totalSize;
                        uint64_t sizeB = (b & 0x80000000) ? db.records[b & 0x7FFFFFFF].size : nodes[b].totalSize;
                        return sizeA > sizeB;
                    });
            }
        }

        [[nodiscard]] uint32_t getChildCount(uint32_t nodeIdx) const {
            if (nodeIdx >= nodes.size()) return 0;
            return static_cast<uint32_t>(nodes[nodeIdx].children.size());
        }

        [[nodiscard]] uint32_t getChild(uint32_t nodeIdx, uint32_t childPos) const {
            if (nodeIdx >= nodes.size()) return 0xFFFFFFFF;
            const auto& children = nodes[nodeIdx].children;
            if (childPos >= children.size()) return 0xFFFFFFFF;
            return children[childPos];
        }
    };
}

#endif //KIZTREE_TREEENGINE_H
