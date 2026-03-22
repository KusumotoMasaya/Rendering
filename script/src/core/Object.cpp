#include "core/Object.h"
#include "third_party/meshoptimizer/meshoptimizer.h"
#include "core/Meshlet.h"
#include "core/MeshletRenderer.h"
#include "core/TextureManager.h"

#include <vector>
#include <cstdint>
#include <cstring>
#include <cassert>
#include <limits>
#include <algorithm>
#include <numeric>
#include <unordered_map>
#include <cmath>
#include <DirectXMath.h>
#include <queue>

#ifdef small
#undef small
#endif

namespace
{
    // -------------------------
    // Union-Find
    // -------------------------
    struct UnionFind
    {
        std::vector<uint32_t> parent;
        std::vector<uint32_t> rnk;

        explicit UnionFind(size_t n) : parent(n), rnk(n, 0)
        {
            for (uint32_t i = 0; i < n; ++i) parent[i] = i;
        }

        uint32_t find(uint32_t x)
        {
            while (parent[x] != x)
            {
                parent[x] = parent[parent[x]];
                x = parent[x];
            }
            return x;
        }

        void unite(uint32_t a, uint32_t b)
        {
            a = find(a);
            b = find(b);
            if (a == b) return;

            if (rnk[a] < rnk[b]) std::swap(a, b);
            parent[b] = a;
            if (rnk[a] == rnk[b]) ++rnk[a];
        }
    };

    static float Clamp01(float x)
    {
        if (x < 0.f) return 0.f;
        if (x > 1.f) return 1.f;
        return x;
    }

    // -------------------------
    // Position quantization key (epsilon weld)
    // -------------------------
    struct PosQKey
    {
        int32_t x, y, z;
        bool operator==(const PosQKey& o) const { return x == o.x && y == o.y && z == o.z; }
    };

    struct PosQKeyHash
    {
        size_t operator()(const PosQKey& k) const noexcept
        {
            size_t h = 1469598103934665603ull;
            auto mix = [&](int32_t v)
            {
                h ^= (uint32_t)v + 0x9e3779b9u + (h << 6) + (h >> 2);
            };
            mix(k.x); mix(k.y); mix(k.z);
            return h;
        }
    };

    // -------------------------
    // Grid cell key (nearby query)
    // -------------------------
    struct CellKey
    {
        int32_t x, y, z;
        bool operator==(const CellKey& o) const { return x == o.x && y == o.y && z == o.z; }
    };

    struct CellKeyHash
    {
        size_t operator()(const CellKey& k) const noexcept
        {
            size_t h = 1469598103934665603ull;
            auto mix = [&](int32_t v)
            {
                h ^= (uint32_t)v + 0x9e3779b9u + (h << 6) + (h >> 2);
            };
            mix(k.x); mix(k.y); mix(k.z);
            return h;
        }
    };

    // -------------------------
    // Vec3 helpers
    // -------------------------
    struct Vec3 { float x, y, z; };

    static Vec3 V3(float x, float y, float z) { return Vec3{ x,y,z }; }
    static Vec3 add(const Vec3& a, const Vec3& b) { return V3(a.x + b.x, a.y + b.y, a.z + b.z); }
    static Vec3 sub(const Vec3& a, const Vec3& b) { return V3(a.x - b.x, a.y - b.y, a.z - b.z); }
    static Vec3 mul(const Vec3& a, float s) { return V3(a.x * s, a.y * s, a.z * s); }
    static float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    static Vec3 cross(const Vec3& a, const Vec3& b)
    {
        return V3(a.y * b.z - a.z * b.y,
                  a.z * b.x - a.x * b.z,
                  a.x * b.y - a.y * b.x);
    }
    static float len2(const Vec3& a) { return dot(a, a); }
    static float len(const Vec3& a) { return std::sqrt(len2(a)); }
    static Vec3 normalize(const Vec3& a)
    {
        const float l = len(a);
        if (l <= 1.0e-20f) return V3(0, 0, 0);
        return mul(a, 1.0f / l);
    }

    static float AabbDiag2(const float mn[3], const float mx[3])
    {
        const float dx = mx[0] - mn[0];
        const float dy = mx[1] - mn[1];
        const float dz = mx[2] - mn[2];
        return dx * dx + dy * dy + dz * dz;
    }

    static float AabbDist2(const float aMin[3], const float aMax[3], const float bMin[3], const float bMax[3])
    {
        auto axisDist = [](float amin, float amax, float bmin, float bmax) -> float
        {
            if (amax < bmin) return (bmin - amax);
            if (bmax < amin) return (amin - bmax);
            return 0.0f; // overlap
        };
        const float dx = axisDist(aMin[0], aMax[0], bMin[0], bMax[0]);
        const float dy = axisDist(aMin[1], aMax[1], bMin[1], bMax[1]);
        const float dz = axisDist(aMin[2], aMax[2], bMin[2], bMax[2]);
        return dx * dx + dy * dy + dz * dz;
    }

