// Algorithm transliterated from Apache Lucene 9.7.0,
//   lucene/core/src/java/org/apache/lucene/util/fst/ByteSequenceOutputs.java
// Original: (c) The Apache Software Foundation. Apache License 2.0.

#include "ByteSequenceOutputs.hpp"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <sstream>
#include <stdexcept>

namespace lucene::util::fst {

// Static constant: empty BytesRef used as the NO_OUTPUT sentinel.
const lucene::BytesRef ByteSequenceOutputs::NO_OUTPUT{};

ByteSequenceOutputs& ByteSequenceOutputs::getSingleton() {
    static ByteSequenceOutputs instance;
    return instance;
}

lucene::BytesRef ByteSequenceOutputs::common(
        const lucene::BytesRef& output1,
        const lucene::BytesRef& output2) {
    assert(output1.length >= 0);
    assert(output2.length >= 0);

    int pos1 = output1.offset;
    int pos2 = output2.offset;
    int stopAt1 = pos1 + std::min(output1.length, output2.length);

    while (pos1 < stopAt1) {
        if (output1.bytes[pos1] != output2.bytes[pos2]) {
            break;
        }
        ++pos1;
        ++pos2;
    }

    if (pos1 == output1.offset) {
        // No common prefix.
        return NO_OUTPUT;
    } else if (pos1 == output1.offset + output1.length) {
        // output1 is a prefix of output2 — return output1 (shares storage).
        return output1;
    } else if (pos2 == output2.offset + output2.length) {
        // output2 is a prefix of output1 — return output2.
        return output2;
    } else {
        return lucene::BytesRef(output1.bytes, output1.offset,
                                pos1 - output1.offset);
    }
}

lucene::BytesRef ByteSequenceOutputs::subtract(
        const lucene::BytesRef& output,
        const lucene::BytesRef& inc) {
    assert(output.length >= 0);
    assert(inc.length >= 0);

    // For ByteSequenceOutputs, NO_OUTPUT is semantically the empty byte sequence;
    // checking length==0 is equivalent to and more portable than Java's reference equality.
    if (inc.length == 0) {
        return output;
    }

    // inc must be a prefix of output.
    assert(inc.length <= output.length);
    assert(inc.length > 0);

    if (inc.length == output.length) {
        return NO_OUTPUT;
    }
    return lucene::BytesRef(output.bytes, output.offset + inc.length,
                            output.length - inc.length);
}

lucene::BytesRef ByteSequenceOutputs::add(
        const lucene::BytesRef& prefix,
        const lucene::BytesRef& output) {
    if (prefix.length == 0) {
        return output;
    }
    if (output.length == 0) {
        return prefix;
    }

    // Concatenate prefix + output into a fresh BytesRef.
    lucene::BytesRef result(prefix.length + output.length);
    std::memcpy(result.bytes.data(),
                prefix.bytes.data() + prefix.offset,
                static_cast<size_t>(prefix.length));
    std::memcpy(result.bytes.data() + prefix.length,
                output.bytes.data() + output.offset,
                static_cast<size_t>(output.length));
    result.length = prefix.length + output.length;
    return result;
}

void ByteSequenceOutputs::write(
        const lucene::BytesRef& output,
        lucene::store::DataOutput& out) {
    assert(output.length >= 0);
    out.writeVInt(output.length);
    if (output.length > 0) {
        out.writeBytes(output.bytes.data() + output.offset,
                       static_cast<size_t>(output.length));
    }
}

void ByteSequenceOutputs::skipOutput(lucene::store::DataInput& in) {
    const int32_t len = in.readVInt();
    if (len != 0) {
        in.skipBytes(static_cast<size_t>(len));
    }
}

lucene::BytesRef ByteSequenceOutputs::read(lucene::store::DataInput& in) {
    const int32_t len = in.readVInt();
    if (len == 0) {
        return NO_OUTPUT;
    }
    lucene::BytesRef output(len);
    in.readBytes(output.bytes.data(), static_cast<size_t>(len));
    output.length = len;
    return output;
}

const lucene::BytesRef& ByteSequenceOutputs::getNoOutput() {
    return NO_OUTPUT;
}

std::string ByteSequenceOutputs::outputToString(
        const lucene::BytesRef& output) {
    // Produce a hex-like debug string: [xx yy zz ...]
    std::ostringstream ss;
    ss << "[";
    for (int i = 0; i < output.length; ++i) {
        if (i > 0) ss << " ";
        char buf[4];
        std::snprintf(buf, sizeof(buf), "%02x",
                      static_cast<unsigned>(
                          output.bytes[output.offset + i]));
        ss << buf;
    }
    ss << "]";
    return ss.str();
}

int64_t ByteSequenceOutputs::ramBytesUsed(const lucene::BytesRef& output) {
    // Shallow object overhead (approximation) + byte array.
    return static_cast<int64_t>(sizeof(lucene::BytesRef) +
                                 output.bytes.size());
}

std::string ByteSequenceOutputs::toString() const {
    return "ByteSequenceOutputs";
}

}  // namespace lucene::util::fst
