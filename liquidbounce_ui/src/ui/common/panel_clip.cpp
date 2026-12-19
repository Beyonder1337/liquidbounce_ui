#include "panel_clip.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <vector>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

namespace ui::common
{
    namespace
    {
        panel_clip_scope* panel_clip = nullptr;

        float edge_distance(ImVec2 start, ImVec2 end, ImVec2 point)
        {
            return (end.x - start.x) * (point.y - start.y) - (end.y - start.y) * (point.x - start.x);
        }

        ImDrawVert intersect_edge(const ImDrawVert& start, const ImDrawVert& end, float from, float to)
        {
            const float factor = std::clamp(from / (from - to), 0.0f, 1.0f);
            ImDrawVert  result = start;
            result.pos         = {start.pos.x + (end.pos.x - start.pos.x) * factor, start.pos.y + (end.pos.y - start.pos.y) * factor};
            result.uv          = {start.uv.x + (end.uv.x - start.uv.x) * factor, start.uv.y + (end.uv.y - start.uv.y) * factor};
            result.col         = 0;
            for (int shift = 0; shift < 32; shift += 8)
            {
                const float first  = static_cast<float>((start.col >> shift) & 255u);
                const float last   = static_cast<float>((end.col >> shift) & 255u);
                result.col        |= static_cast<ImU32>(std::lround(first + (last - first) * factor)) << shift;
            }
            return result;
        }
    }