    static void AssignWindowID_PerWindow(
        const std::vector<MeshletRenderer::MeshletVertex>& vertices,
        const std::vector<unsigned int>& indices,
        bool enablePositionWeld,
        float positionEpsilon,
        std::vector<uint32_t>& outWindowIDs // size = vertices.size(), 0xffffffffu = unused
    )
    {
        outWindowIDs.clear();

        if (vertices.empty()) return;
        if (indices.empty() || (indices.size() % 3) != 0) return;

        const uint32_t vcount = (uint32_t)vertices.size();
        const uint32_t triCount = (uint32_t)(indices.size() / 3);
        if (triCount == 0) return;

        outWindowIDs.assign(vcount, 0xffffffffu);

        std::vector<std::vector<uint32_t>> vertToTris(vcount);
        for (uint32_t t = 0; t < triCount; ++t)
        {
            const unsigned int i0 = indices[t * 3 + 0];
            const unsigned int i1 = indices[t * 3 + 1];
            const unsigned int i2 = indices[t * 3 + 2];
            if (i0 >= vcount || i1 >= vcount || i2 >= vcount) continue;

            vertToTris[i0].push_back(t);
            vertToTris[i1].push_back(t);
            vertToTris[i2].push_back(t);
        }

        UnionFind uf(triCount);

        // 共有インデックス頂点で union
        for (uint32_t v = 0; v < vcount; ++v)
        {
            const auto& tris = vertToTris[v];
            if (tris.size() <= 1) continue;
            const uint32_t base = tris[0];
            for (size_t k = 1; k < tris.size(); ++k)
                uf.unite(base, tris[k]);
        }

        // 同一位置Weld（epsilon）
        if (enablePositionWeld)
        {
            const float eps = std::max(positionEpsilon, 1.0e-12f);
            const float inv = 1.0f / eps;

            std::unordered_map<PosQKey, std::vector<uint32_t>, PosQKeyHash> buckets;
            buckets.reserve(vertices.size() * 2);

            for (uint32_t v = 0; v < vcount; ++v)
            {
                const float* p = vertices[v].position;
                const int32_t qx = (int32_t)std::lround(p[0] * inv);
                const int32_t qy = (int32_t)std::lround(p[1] * inv);
                const int32_t qz = (int32_t)std::lround(p[2] * inv);
                buckets[PosQKey{ qx, qy, qz }].push_back(v);
            }

            for (auto& kv : buckets)
            {
                const auto& vs = kv.second;

                uint32_t firstTri = 0xffffffffu;
                for (uint32_t v : vs)
                {
                    if (!vertToTris[v].empty())
                    {
                        firstTri = vertToTris[v][0];
                        break;
                    }
                }
                if (firstTri == 0xffffffffu) continue;

                for (uint32_t v : vs)
                {
                    const auto& tris = vertToTris[v];
                    for (uint32_t t : tris)
                        uf.unite(firstTri, t);
                }
            }
        }

        // root と “各連結成分の最小三角形index”
        std::vector<uint32_t> rootOfTri(triCount);
        std::vector<uint32_t> minTriOfRoot(triCount, 0xffffffffu);

        for (uint32_t t = 0; t < triCount; ++t)
        {
            const uint32_t r = uf.find(t);
            rootOfTri[t] = r;
            minTriOfRoot[r] = std::min(minTriOfRoot[r], t);
        }

        // tri を (componentMinTri, triIndex) でソート（決定的）
        std::vector<uint32_t> order(triCount);
        for (uint32_t t = 0; t < triCount; ++t) order[t] = t;

        std::sort(order.begin(), order.end(),
                  [&](uint32_t a, uint32_t b)
        {
            const uint32_t ra = rootOfTri[a];
            const uint32_t rb = rootOfTri[b];
            const uint32_t ka = minTriOfRoot[ra];
            const uint32_t kb = minTriOfRoot[rb];
            if (ka != kb) return ka < kb;
            return a < b;
        });

        // 成分ごとにユニーク頂点を集め、同一 windowID を割当
        std::vector<uint32_t> stamp(vcount, 0xffffffffu);

        uint32_t windowIDCounter = 0;
        uint32_t i = 0;

        while (i < triCount)
        {
            const uint32_t t0 = order[i];
            const uint32_t key0 = minTriOfRoot[rootOfTri[t0]];

            uint32_t j = i + 1;
            while (j < triCount)
            {
                const uint32_t tj = order[j];
                if (minTriOfRoot[rootOfTri[tj]] != key0) break;
                ++j;
            }

            std::vector<uint32_t> uniqueVerts;
            uniqueVerts.reserve((j - i) * 2);

            for (uint32_t k = i; k < j; ++k)
            {
                const uint32_t t = order[k];
                const unsigned int vids[3] = {
                    indices[t * 3 + 0],
                    indices[t * 3 + 1],
                    indices[t * 3 + 2]
                };

                for (int a = 0; a < 3; ++a)
                {
                    const uint32_t v = (uint32_t)vids[a];
                    if (v >= vcount) continue;

                    if (stamp[v] != windowIDCounter)
                    {
                        stamp[v] = windowIDCounter;
                        uniqueVerts.push_back(v);
                    }
                }
            }

            for (uint32_t v : uniqueVerts)
                outWindowIDs[v] = windowIDCounter;

            ++windowIDCounter;
            i = j;
        }
    }

