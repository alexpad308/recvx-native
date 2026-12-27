#pragma once

#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/runtime/room_resource.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <new>
#include <type_traits>
#include <vector>

namespace recvx::cnk {

// C 解码器在参数校验后整块清零。这里仅分配存储，任何失败都不交出节点。
inline std::unique_ptr<RecvxRoomGeometry> decode_node(const RecvxRoomResourceView &view,
    unsigned node, char *error, size_t error_size)
{
    static_assert(std::is_trivial_v<RecvxRoomGeometry>);
    std::unique_ptr<RecvxRoomGeometry> decoded(new (std::nothrow) RecvxRoomGeometry);
    if (!decoded) {
        if (error && error_size) std::snprintf(error, error_size, "room geometry allocation failed");
        return nullptr;
    }
    if (recvx_room_decode_geometry(&view, node, decoded.get(), error, error_size) != RECVX_ROOM_OK)
        return nullptr;
    return decoded;
}

// 只检查当前批次，后续批次出错时保留已提交的前缀。
inline bool valid_counts(const RecvxRoomGeometry &mesh)
{
    return mesh.vertex_count <= std::size(mesh.vertices) &&
           mesh.index_count <= std::size(mesh.indices) &&
           mesh.batch_count <= std::size(mesh.batches);
}

inline bool valid_batch(const RecvxRoomGeometry &mesh, unsigned number)
{
    if (!valid_counts(mesh) || number >= mesh.batch_count) return false;
    const auto &batch = mesh.batches[number];
    return batch.first_index <= mesh.index_count &&
           batch.index_count <= mesh.index_count - batch.first_index &&
           batch.index_count % 3u == 0;
}

// 工作区只留容量和派生数值。每次进入节点都重置首用标记，包括换视图和同帧重绘。
// 角点只借给当前批次同步使用，延迟绘制和快照必须自行保存副本。
class NodeScratch {
    std::vector<RoomVertex> positions_;
    std::vector<RoomVertex> corners_;
    uint8_t ready_[RECVX_ROOM_GEOMETRY_MAX_VERTICES];
public:
    bool begin(const RecvxRoomGeometry &mesh)
    {
        if (!valid_counts(mesh)) return false;
        try {
            if (positions_.size() < mesh.vertex_count) positions_.resize(mesh.vertex_count);
        } catch (const std::bad_alloc &) {
            return false;
        }
        std::memset(ready_, 0, mesh.vertex_count);
        return true;
    }

    RoomVertex *positions() { return positions_.data(); }
    RoomVertex *corners() { return corners_.data(); }

    // 衣服拟合需要精确的节点长度。只在确实拟合时缩短容器。
    std::vector<RoomVertex> &fit_positions(unsigned count)
    {
        positions_.resize(count);
        return positions_;
    }