    void panel_clip_scope::clip_draw_list(ImDrawList& source) const
    {
        const float corner_top      = m_maximum.y - m_rounding;
        const float corner_left     = m_minimum.x + m_rounding;
        const float corner_right    = m_maximum.x - m_rounding;
        const bool  is_near_corners = std::ranges::any_of(source.CmdBuffer, [&](const ImDrawCmd& command)
        {
            if (command.UserCallback || command.ClipRect.w <= corner_top || (command.ClipRect.x >= corner_left && command.ClipRect.z <= corner_right))
            {
                return false;
            }
            for (unsigned int index = command.IdxOffset; index < command.IdxOffset + command.ElemCount; index += 3)
            {
                const ImVec2 a = source.VtxBuffer[command.VtxOffset + source.IdxBuffer[index]].pos;
                const ImVec2 b = source.VtxBuffer[command.VtxOffset + source.IdxBuffer[index + 1]].pos;
                const ImVec2 c = source.VtxBuffer[command.VtxOffset + source.IdxBuffer[index + 2]].pos;
                if (std::max({a.y, b.y, c.y}) > corner_top && (std::min({a.x, b.x, c.x}) < corner_left || std::max({a.x, b.x, c.x}) > corner_right))
                {
                    return true;
                }
            }
            return false;
        });
        if (!is_near_corners)
        {
            return;
        }
        ImVector<ImDrawIdx> indices  = {};
        ImVector<ImDrawCmd> commands = {};
        indices.reserve(source.IdxBuffer.Size);
        commands.reserve(source.CmdBuffer.Size);
        std::vector<ImDrawVert> polygon = {};
        std::vector<ImDrawVert> scratch = {};
        polygon.reserve(static_cast<std::size_t>(m_outline._Path.Size) + 3);
        scratch.reserve(polygon.capacity());
        const int  original_vertex_count  = source.VtxBuffer.Size;
        const bool supports_vertex_offset = (source.Flags & ImDrawFlags_UseVtxOffset) != 0;
        bool       is_changed             = false;
        for (const ImDrawCmd& command : source.CmdBuffer)
        {
            ImDrawCmd current        = command;
            current.IdxOffset        = static_cast<unsigned int>(indices.Size);
            current.ElemCount        = 0;
            const auto select_offset = [&](unsigned int offset)
            {
                if (current.VtxOffset != offset)
                {
                    if (current.ElemCount != 0)
                    {
                        commands.push_back(current);
                        current.IdxOffset = static_cast<unsigned int>(indices.Size);
                        current.ElemCount = 0;
                    }
                    current.VtxOffset = offset;
                }
            };
            if (command.UserCallback || command.ClipRect.w <= corner_top || (command.ClipRect.x >= corner_left && command.ClipRect.z <= corner_right))
            {
                if (command.ElemCount != 0)
                {
                    const int first = indices.Size;
                    indices.resize(first + static_cast<int>(command.ElemCount));
                    std::memcpy(indices.Data + first, source.IdxBuffer.Data + command.IdxOffset, command.ElemCount * sizeof(ImDrawIdx));
                }
                current.ElemCount = command.ElemCount;
            }
            else
            {
                for (unsigned int index = command.IdxOffset; index < command.IdxOffset + command.ElemCount; index += 3)
                {
                    const std::array triangle = std::to_array({source.VtxBuffer[command.VtxOffset + source.IdxBuffer[index]], source.VtxBuffer[command.VtxOffset + source.IdxBuffer[index + 1]], source.VtxBuffer[command.VtxOffset + source.IdxBuffer[index + 2]]});
                    bool             is_cut   = false;
                    const float      bottom   = std::max({triangle[0].pos.y, triangle[1].pos.y, triangle[2].pos.y});
                    const float      left     = std::min({triangle[0].pos.x, triangle[1].pos.x, triangle[2].pos.x});
                    const float      right    = std::max({triangle[0].pos.x, triangle[1].pos.x, triangle[2].pos.x});
                    if (command.ClipRect.w > corner_top && bottom > corner_top && (left < corner_left || right > corner_right))
                    {
                        polygon.assign(triangle.begin(), triangle.end());
                        for (int edge = 0; edge < m_outline._Path.Size && !polygon.empty(); ++edge)
                        {
                            const ImVec2 start = m_outline._Path[edge];
                            const ImVec2 end   = m_outline._Path[(edge + 1) % m_outline._Path.Size];
                            scratch.clear();
                            ImDrawVert previous = polygon.back();
                            float      from     = edge_distance(start, end, previous.pos);
                            for (const ImDrawVert& vertex : polygon)
                            {
                                const float to = edge_distance(start, end, vertex.pos);
                                if ((from >= 0) != (to >= 0))
                                {
                                    scratch.push_back(intersect_edge(previous, vertex, from, to));
                                }
                                if (to >= 0)
                                {
                                    scratch.push_back(vertex);
                                }
                                else
                                {
                                    is_cut = true;
                                }
                                previous = vertex;
                                from     = to;
                            }
                            polygon.swap(scratch);
                        }
                    }
                    if (!is_cut)
                    {
                        select_offset(command.VtxOffset);
                        for (unsigned int vertex = 0; vertex < 3; ++vertex)
                        {
                            indices.push_back(source.IdxBuffer[index + vertex]);
                        }
                        current.ElemCount += 3;
                        continue;
                    }
                    is_changed = true;
                    if (polygon.size() < 3)
                    {
                        continue;
                    }
                    const int          count  = static_cast<int>(polygon.size());
                    const unsigned int first  = static_cast<unsigned int>(source.VtxBuffer.Size);
                    const unsigned int last   = first + static_cast<unsigned int>(count);
                    unsigned int       offset = command.VtxOffset;
                    if (last - offset > std::numeric_limits<ImDrawIdx>::max())
                    {
                        if (!supports_vertex_offset)
                        {
                            source.VtxBuffer.shrink(original_vertex_count);
                            source._VtxWritePtr = source.VtxBuffer.Data + original_vertex_count;
                            return;
                        }
                        offset = current.VtxOffset > offset && last - current.VtxOffset <= std::numeric_limits<ImDrawIdx>::max() ? current.VtxOffset : first;
                    }
                    select_offset(offset);
                    const ImDrawIdx base = static_cast<ImDrawIdx>(first - offset);
                    for (const ImDrawVert& vertex : polygon)
                    {
                        source.VtxBuffer.push_back(vertex);
                    }
                    for (int vertex = 1; vertex + 1 < count; ++vertex)
                    {
                        indices.push_back(base);
                        indices.push_back(static_cast<ImDrawIdx>(base + vertex));
                        indices.push_back(static_cast<ImDrawIdx>(base + vertex + 1));
                    }
                    current.ElemCount += static_cast<unsigned int>((count - 2) * 3);
                }
            }
            if (current.ElemCount != 0 || current.UserCallback)
            {
                commands.push_back(current);
            }
        }
        if (is_changed)
        {
            source.CmdBuffer.swap(commands);
            source.IdxBuffer.swap(indices);
            if (static_cast<unsigned int>(source.VtxBuffer.Size) - source._CmdHeader.VtxOffset > std::numeric_limits<ImDrawIdx>::max())
            {
                IM_ASSERT(source.Flags & ImDrawFlags_UseVtxOffset);
                source._CmdHeader.VtxOffset = static_cast<unsigned int>(source.VtxBuffer.Size);
            }
            source._VtxCurrentIdx = static_cast<unsigned int>(source.VtxBuffer.Size) - source._CmdHeader.VtxOffset;
            source.AddDrawCmd();
            source._VtxWritePtr = source.VtxBuffer.Data + source.VtxBuffer.Size;
            source._IdxWritePtr = source.IdxBuffer.Data + source.IdxBuffer.Size;
        }
    }

    panel_clip_scope::panel_clip_scope(ImVec2 minimum, ImVec2 maximum, float rounding) : m_minimum(minimum), m_maximum(maximum), m_rounding(rounding)
    {
        m_outline._SetPixelDensity(ImGui::GetPixelDensity());
        IM_ASSERT(!panel_clip);
        m_outline.PathRect(minimum, maximum, rounding, ImDrawFlags_RoundBottom);
        panel_clip = this;
    }

    panel_clip_scope::~panel_clip_scope()
    {
        panel_clip = nullptr;
        for (ImDrawList* draw_list : m_draw_lists)
        {
            clip_draw_list(*draw_list);
        }
    }

    void track_draw_list()
    {
        ImDrawList* draw_list = ImGui::GetWindowDrawList();
        if (panel_clip && std::ranges::find(panel_clip->m_draw_lists, draw_list) == panel_clip->m_draw_lists.end())
        {
            panel_clip->m_draw_lists.push_back(draw_list);
        }
    }
}