    static void GroupNearbyWindowsAndNormalizeUV(
        std::vector<MeshletRenderer::MeshletVertex>& vertices,
        const std::vector<unsigned int>& indices,
        const std::vector<uint32_t>& windowIDs // size = vertices.size()
    )
    {
        if (vertices.empty()) return;
        if (indices.empty() || (indices.size() % 3) != 0) return;

        const uint32_t vcount = (uint32_t)vertices.size();
        const uint32_t triCount = (uint32_t)(indices.size() / 3);
        if (windowIDs.size() != vertices.size()) return;

        for (auto& v : vertices) v.windowGroupID = 0xffffffffu;

        // ---- indices から windowCount を確定 ----
        uint32_t maxWid = 0;
        bool anyWindow = false;
        for (uint32_t t = 0; t < triCount; ++t)
        {
            const unsigned int vids[3] = { indices[t * 3 + 0], indices[t * 3 + 1], indices[t * 3 + 2] };
            for (int a = 0; a < 3; ++a)
            {
                const uint32_t vi = (uint32_t)vids[a];
                if (vi >= vcount) continue;
                const uint32_t wid = windowIDs[vi];
                if (wid == 0xffffffffu) continue;
                anyWindow = true;
                maxWid = std::max(maxWid, wid);
            }
        }
        if (!anyWindow) return;
        const uint32_t windowCount = maxWid + 1;

        // ---- windowID -> ユニーク頂点リスト ----
        std::vector<std::vector<uint32_t>> winVerts(windowCount);
        std::vector<uint32_t> vstamp(vcount, 0xffffffffu);

        for (uint32_t t = 0; t < triCount; ++t)
        {
            const unsigned int vids[3] = { indices[t * 3 + 0], indices[t * 3 + 1], indices[t * 3 + 2] };
            for (int a = 0; a < 3; ++a)
            {
                const uint32_t vi = (uint32_t)vids[a];
                if (vi >= vcount) continue;

                const uint32_t wid = windowIDs[vi];
                if (wid == 0xffffffffu) continue;

                if (vstamp[vi] != wid)
                {
                    vstamp[vi] = wid;
                    winVerts[wid].push_back(vi);
                }
            }
        }

        // ---- window 情報 ----
        struct WinInfo
        {
            bool used = false;

            float cx = 0, cy = 0, cz = 0;
            float minp[3], maxp[3];
            float diag = 0;

            // 元UV範囲（正規化用）
            float uMin = 0, uMax = 0, vMin = 0, vMax = 0;

            bool planeValid = false;
            Vec3 n{ 0,0,0 };   // unit normal
            float d = 0;       // plane: dot(n,p)+d=0
            float thickness = 0;
        };

        auto computePlaneFallback = [&](const std::vector<uint32_t>& vs, Vec3& outN) -> bool
        {
            for (size_t a = 0; a < vs.size(); ++a)
            {
                const float* P0 = vertices[vs[a]].position;
                Vec3 p0 = V3(P0[0], P0[1], P0[2]);

                for (size_t b = a + 1; b < vs.size(); ++b)
                {
                    const float* P1 = vertices[vs[b]].position;
                    Vec3 p1 = V3(P1[0], P1[1], P1[2]);
                    if (len2(sub(p1, p0)) < 1.0e-12f) continue;

                    for (size_t c = b + 1; c < vs.size(); ++c)
                    {
                        const float* P2 = vertices[vs[c]].position;
                        Vec3 p2 = V3(P2[0], P2[1], P2[2]);

                        Vec3 nn = cross(sub(p1, p0), sub(p2, p0));
                        if (len2(nn) > 1.0e-12f)
                        {
                            outN = normalize(nn);
                            return true;
                        }
                    }
                }
            }
            return false;
        };

        std::vector<WinInfo> win(windowCount);
        std::vector<uint32_t> usedWids;
        usedWids.reserve(windowCount);

        std::vector<float> diags;
        diags.reserve(windowCount);

        for (uint32_t wid = 0; wid < windowCount; ++wid)
        {
            const auto& vs = winVerts[wid];
            if (vs.empty()) continue;

            float minp[3] = { std::numeric_limits<float>::infinity(),
                               std::numeric_limits<float>::infinity(),
                               std::numeric_limits<float>::infinity() };
            float maxp[3] = { -std::numeric_limits<float>::infinity(),
                              -std::numeric_limits<float>::infinity(),
                              -std::numeric_limits<float>::infinity() };

            float uMin = std::numeric_limits<float>::infinity();
            float vMin = std::numeric_limits<float>::infinity();
            float uMax = -std::numeric_limits<float>::infinity();
            float vMax = -std::numeric_limits<float>::infinity();

            Vec3 nSum{ 0,0,0 };

            for (uint32_t vi : vs)
            {
                const float* p = vertices[vi].position;
                minp[0] = std::min(minp[0], p[0]); maxp[0] = std::max(maxp[0], p[0]);
                minp[1] = std::min(minp[1], p[1]); maxp[1] = std::max(maxp[1], p[1]);
                minp[2] = std::min(minp[2], p[2]); maxp[2] = std::max(maxp[2], p[2]);

                const float u = vertices[vi].uv[0];
                const float v = vertices[vi].uv[1];
                uMin = std::min(uMin, u); vMin = std::min(vMin, v);
                uMax = std::max(uMax, u); vMax = std::max(vMax, v);

                const float* nn = vertices[vi].normal;
                Vec3 nv = V3(nn[0], nn[1], nn[2]);
                if (len2(nv) > 1.0e-12f) nSum = add(nSum, normalize(nv));
            }

            const float dx = maxp[0] - minp[0];
            const float dy = maxp[1] - minp[1];
            const float dz = maxp[2] - minp[2];

            WinInfo info{};
            info.used = true;

            info.minp[0] = minp[0]; info.minp[1] = minp[1]; info.minp[2] = minp[2];
            info.maxp[0] = maxp[0]; info.maxp[1] = maxp[1]; info.maxp[2] = maxp[2];
            info.cx = (minp[0] + maxp[0]) * 0.5f;
            info.cy = (minp[1] + maxp[1]) * 0.5f;
            info.cz = (minp[2] + maxp[2]) * 0.5f;
            info.diag = std::sqrt(dx * dx + dy * dy + dz * dz);

            info.uMin = uMin; info.uMax = uMax;
            info.vMin = vMin; info.vMax = vMax;

            Vec3 n = normalize(nSum);
            bool planeValid = (len2(n) > 1.0e-12f);
            if (!planeValid) planeValid = computePlaneFallback(vs, n);

            info.planeValid = planeValid;
            if (planeValid)
            {
                info.n = n;
                const Vec3 c = V3(info.cx, info.cy, info.cz);
                info.d = -dot(n, c);

                float th = 0.0f;
                for (uint32_t vi : vs)
                {
                    const float* p = vertices[vi].position;
                    const Vec3 pp = V3(p[0], p[1], p[2]);
                    const float dist = std::fabs(dot(n, pp) + info.d);
                    th = std::max(th, dist);
                }
                info.thickness = th;
            }

            win[wid] = info;
            usedWids.push_back(wid);
            diags.push_back(info.diag);
        }

        if (usedWids.empty()) return;

        // 基準スケール（中央値）
        {
            const size_t mid = diags.size() / 2;
            std::nth_element(diags.begin(), diags.begin() + mid, diags.end());
        }
        float medianDiag = diags[diags.size() / 2];
        if (medianDiag <= 0.f) medianDiag = 1.0e-4f;

        // -------------------------
        // Parameters (Phase1 only)
        // -------------------------
        constexpr float    kNeighborRadiusFactor = 1.0f;
        constexpr float    kMaxExtentFactor = 5.0f;
        constexpr uint32_t kMaxAtomsPerCluster = 64;

        // plane constraints
        constexpr float kPlaneCosThreshold = 0.97f;
        const float planeSlack = std::max(medianDiag * 0.002f, 1.0e-6f);

        const float neighborRadius = std::max(medianDiag * kNeighborRadiusFactor, 1.0e-4f);
        const float neighborRadius2 = neighborRadius * neighborRadius;

        const float maxExtent = std::max(medianDiag * kMaxExtentFactor, neighborRadius);
        const float maxExtent2 = maxExtent * maxExtent;

        const float atomGap = medianDiag * 0.6f;
        const float atomGap2 = atomGap * atomGap;

        const float atomCellSize = atomGap;
        const float atomInvCell = 1.0f / atomCellSize;

        auto toAtomCell = [&](float x, float y, float z) -> CellKey
        {
            return CellKey{
                (int32_t)std::floor(x * atomInvCell),
                (int32_t)std::floor(y * atomInvCell),
                (int32_t)std::floor(z * atomInvCell)
            };
        };

        std::unordered_map<CellKey, std::vector<uint32_t>, CellKeyHash> atomGrid;
        atomGrid.reserve(usedWids.size() * 2);

        for (uint32_t wid : usedWids)
            atomGrid[toAtomCell(win[wid].cx, win[wid].cy, win[wid].cz)].push_back(wid);

        UnionFind ufAtom(windowCount);
        std::vector<uint8_t> isUsed(windowCount, 0);
        for (uint32_t wid : usedWids) isUsed[wid] = 1;

        auto normalOk = [&](uint32_t a, uint32_t b) -> bool
        {
            const bool va = win[a].planeValid;
            const bool vb = win[b].planeValid;
            if (!va || !vb) return true;
            const float c = std::fabs(dot(win[a].n, win[b].n));
            return c >= kPlaneCosThreshold;
        };

        for (uint32_t a : usedWids)
        {
            const CellKey c = toAtomCell(win[a].cx, win[a].cy, win[a].cz);

            for (int z = -1; z <= 1; ++z)
                for (int y = -1; y <= 1; ++y)
                    for (int x = -1; x <= 1; ++x)
                    {
                        CellKey nc{ c.x + x, c.y + y, c.z + z };
                        auto it = atomGrid.find(nc);
                        if (it == atomGrid.end()) continue;

                        for (uint32_t b : it->second)
                        {
                            if (a == b) continue;

                            const float d2 = AabbDist2(win[a].minp, win[a].maxp, win[b].minp, win[b].maxp);
                            if (d2 > atomGap2) continue;

                            if (!normalOk(a, b)) continue;

                            ufAtom.unite(a, b);
                        }
                    }
        }

        std::unordered_map<uint32_t, uint32_t> rootToAtom;
        rootToAtom.reserve(usedWids.size() * 2);

        struct AtomInfo
        {
            std::vector<uint32_t> wids;
            float cx = 0, cy = 0, cz = 0;
            float minp[3], maxp[3];

            float uMin = 0, uMax = 0, vMin = 0, vMax = 0;

            bool planeValid = false;
            Vec3 nAcc{ 0,0,0 };
            float thickness = 0;
        };

        std::vector<AtomInfo> atoms;
        atoms.reserve(usedWids.size());

        auto initAtom = [&](AtomInfo& a, uint32_t wid)
        {
            a.wids.clear();
            a.wids.push_back(wid);

            a.minp[0] = win[wid].minp[0]; a.minp[1] = win[wid].minp[1]; a.minp[2] = win[wid].minp[2];
            a.maxp[0] = win[wid].maxp[0]; a.maxp[1] = win[wid].maxp[1]; a.maxp[2] = win[wid].maxp[2];
            a.cx = win[wid].cx; a.cy = win[wid].cy; a.cz = win[wid].cz;

            a.uMin = win[wid].uMin; a.uMax = win[wid].uMax;
            a.vMin = win[wid].vMin; a.vMax = win[wid].vMax;

            a.planeValid = win[wid].planeValid;
            a.nAcc = win[wid].planeValid ? win[wid].n : V3(0, 0, 0);
            a.thickness = win[wid].thickness;
        };

        auto addToAtom = [&](AtomInfo& a, uint32_t wid)
        {
            a.wids.push_back(wid);

            a.minp[0] = std::min(a.minp[0], win[wid].minp[0]);
            a.minp[1] = std::min(a.minp[1], win[wid].minp[1]);
            a.minp[2] = std::min(a.minp[2], win[wid].minp[2]);

            a.maxp[0] = std::max(a.maxp[0], win[wid].maxp[0]);
            a.maxp[1] = std::max(a.maxp[1], win[wid].maxp[1]);
            a.maxp[2] = std::max(a.maxp[2], win[wid].maxp[2]);

            a.uMin = std::min(a.uMin, win[wid].uMin);
            a.uMax = std::max(a.uMax, win[wid].uMax);
            a.vMin = std::min(a.vMin, win[wid].vMin);
            a.vMax = std::max(a.vMax, win[wid].vMax);

            if (win[wid].planeValid)
            {
                a.planeValid = true;
                a.nAcc = add(a.nAcc, win[wid].n);
            }
            a.thickness = std::max(a.thickness, win[wid].thickness);
        };

        std::sort(usedWids.begin(), usedWids.end());

        for (uint32_t wid : usedWids)
        {
            const uint32_t r = ufAtom.find(wid);

            auto it = rootToAtom.find(r);
            if (it == rootToAtom.end())
            {
                const uint32_t atomIdx = (uint32_t)atoms.size();
                rootToAtom.emplace(r, atomIdx);

                AtomInfo a{};
                initAtom(a, wid);
                atoms.push_back(std::move(a));
            }
            else
            {
                addToAtom(atoms[it->second], wid);
            }
        }

        for (auto& a : atoms)
        {
            a.cx = (a.minp[0] + a.maxp[0]) * 0.5f;
            a.cy = (a.minp[1] + a.maxp[1]) * 0.5f;
            a.cz = (a.minp[2] + a.maxp[2]) * 0.5f;
        }

        if (atoms.empty()) return;

        // ============================================================
        // Phase1: Atom を近傍＋同一平面＋extent でクラスタ
        // ============================================================
        const float cellSize = neighborRadius;
        const float invCell = 1.0f / cellSize;

        auto toCell = [&](float x, float y, float z) -> CellKey
        {
            return CellKey{
                (int32_t)std::floor(x * invCell),
                (int32_t)std::floor(y * invCell),
                (int32_t)std::floor(z * invCell)
            };
        };

        std::unordered_map<CellKey, std::vector<uint32_t>, CellKeyHash> grid;
        grid.reserve(atoms.size() * 2);

        for (uint32_t ai = 0; ai < (uint32_t)atoms.size(); ++ai)
            grid[toCell(atoms[ai].cx, atoms[ai].cy, atoms[ai].cz)].push_back(ai);

        struct Cluster
        {
            std::vector<uint32_t> atomIndices;
            float minp[3], maxp[3];
            Vec3 nAcc{ 0,0,0 };
            float thickness = 0;

            Vec3 center() const
            {
                return V3((minp[0] + maxp[0]) * 0.5f,
                          (minp[1] + maxp[1]) * 0.5f,
                          (minp[2] + maxp[2]) * 0.5f);
            }
            Vec3 normal() const { return normalize(nAcc); }
        };

        auto canAddAtomExtent = [&](const Cluster& c, const AtomInfo& a) -> bool
        {
            float mn[3] = {
                std::min(c.minp[0], a.minp[0]),
                std::min(c.minp[1], a.minp[1]),
                std::min(c.minp[2], a.minp[2])
            };
            float mx[3] = {
                std::max(c.maxp[0], a.maxp[0]),
                std::max(c.maxp[1], a.maxp[1]),
                std::max(c.maxp[2], a.maxp[2])
            };
            return AabbDiag2(mn, mx) <= maxExtent2;
        };

        auto coplanarWithCluster = [&](const Cluster& c, const AtomInfo& a) -> bool
        {
            if (!a.planeValid) return false;

            const Vec3 cn = c.normal();
            if (len2(cn) <= 1.0e-12f) return false;

            const Vec3 an = normalize(a.nAcc);
            if (len2(an) <= 1.0e-12f) return false;

            const float cosv = std::fabs(dot(cn, an));
            if (cosv < kPlaneCosThreshold) return false;

            const Vec3 cc = c.center();
            const float cd = -dot(cn, cc);

            const Vec3 ac = V3(a.cx, a.cy, a.cz);
            const float dist = std::fabs(dot(cn, ac) + cd);

            const float tol = planeSlack + c.thickness + a.thickness;
            return dist <= tol;
        };

        std::vector<uint8_t> assignedAtom(atoms.size(), 0);
        std::vector<Cluster> clusters;
        clusters.reserve(atoms.size());

        std::vector<uint32_t> atomOrder(atoms.size());
        for (uint32_t i = 0; i < (uint32_t)atoms.size(); ++i) atomOrder[i] = i;

        auto atomMinWid = [&](uint32_t ai) -> uint32_t
        {
            uint32_t m = 0xffffffffu;
            for (uint32_t w : atoms[ai].wids) m = std::min(m, w);
            return m;
        };

        std::sort(atomOrder.begin(), atomOrder.end(), [&](uint32_t a, uint32_t b)
        {
            const uint32_t ma = atomMinWid(a);
            const uint32_t mb = atomMinWid(b);
            if (ma != mb) return ma < mb;
            return a < b;
        });

        for (uint32_t seedAtom : atomOrder)
        {
            if (assignedAtom[seedAtom]) continue;

            Cluster c{};

            if (!atoms[seedAtom].planeValid)
            {
                c.atomIndices.push_back(seedAtom);
                c.minp[0] = atoms[seedAtom].minp[0]; c.minp[1] = atoms[seedAtom].minp[1]; c.minp[2] = atoms[seedAtom].minp[2];
                c.maxp[0] = atoms[seedAtom].maxp[0]; c.maxp[1] = atoms[seedAtom].maxp[1]; c.maxp[2] = atoms[seedAtom].maxp[2];
                c.nAcc = V3(0, 0, 0);
                c.thickness = atoms[seedAtom].thickness;

                assignedAtom[seedAtom] = 1;
                clusters.push_back(std::move(c));
                continue;
            }

            std::queue<uint32_t> q;

            c.atomIndices.push_back(seedAtom);
            c.minp[0] = atoms[seedAtom].minp[0]; c.minp[1] = atoms[seedAtom].minp[1]; c.minp[2] = atoms[seedAtom].minp[2];
            c.maxp[0] = atoms[seedAtom].maxp[0]; c.maxp[1] = atoms[seedAtom].maxp[1]; c.maxp[2] = atoms[seedAtom].maxp[2];
            c.nAcc = normalize(atoms[seedAtom].nAcc);
            c.thickness = atoms[seedAtom].thickness;

            assignedAtom[seedAtom] = 1;
            q.push(seedAtom);

            while (!q.empty() && (uint32_t)c.atomIndices.size() < kMaxAtomsPerCluster)
            {
                const uint32_t from = q.front();
                q.pop();

                const AtomInfo& af = atoms[from];
                const CellKey cell = toCell(af.cx, af.cy, af.cz);

                for (int dz = -1; dz <= 1; ++dz)
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                        {
                            CellKey nc{ cell.x + dx, cell.y + dy, cell.z + dz };
                            auto it = grid.find(nc);
                            if (it == grid.end()) continue;

                            for (uint32_t other : it->second)
                            {
                                if (assignedAtom[other]) continue;

                                const AtomInfo& ao = atoms[other];
                                if (!ao.planeValid) continue;

                                const float ox = ao.cx - af.cx;
                                const float oy = ao.cy - af.cy;
                                const float oz = ao.cz - af.cz;
                                const float d2 = ox * ox + oy * oy + oz * oz;
                                if (d2 > neighborRadius2) continue;

                                if (!canAddAtomExtent(c, ao)) continue;
                                if (!coplanarWithCluster(c, ao)) continue;

                                assignedAtom[other] = 1;

                                c.minp[0] = std::min(c.minp[0], ao.minp[0]);
                                c.minp[1] = std::min(c.minp[1], ao.minp[1]);
                                c.minp[2] = std::min(c.minp[2], ao.minp[2]);

                                c.maxp[0] = std::max(c.maxp[0], ao.maxp[0]);
                                c.maxp[1] = std::max(c.maxp[1], ao.maxp[1]);
                                c.maxp[2] = std::max(c.maxp[2], ao.maxp[2]);

                                c.nAcc = add(c.nAcc, normalize(ao.nAcc));
                                c.thickness = std::max(c.thickness, ao.thickness);

                                c.atomIndices.push_back(other);
                                q.push(other);

                                if ((uint32_t)c.atomIndices.size() >= kMaxAtomsPerCluster) break;
                            }
                            if ((uint32_t)c.atomIndices.size() >= kMaxAtomsPerCluster) break;
                        }
            }

            clusters.push_back(std::move(c));
        }

        // ============================================================
        // Finalize: assign windowGroupID + normalize UV per group
        // ============================================================
        uint32_t groupID = 0;

        for (auto& c : clusters)
        {
            float uMin = std::numeric_limits<float>::infinity();
            float vMin = std::numeric_limits<float>::infinity();
            float uMax = -std::numeric_limits<float>::infinity();
            float vMax = -std::numeric_limits<float>::infinity();

            for (uint32_t ai : c.atomIndices)
            {
                for (uint32_t wid : atoms[ai].wids)
                {
                    for (uint32_t vi : winVerts[wid])
                    {
                        vertices[vi].windowGroupID = groupID;

                        const float u = vertices[vi].uv[0];
                        const float v = vertices[vi].uv[1];
                        uMin = std::min(uMin, u); vMin = std::min(vMin, v);
                        uMax = std::max(uMax, u); vMax = std::max(vMax, v);
                    }
                }
            }

            float du = uMax - uMin;
            float dv = vMax - vMin;
            if (du < 1.0e-8f) du = 1.0f;
            if (dv < 1.0e-8f) dv = 1.0f;

            for (uint32_t ai : c.atomIndices)
            {
                for (uint32_t wid : atoms[ai].wids)
                {
                    for (uint32_t vi : winVerts[wid])
                    {
                        float u = (vertices[vi].uv[0] - uMin) / du;
                        float v = (vertices[vi].uv[1] - vMin) / dv;
                        vertices[vi].uv[0] = Clamp01(u);
                        vertices[vi].uv[1] = Clamp01(v);
                    }
                }
            }

            ++groupID;
        }
    }
}