    // 按原索引顺序首次变换或采雾。接缝共享位置，每个角点仍使用自己的 UV。
    // 已提前处理全部顶点的模型特效传入 nullptr，保留其采雾顺序。
    template<class FirstUse>
    bool expand(const RecvxRoomGeometry &mesh, unsigned number, FirstUse first_use,
                unsigned *invalid_corner = nullptr)
    {
        if (!valid_batch(mesh, number) || positions_.size() < mesh.vertex_count) {
            std::fprintf(stderr, "Native boundary failure: boundary=cnk.geometry.batch batch=%u "
                "vertices=%u indices=%u batches=%u\n", number, mesh.vertex_count, mesh.index_count, mesh.batch_count);
            return false;
        }
        const auto &batch = mesh.batches[number];
        try {
            if (corners_.size() < batch.index_count) corners_.resize(batch.index_count);
        } catch (const std::bad_alloc &) {
            return false;
        }
        RoomVertex *const src = positions_.data();
        RoomVertex *const dst = corners_.data();
        for (unsigned i = 0; i < batch.index_count; ++i) {
            const unsigned at = batch.first_index + i;
            const unsigned index = mesh.indices[at];
            if (index >= mesh.vertex_count) {
                if (invalid_corner) *invalid_corner = at;
                std::fprintf(stderr, "Native boundary failure: boundary=cnk.geometry.vertex-index "
                    "batch=%u corner=%u index=%u vertices=%u\n", number, at, index, mesh.vertex_count);
                return false;
            }
            if constexpr (!std::is_same_v<FirstUse, std::nullptr_t>) {
                if (!ready_[index]) {
                    if (!first_use(index, src[index])) return false;
                    ready_[index] = 1;
                }
            } else {
                (void)first_use;
            }
            dst[i] = src[index];
            dst[i].u = mesh.corner_uv[at][0];
            dst[i].v = mesh.corner_uv[at][1];
        }
        return true;
    }
};

inline RoomVertex rigid(const RecvxRoomGeometryVertex &v, const float *m)
{
    return {v.x*m[0]+v.y*m[4]+v.z*m[8]+m[12],
            v.x*m[1]+v.y*m[5]+v.z*m[9]+m[13],
            v.x*m[2]+v.y*m[6]+v.z*m[10]+m[14],
            v.nx*m[0]+v.ny*m[4]+v.nz*m[8],
            v.nx*m[1]+v.ny*m[5]+v.nz*m[9],
            v.nx*m[2]+v.ny*m[6]+v.nz*m[10]};
}

// 主地图和镜面采集的法线使用世界矩阵线性部分的逆转置，保留父节点缩放。
struct MapTransform {
    float normal[9];

    bool prepare(const float *m)
    {
        for (unsigned i = 0; i < 3u; ++i) {
            const unsigned a = ((i+1u)%3u)*4u, b = ((i+2u)%3u)*4u;
            normal[i*3u]   = m[a+1u]*m[b+2u] - m[a+2u]*m[b+1u];
            normal[i*3u+1] = m[a+2u]*m[b] - m[a]*m[b+2u];
            normal[i*3u+2] = m[a]*m[b+1u] - m[a+1u]*m[b];
        }
        const float det = m[0]*normal[0] + m[1]*normal[1] + m[2]*normal[2];
        if (!std::isfinite(det) || std::abs(det) < 1e-12f) return false;
        for (float &value : normal) value /= det;
        return true;
    }

    RoomVertex apply(const RecvxRoomGeometryVertex &v, const float *m) const
    {
        return {v.x*m[0]+v.y*m[4]+v.z*m[8]+m[12],
                v.x*m[1]+v.y*m[5]+v.z*m[9]+m[13],
                v.x*m[2]+v.y*m[6]+v.z*m[10]+m[14],
                v.nx*normal[0]+v.ny*normal[3]+v.nz*normal[6],
                v.nx*normal[1]+v.ny*normal[4]+v.nz*normal[7],
                v.nx*normal[2]+v.ny*normal[5]+v.nz*normal[8]};
    }
};

inline bool sample_fog(RoomVertex &v, const RecvxRoomCameraView &camera,
                       const RecvxRoomFogState *fog, bool enabled, char *error, size_t size)
{
    // 行向量投影的裁剪 W 是视图 Z。关闭雾效也保留原采样器的有限值检查。
    const float *p = camera.view_projection;
    const float z = v.x*p[3] + v.y*p[7] + v.z*p[11] + p[15];
    return recvx_room_fog_sample(fog, z, enabled, &v.fog, error, size) == RECVX_ROOM_OK;
}

// 直接绘制只读所需的前缀。普通 CNK 批次由解码容量约束，旧提交路径上限为 65535。
inline const uint16_t *linear_indices()
{
    static_assert(RECVX_ROOM_GEOMETRY_MAX_INDICES <= 65535u);
    struct LinearIndices {
        uint16_t values[65535];
        LinearIndices()
        {
            for (uint32_t i = 0; i < std::size(values); ++i) values[i] = static_cast<uint16_t>(i);
        }
    };
    static const LinearIndices linear;
    return linear.values;
}

}
