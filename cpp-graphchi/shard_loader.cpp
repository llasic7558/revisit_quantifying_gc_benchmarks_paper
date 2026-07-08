#include "shard_loader.hpp"

#include <zlib.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>

namespace cpp_graphchi {
namespace {

// RAII file read into a byte buffer.
std::vector<uint8_t> read_file_bytes(const std::string& path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) throw std::runtime_error("cannot open " + path);
    const std::streamsize sz = f.tellg();
    f.seekg(0);
    std::vector<uint8_t> buf(static_cast<size_t>(sz < 0 ? 0 : sz));
    if (sz > 0 && !f.read(reinterpret_cast<char*>(buf.data()), sz))
        throw std::runtime_error("short read on " + path);
    return buf;
}

int64_t read_text_int(const std::string& path) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    int64_t v = 0;
    f >> v;
    if (!f) throw std::runtime_error("bad integer in " + path);
    return v;
}

// One last-vid (inclusive) per shard line.
std::vector<int32_t> read_intervals(const std::string& path, int nshards) {
    std::ifstream f(path);
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<int32_t> last;
    std::string line;
    while (last.size() < static_cast<size_t>(nshards) && std::getline(f, line)) {
        if (line.empty()) continue;
        last.push_back(static_cast<int32_t>(std::stol(line)));
    }
    if (static_cast<int>(last.size()) != nshards)
        throw std::runtime_error("intervalsjava entry count != nshards: " + path);
    return last;
}

// Concatenate all zlib blocks "0","1",... in blockdir into one flat buffer.
std::vector<uint8_t> read_edata_blockdir(const std::string& blockdir) {
    { DIR* d = ::opendir(blockdir.c_str()); if (!d) throw std::runtime_error("no blockdir " + blockdir); ::closedir(d); }
    std::vector<uint8_t> out;
    for (int block_idx = 0; ; block_idx++) {
        const std::string path = blockdir + "/" + std::to_string(block_idx);
        struct stat st;
        if (::stat(path.c_str(), &st) != 0) break;  // no more blocks
        const std::vector<uint8_t> comp = read_file_bytes(path);
        size_t dcap = 4 * 1024 * 1024;  // GraphChi 4MB block constant
        for (;;) {
            std::vector<uint8_t> dbuf(dcap);
            uLongf dlen = static_cast<uLongf>(dcap);
            const int rc = ::uncompress(dbuf.data(), &dlen, comp.data(),
                                        static_cast<uLong>(comp.size()));
            if (rc == Z_OK) { out.insert(out.end(), dbuf.begin(), dbuf.begin() + dlen); break; }
            if (rc == Z_BUF_ERROR && dcap < 64u * 1024 * 1024) { dcap *= 2; continue; }
            throw std::runtime_error("uncompress failed for " + path);
        }
    }
    return out;
}

int32_t le32(const uint8_t* p) {
    return static_cast<int32_t>(static_cast<uint32_t>(p[0]) |
        (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
        (static_cast<uint32_t>(p[3]) << 24));
}

// Parse a shard's varint .adj file into (src, dst) pairs, in edge-data order.
void parse_adj(const std::vector<uint8_t>& adj, std::vector<int32_t>& out_src,
               std::vector<int32_t>& out_dst, int64_t expected_edges) {
    size_t off = 0;
    int32_t vid = 0;
    int64_t i = 0;
    const size_t n = adj.size();
    while (off < n) {
        uint32_t count = adj[off++];
        if (count == 0) {                       // run of empty source vertices
            if (off >= n) break;
            const uint32_t skip = adj[off++];
            vid += 1 + static_cast<int32_t>(skip);
            continue;
        }
        if (count == 255) {                     // extended 32-bit count
            if (off + 4 > n) throw std::runtime_error("adj truncated (count)");
            count = static_cast<uint32_t>(le32(&adj[off])); off += 4;
        }
        for (uint32_t k = 0; k < count; k++) {
            if (off + 4 > n) throw std::runtime_error("adj truncated (dst)");
            if (i >= expected_edges) throw std::runtime_error("adj produced too many edges");
            out_src[static_cast<size_t>(i)] = vid;
            out_dst[static_cast<size_t>(i)] = le32(&adj[off]);
            off += 4; i++;
        }
        vid++;
    }
    if (i != expected_edges) throw std::runtime_error("adj edge count mismatch");
}

}  // namespace

LoadedGraph load_pre_sharded(const std::string& base, int nshards) {
    LoadedGraph g;

    // .matrixinfo: "NL NR NNZ"
    {
        const std::vector<uint8_t> mi = read_file_bytes(base + ".matrixinfo");
        std::istringstream is(std::string(mi.begin(), mi.end()));
        long long nr = 0, nc = 0, nz = 0;
        if (!(is >> nr >> nc >> nz)) throw std::runtime_error("bad matrixinfo");
        g.NL = static_cast<int32_t>(nr);
        g.NR = static_cast<int32_t>(nc);
    }

    const std::vector<int32_t> last_vid =
        read_intervals(base + "." + std::to_string(nshards) + ".intervalsjava", nshards);

    for (int k = 0; k < nshards; k++) {
        const int32_t vid_lo = (k == 0) ? 0 : last_vid[static_cast<size_t>(k) - 1] + 1;
        const int32_t vid_hi = last_vid[static_cast<size_t>(k)] + 1;  // exclusive
        MemoryShard shard(vid_lo, vid_hi);

        const std::string sfx = std::to_string(k) + "_" + std::to_string(nshards);
        const int64_t edata_bytes = read_text_int(base + ".edata_java.e4B." + sfx + ".size");
        const int64_t num_edges = edata_bytes / 4;

        const std::vector<uint8_t> edata =
            read_edata_blockdir(base + ".edata_java.e4B." + sfx + ".Z._blockdir_4194304");
        if (static_cast<int64_t>(edata.size()) != edata_bytes)
            throw std::runtime_error("edata size mismatch for shard " + std::to_string(k));

        const std::vector<uint8_t> adj = read_file_bytes(base + ".edata_java." + sfx + ".adj");

        shard.alloc_arrays(num_edges);
        parse_adj(adj, shard.src, shard.dst, num_edges);
        for (int64_t i = 0; i < num_edges; i++) {
            float w;
            std::memcpy(&w, edata.data() + i * 4, 4);  // little-endian float
            shard.weight[static_cast<size_t>(i)] = w;
        }
        shard.build_src_offsets();
        g.total_edges += num_edges;
        g.shards.push_back(std::move(shard));
    }

    g.num_vertices = last_vid[static_cast<size_t>(nshards) - 1] + 1;
    return g;
}

}  // namespace cpp_graphchi