//------------------------------------------------------------
// glTF
//------------------------------------------------------------
void Object::Initialize(GltfAsset* asset)
{
    // --- meshlet の上限（NV推奨） ---
    const size_t MaxVertices = 64;
    const size_t MinTriangles = 32;   // 4の倍数必須
    const size_t MaxTriangles = 124;  // 4の倍数必須
    const float  ConeWeight = 0.0f;
    const float  SplitFactor = 2.0f;

    constexpr bool   kEnableOverdrawOptimize = false;
    constexpr float  kOverdrawThreshold = 1.05f;

    static_assert(offsetof(MeshletRenderer::MeshletVertex, position) == 0,
                  "MeshletVertex must start with position (float3).");

    uint32_t buildingIDCounter = 0;

    std::vector<Meshlet> allMeshlets;
    std::vector<MeshletGroup> allMeshletGroups;
    std::vector<unsigned int> allMeshletVertices;
    std::vector<unsigned char> allMeshletTriangles;
    std::vector<MeshletRenderer::MeshletVertex> allVertices;

    for (auto& primitive : asset->primitives)
    {
        if (primitive.indices.empty() || (primitive.indices.size() % 3) != 0 || primitive.positions.empty())
            continue;

        //============================
        // 0) インターリーブ頂点（ゼロ初期化必須）
        //============================
        std::vector<MeshletRenderer::MeshletVertex> vertices;
        vertices.reserve(primitive.positions.size());

        const size_t vcount = primitive.positions.size();

        for (size_t i = 0; i < vcount; ++i)
        {
            MeshletRenderer::MeshletVertex v{};

            v.position[0] = primitive.positions[i][0];
            v.position[1] = primitive.positions[i][1];
            v.position[2] = primitive.positions[i][2];

            if (i < primitive.normals.size())
            {
                v.normal[0] = primitive.normals[i][0];
                v.normal[1] = primitive.normals[i][1];
                v.normal[2] = primitive.normals[i][2];
            }
            else { v.normal[0] = 0; v.normal[1] = 1; v.normal[2] = 0; }

            if (i < primitive.uvs.size())
            {
                v.uv[0] = primitive.uvs[i][0];
                v.uv[1] = primitive.uvs[i][1];
            }
            else { v.uv[0] = 0; v.uv[1] = 0; }

            if (i < primitive.tangents.size())
            {
                v.tangent[0] = primitive.tangents[i][0];
                v.tangent[1] = primitive.tangents[i][1];
                v.tangent[2] = primitive.tangents[i][2];
                v.tangent[3] = primitive.tangents[i][3];
            }
            else { v.tangent[0] = 1; v.tangent[1] = 0; v.tangent[2] = 0; v.tangent[3] = 1; }

            v.buildingID = 0xffffffffu;
            v.windowGroupID = 0xffffffffu;

            vertices.emplace_back(v);
        }

        //============================
        // 1) indices を uint32 に
        //============================
        std::vector<unsigned int> indices;
        indices.reserve(primitive.indices.size());
        for (auto idx : primitive.indices)
            indices.push_back(static_cast<unsigned int>(idx));

        for (unsigned int idx : indices)
        {
            if (idx >= vertices.size())
            {
                indices.clear();
                break;
            }
        }
        if (indices.empty())
            continue;

        //============================
        // 2) リマップ（重複頂点除去）
        //============================
        std::vector<unsigned int> remap(vertices.size());
        const size_t uniqueVertexCount = meshopt_generateVertexRemap(
            remap.data(),
            indices.data(),
            indices.size(),
            vertices.data(),
            vertices.size(),
            sizeof(MeshletRenderer::MeshletVertex)
        );

        std::vector<unsigned int> indicesRemap(indices.size());
        std::vector<MeshletRenderer::MeshletVertex> verticesRemap(uniqueVertexCount);

        meshopt_remapIndexBuffer(indicesRemap.data(), indices.data(), indices.size(), remap.data());
        meshopt_remapVertexBuffer(verticesRemap.data(), vertices.data(), vertices.size(),
                                  sizeof(MeshletRenderer::MeshletVertex), remap.data());

        indices.swap(indicesRemap);
        vertices.swap(verticesRemap);

        //============================
        // 3) Vertex cache 最適化
        //============================
        meshopt_optimizeVertexCache(indices.data(), indices.data(), indices.size(), vertices.size());

        //============================
        // 4) Overdraw（任意）
        //============================
        if constexpr (kEnableOverdrawOptimize)
        {
            std::vector<unsigned int> indicesOD(indices.size());
            meshopt_optimizeOverdraw(
                indicesOD.data(),
                indices.data(),
                indices.size(),
                reinterpret_cast<const float*>(vertices.data()),
                vertices.size(),
                sizeof(MeshletRenderer::MeshletVertex),
                kOverdrawThreshold
            );
            indices.swap(indicesOD);
        }

        //============================
        // 5) Vertex fetch 最適化
        //============================
        {
            std::vector<MeshletRenderer::MeshletVertex> verticesFetch(vertices.size());
            const size_t finalVertexCount = meshopt_optimizeVertexFetch(
                verticesFetch.data(),
                indices.data(),
                indices.size(),
                vertices.data(),
                vertices.size(),
                sizeof(MeshletRenderer::MeshletVertex)
            );
            verticesFetch.resize(finalVertexCount);
            vertices.swap(verticesFetch);
        }

        //============================
        // 6) テクスチャロード
        //============================
        int albedoTex = -1;
        int normalTex = -1;
        int emissiveTex = -1;
        int metallicRoughnessTex = -1;

        auto LoadTexture = [&](size_t textureIndex, float factor[4]) -> int
        {
            if (textureIndex == GltfTexture::InvalidIndex) return -1;

            auto& texture = asset->textures[textureIndex];
            if (texture.imageIndex == GltfImage::InvalidIndex) return -1;

            auto& image = asset->images[texture.imageIndex];
            if (image.bufferViewIndex == GltfBufferView::InvalidIndex) return -1;

            auto& bufferView = asset->bufferViews[image.bufferViewIndex];
            if (bufferView.bufferIndex == GltfBuffer::InvalidIndex) return -1;

            auto& buffer = asset->buffers[bufferView.bufferIndex];

            const size_t byteOffset = bufferView.byteOffset;
            const size_t byteLength = bufferView.byteLength;

            if (byteOffset + byteLength > buffer.bytes.size()) return -1;

            return TextureManager::LoadFromMemory(
                asset->path.parent_path() / "texture" / image.name.c_str(),
                reinterpret_cast<const uint8_t*>(buffer.bytes.data() + byteOffset),
                byteLength,
                factor
            );
        };

        if (primitive.materialIndex != GltfMaterial::InvalidIndex)
        {
            auto& material = asset->materials[primitive.materialIndex];

            // base color
            {
                float factor[4] = {
                    material.baseColorFactor[0],
                    material.baseColorFactor[1],
                    material.baseColorFactor[2],
                    material.baseColorFactor[3],
                };
                albedoTex = LoadTexture(material.baseColorTextureIndex, factor);
            }
            // normal
            {
                float factor[4] = { 1,1,1,1 };
                normalTex = LoadTexture(material.normalTextureIndex, factor);
            }
            // emissive
            {
                float factor[4] = {
                    material.emissiveFactor[0],
                    material.emissiveFactor[1],
                    material.emissiveFactor[2],
                    material.emissiveStrength
                };
                emissiveTex = LoadTexture(material.emissiveTextureIndex, factor);
            }
            // metallic-roughness
            {
                float factor[4] = { material.metallicFactor, material.roughnessFactor, 0, 0 };
                metallicRoughnessTex = LoadTexture(material.metallicRoughnessTextureIndex, factor);
            }
        }

        if (albedoTex == -1)
        {
            for (auto& v : vertices) v.buildingID = buildingIDCounter;

            std::vector<uint32_t> windowIDs;
            AssignWindowID_PerWindow(vertices, indices, /*enablePositionWeld=*/true, /*positionEpsilon=*/1e-5f, windowIDs);
            GroupNearbyWindowsAndNormalizeUV(vertices, indices, windowIDs);

            ++buildingIDCounter;
        }
        else
        {
            for (auto& v : vertices)
            {
                v.buildingID = 0xffffffffu;
                v.windowGroupID = 0xffffffffu;
            }
        }

        //============================
        // 7) Meshlet 構築（+ trim）
        //============================
        const size_t maxMeshlets = meshopt_buildMeshletsBound(indices.size(), MaxVertices, MinTriangles);

        std::vector<meshopt_Meshlet> optMeshlets(maxMeshlets);
        std::vector<unsigned int> meshletVertices(indices.size());
        std::vector<unsigned char> meshletTriangles(indices.size() + maxMeshlets * 3);

        size_t meshletCount = meshopt_buildMeshletsFlex(
            optMeshlets.data(),
            meshletVertices.data(),
            meshletTriangles.data(),
            indices.data(),
            indices.size(),
            reinterpret_cast<const float*>(vertices.data()),
            vertices.size(),
            sizeof(MeshletRenderer::MeshletVertex),
            MaxVertices,
            MinTriangles,
            MaxTriangles,
            ConeWeight,
            SplitFactor
        );

        if (meshletCount == 0)
            continue;

        optMeshlets.resize(meshletCount);

        {
            const meshopt_Meshlet& last = optMeshlets.back();
            meshletVertices.resize(last.vertex_offset + last.vertex_count);
            meshletTriangles.resize(last.triangle_offset + last.triangle_count * 3);
        }

        //============================
        // 8) meshlet 最適化 + bounds
        //============================
        std::vector<Meshlet> meshlets;
        meshlets.reserve(meshletCount);

        std::vector<meshopt_Bounds> bounds(meshletCount);

        for (size_t i = 0; i < meshletCount; ++i)
        {
            meshopt_Meshlet& mopt = optMeshlets[i];

            meshopt_optimizeMeshlet(
                &meshletVertices[mopt.vertex_offset],
                &meshletTriangles[mopt.triangle_offset],
                mopt.triangle_count,
                mopt.vertex_count
            );

            bounds[i] = meshopt_computeMeshletBounds(
                &meshletVertices[mopt.vertex_offset],
                &meshletTriangles[mopt.triangle_offset],
                mopt.triangle_count,
                reinterpret_cast<const float*>(vertices.data()),
                vertices.size(),
                sizeof(MeshletRenderer::MeshletVertex)
            );

            Meshlet out{};
            out.meshlet = mopt;
            out.meshlet.triangle_offset /= 3;
            out.bounds = bounds[i];

            out.albedoTextureIndex = albedoTex;
            out.normalTextureIndex = normalTex;
            out.emissiveTextureIndex = emissiveTex;
            out.metallicRoughnessTextureIndex = metallicRoughnessTex;

            meshlets.emplace_back(out);
        }

        //============================
        // 9) MeshletGroup 生成
        //============================
        std::vector<MeshletGroup> meshletGroups;
        {
            std::vector<unsigned int> clusterIndices;
            clusterIndices.reserve(meshletVertices.size());
            std::vector<unsigned int> clusterIndexCounts(meshletCount);

            for (size_t i = 0; i < meshletCount; ++i)
            {
                const meshopt_Meshlet& m = meshlets[i].meshlet;
                clusterIndexCounts[i] = m.vertex_count;
                clusterIndices.insert(
                    clusterIndices.end(),
                    meshletVertices.begin() + m.vertex_offset,
                    meshletVertices.begin() + m.vertex_offset + m.vertex_count);
            }

            std::vector<unsigned int> partitions(meshletCount);
            const size_t partitionCount = meshopt_partitionClusters(
                partitions.data(),
                clusterIndices.data(),
                clusterIndices.size(),
                clusterIndexCounts.data(),
                meshletCount,
                reinterpret_cast<const float*>(vertices.data()),
                vertices.size(),
                sizeof(MeshletRenderer::MeshletVertex),
                MeshletRenderer::GroupSize);

            std::vector<size_t> order(meshletCount);
            std::iota(order.begin(), order.end(), 0);
            std::stable_sort(order.begin(), order.end(),
                             [&](size_t a, size_t b) { return partitions[a] < partitions[b]; });

            std::vector<Meshlet> sortedMeshlets(meshletCount);
            std::vector<unsigned int> sortedPartitions(meshletCount);
            for (size_t i = 0; i < meshletCount; ++i)
            {
                sortedMeshlets[i] = meshlets[order[i]];
                sortedPartitions[i] = partitions[order[i]];
            }
            meshlets.swap(sortedMeshlets);

            size_t base = 0;
            while (base < meshletCount)
            {
                size_t end = base + 1;
                while (end < meshletCount && sortedPartitions[end] == sortedPartitions[base])
                    ++end;

                MeshletGroup group{};
                group.baseMeshlet = static_cast<uint32_t>(base);
                group.meshletCount = static_cast<uint32_t>(end - base);

                std::vector<float> centers;
                centers.reserve(group.meshletCount * 3);
                std::vector<float> radii;
                radii.reserve(group.meshletCount);

                DirectX::XMVECTOR coneAxis = DirectX::XMVectorZero();
                float minCutoff = 1.0f;

                for (size_t i = base; i < end; ++i)
                {
                    const meshopt_Bounds& b = meshlets[i].bounds;
                    centers.push_back(b.center[0]);
                    centers.push_back(b.center[1]);
                    centers.push_back(b.center[2]);
                    radii.push_back(b.radius);

                    coneAxis = DirectX::XMVectorAdd(
                        coneAxis,
                        DirectX::XMLoadFloat3(reinterpret_cast<const DirectX::XMFLOAT3*>(b.cone_axis))
                    );
                    minCutoff = std::min(minCutoff, b.cone_cutoff);
                }

                meshopt_Bounds gBounds = meshopt_computeSphereBounds(
                    centers.data(),
                    centers.size() / 3,
                    sizeof(float) * 3,
                    radii.data(),
                    sizeof(float));

                group.center = DirectX::XMFLOAT3(gBounds.center[0], gBounds.center[1], gBounds.center[2]);
                group.radius = gBounds.radius;

                coneAxis = DirectX::XMVector3Normalize(coneAxis);
                DirectX::XMStoreFloat3(&group.coneAxis, coneAxis);
                group.coneCutoff = minCutoff;

                meshletGroups.emplace_back(group);
                base = end;
            }

            (void)partitionCount;
        }

        const size_t baseMeshlet = allMeshlets.size();
        const size_t baseMeshletVertex = allMeshletVertices.size();
        const size_t baseTriangle = allMeshletTriangles.size() / 3;
        const size_t baseVertex = allVertices.size();

        for (auto& meshlet : meshlets)
        {
            meshlet.meshlet.vertex_offset += static_cast<unsigned int>(baseMeshletVertex);
            meshlet.meshlet.triangle_offset += static_cast<unsigned int>(baseTriangle);
        }

        for (auto& group : meshletGroups)
        {
            group.baseMeshlet += static_cast<uint32_t>(baseMeshlet);
        }

        for (auto& index : meshletVertices)
        {
            index += static_cast<unsigned int>(baseVertex);
        }

        allMeshlets.insert(allMeshlets.end(), meshlets.begin(), meshlets.end());
        allMeshletGroups.insert(allMeshletGroups.end(), meshletGroups.begin(), meshletGroups.end());
        allMeshletVertices.insert(allMeshletVertices.end(), meshletVertices.begin(), meshletVertices.end());
        allMeshletTriangles.insert(allMeshletTriangles.end(), meshletTriangles.begin(), meshletTriangles.end());
        allVertices.insert(allVertices.end(), vertices.begin(), vertices.end());
    }

    if (!allMeshlets.empty())
    {
        MeshletRenderer::Registry(
            std::move(allMeshlets),
            std::move(allMeshletGroups),
            std::move(allMeshletVertices),
            std::move(allMeshletTriangles),
            allVertices
        );
    }

    delete asset;
}
