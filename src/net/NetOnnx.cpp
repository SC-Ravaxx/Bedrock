// The protobuf wire reader behind readOnnx (NetOnnx.h). Field numbers as onnx.proto gives them: ModelProto 7 graph,
// 8 opset_import (1 domain, 2 version); GraphProto 1 node, 5 initializer, 11 input, 12 output, 15 sparse_initializer;
// NodeProto 1 input, 2 output, 3 name, 4 op_type, 5 attribute, 6 doc_string, 7 domain, 9 metadata_props;
// AttributeProto 1 name, 2 f, 3 i, 4 s, 5 t, 7 floats, 8 ints, 13 doc_string, 20 type; TensorProto 1 dims,
// 2 data_type, 4 float_data, 5 int32_data, 7 int64_data, 8 name, 9 raw_data, 12 doc_string, 14 data_location;
// ValueInfoProto 1 name, 2 type -> 1 tensor_type -> 1 elem_type, 2 shape -> 1 dim -> 1 dim_value.
#include "NetOnnx.h"

#include <climits>
#include <cstring>

namespace SCMiner {
namespace net {

namespace {

constexpr int WIRE_VARINT = 0, WIRE_EIGHT = 1, WIRE_BYTES = 2, WIRE_FOUR = 5;
// The largest field number protobuf has
constexpr std::uint64_t WIRE_LAST_FIELD = (std::uint64_t(1) << 29) - 1;

// A run of protobuf fields: next() hands them out one by one - a number in `value` (a varint, eight bytes or four
// bytes) or a run of bytes in `bytes`, the other of the two empty; ok turns false on anything cut short
struct Wire {
    const unsigned char* p = nullptr;
    const unsigned char* end = nullptr;
    bool ok = true;

    bool more() const { return ok && p < end; }
    std::uint64_t varint() {
        std::uint64_t value = 0;
        for (int shift = 0; p < end && shift < 64; shift += 7) {
            const unsigned char byte = *p++;
            value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
            if (!(byte & 0x80)) return value;
        }
        ok = false;
        return 0;
    }
    bool next(int& field, int& type, std::uint64_t& value, Wire& bytes) {
        if (!more()) return false;
        const std::uint64_t key = varint();
        if (!ok || (key >> 3) > WIRE_LAST_FIELD) return ok = false;
        field = static_cast<int>(key >> 3);
        type = static_cast<int>(key & 7);
        value = 0;
        bytes = Wire();
        if (type == WIRE_VARINT) {
            value = varint();
        } else if (type == WIRE_EIGHT || type == WIRE_FOUR) {
            const size_t n = type == WIRE_EIGHT ? 8 : 4;
            if (static_cast<size_t>(end - p) < n) return ok = false;
            std::memcpy(&value, p, n);   // little endian, as x64 is
            p += n;
        } else if (type == WIRE_BYTES) {
            const std::uint64_t n = varint();
            if (!ok || n > static_cast<std::uint64_t>(end - p)) return ok = false;
            bytes.p = p;
            bytes.end = p + n;
            bytes.ok = true;
            p += n;
        } else {
            return ok = false;
        }
        return ok;
    }
    std::string text() const { return std::string(reinterpret_cast<const char*>(p), static_cast<size_t>(end - p)); }
    size_t size() const { return static_cast<size_t>(end - p); }
};

float floatOf(std::uint64_t bits) {
    const std::uint32_t low = static_cast<std::uint32_t>(bits);
    float value;
    std::memcpy(&value, &low, 4);
    return value;
}

// A repeated number field: one value a field, or packed into a run of bytes. False where the field is of another
// wire type or its run is cut short
bool wholesOf(int type, std::uint64_t value, Wire bytes, std::vector<std::int64_t>& out) {
    if (type == WIRE_VARINT) {
        out.push_back(static_cast<std::int64_t>(value));
        return true;
    }
    if (type != WIRE_BYTES) return false;
    while (bytes.more()) {
        const std::uint64_t one = bytes.varint();
        if (bytes.ok) out.push_back(static_cast<std::int64_t>(one));
    }
    return bytes.ok;
}

bool floatsOf(int type, std::uint64_t value, const Wire& bytes, std::vector<float>& out) {
    if (type == WIRE_FOUR) {
        out.push_back(floatOf(value));
        return true;
    }
    if (type != WIRE_BYTES || bytes.size() % 4 != 0) return false;
    const size_t n = bytes.size() / 4;
    const size_t at = out.size();
    out.resize(at + n);
    if (n) std::memcpy(out.data() + at, bytes.p, n * 4);
    return true;
}

constexpr int ONNX_FLOAT = 1, ONNX_INT32 = 6, ONNX_INT64 = 7;
// No tensor of these files comes near it; a shape whose product passes it is refused before anything is sized by it
constexpr std::int64_t MOST_NUMBERS = std::int64_t(1) << 30;

bool readTensor(Wire w, Tensor& tensor, std::string& name, std::string& error) {
    int field = 0, type = 0, dataType = 0;
    std::uint64_t value = 0;
    Wire bytes, raw;
    bool hasRaw = false;
    std::vector<std::int64_t> dims;
    tensor = Tensor();
    while (w.next(field, type, value, bytes)) {
        bool fits = true;   // the field comes in a wire type it may have
        switch (field) {
            case 1: fits = wholesOf(type, value, bytes, dims); break;
            case 2: fits = type == WIRE_VARINT, dataType = static_cast<int>(value); break;
            case 4: fits = floatsOf(type, value, bytes, tensor.f); break;
            case 5:
            case 7: fits = wholesOf(type, value, bytes, tensor.i); break;
            case 8: fits = type == WIRE_BYTES, name = bytes.text(); break;
            case 9: fits = type == WIRE_BYTES, raw = bytes, hasRaw = true; break;
            case 12: break;   // a doc string
            case 14:
                if (type != WIRE_VARINT || value != 0) {
                    return error = "a tensor kept outside the file (" + name + ")", false;
                }
                break;
            default:
                return error = "a tensor with a field the reader does not take (field " + std::to_string(field) + ")",
                       false;
        }
        if (!fits) {
            return error = "a tensor's field " + std::to_string(field) + " is not what it should be (" + name + ")",
                   false;
        }
    }
    if (!w.ok) return error = "a tensor is cut short", false;
    std::int64_t count = 1;
    for (std::int64_t d : dims) {
        if (d < 0 || d > MOST_NUMBERS) return error = "a tensor's shape is out of range (" + name + ")", false;
        tensor.shape.push_back(static_cast<int>(d));
        count *= d;
        if (count > MOST_NUMBERS) return error = "a tensor's shape is out of range (" + name + ")", false;
    }
    const size_t numbers = static_cast<size_t>(count);
    if (dataType == ONNX_FLOAT) {
        if (hasRaw) {
            if (raw.size() != numbers * 4) return error = "a float tensor's bytes do not fit its shape", false;
            tensor.f.resize(numbers);
            if (numbers) std::memcpy(tensor.f.data(), raw.p, numbers * 4);
        }
        tensor.i.clear();
    } else if (dataType == ONNX_INT32 || dataType == ONNX_INT64) {
        tensor.whole = true;
        tensor.f.clear();
        if (hasRaw) {
            const size_t width = dataType == ONNX_INT32 ? 4 : 8;
            if (raw.size() != numbers * width) {
                return error = "a whole-number tensor's bytes do not fit its shape", false;
            }
            tensor.i.resize(numbers);
            for (size_t k = 0; k < numbers; k++) {
                if (width == 4) {
                    std::int32_t v;
                    std::memcpy(&v, raw.p + 4 * k, 4);
                    tensor.i[k] = v;
                } else {
                    std::memcpy(&tensor.i[k], raw.p + 8 * k, 8);
                }
            }
        } else if (dataType == ONNX_INT32) {
            for (std::int64_t& v : tensor.i) v = static_cast<std::int32_t>(v);   // a negative int32 comes as 64 bits
        }
    } else {
        return error = "a tensor of data type " + std::to_string(dataType) + " (" + name + ")", false;
    }
    if (tensor.count() != numbers) return error = "a tensor's values do not fit its shape (" + name + ")", false;
    return true;
}

// An attribute: its name, its kind and what it holds. The kind is the file's where it gives one (it must, from
// version 3 of the format on; a value of 0 or an empty list then has no field of its own), else the kind of the one
// field the attribute fills; a field of another kind than that is an error
bool readAttribute(Wire w, OnnxAttribute& a, std::string& error) {
    int field = 0, type = 0;
    std::uint64_t value = 0;
    Wire bytes;
    std::string tensorName;
    int filled = 0;   // the kind of the value field met
    bool one = true;  // ...and no second kind beside it
    auto fills = [&](int kind) { one = one && (filled == 0 || filled == kind), filled = kind; };
    while (w.next(field, type, value, bytes)) {
        bool fits = true;   // the field comes in a wire type it may have
        switch (field) {
            case 1: fits = type == WIRE_BYTES, a.name = bytes.text(); break;
            case 2: fits = type == WIRE_FOUR, a.f = floatOf(value), fills(ATTRIBUTE_FLOAT); break;
            case 3: fits = type == WIRE_VARINT, a.i = static_cast<std::int64_t>(value), fills(ATTRIBUTE_WHOLE); break;
            case 4: fits = type == WIRE_BYTES, a.s = bytes.text(), fills(ATTRIBUTE_TEXT); break;
            case 5:
                if (type != WIRE_BYTES || !readTensor(bytes, a.tensor, tensorName, error)) {
                    if (error.empty()) error = "the attribute " + a.name + " holds no tensor";
                    return false;
                }
                fills(ATTRIBUTE_TENSOR);
                break;
            case 7: fits = floatsOf(type, value, bytes, a.floats), fills(ATTRIBUTE_FLOATS); break;
            case 8: fits = wholesOf(type, value, bytes, a.ints), fills(ATTRIBUTE_WHOLES); break;
            case 13: break;   // a doc string
            case 20: fits = type == WIRE_VARINT, a.kind = static_cast<int>(value); break;
            default:
                return error = "the attribute " + a.name + " with a field the reader does not take (field " +
                               std::to_string(field) + ")",
                       false;
        }
        if (!fits) {
            return error = "the attribute " + a.name + ": field " + std::to_string(field) +
                           " is not what it should be",
                   false;
        }
    }
    if (!w.ok) return error = "an attribute is cut short", false;
    if (a.kind == 0) a.kind = filled;
    if (!one || a.kind == 0 || (filled != 0 && filled != a.kind)) {
        return error = "the attribute " + a.name + " does not say one kind of value", false;
    }
    return true;
}

bool readNode(Wire w, OnnxNode& node, std::string& error) {
    int field = 0, type = 0;
    std::uint64_t value = 0;
    Wire bytes;
    while (w.next(field, type, value, bytes)) {
        const bool taken = field == 1 || field == 2 || field == 3 || field == 4 || field == 5 || field == 7;
        if (taken && type != WIRE_BYTES) {
            return error = "a node's field " + std::to_string(field) + " is not what it should be", false;
        }
        if (!taken && field != 6 && field != 9) {   // 6 a doc string, 9 notes for people
            return error = "a node with a field the reader does not take (field " + std::to_string(field) + ")", false;
        }
        switch (field) {
            case 1: node.inputs.push_back(bytes.text()); break;
            case 2: node.outputs.push_back(bytes.text()); break;
            case 3: node.name = bytes.text(); break;
            case 4: node.op = bytes.text(); break;
            case 5:
                node.attributes.emplace_back();
                if (!readAttribute(bytes, node.attributes.back(), error)) return false;
                break;
            case 7: {
                const std::string domain = bytes.text();
                if (!domain.empty() && domain != "ai.onnx") {
                    return error = "an operator of the domain " + domain, false;
                }
                break;
            }
            default: break;
        }
    }
    if (!w.ok) return error = "a node is cut short", false;
    return true;
}

// A graph input's or output's name, its numbers' type (0 where the file does not say) and its dimensions where the
// file gives them (-1 for one left open)
void readValueInfo(Wire w, std::string& name, int& dataType, std::vector<std::int64_t>& dims) {
    int field = 0, type = 0;
    std::uint64_t value = 0;
    Wire bytes, inner;
    while (w.next(field, type, value, bytes)) {
        if (field == 1) name = bytes.text();
        if (field != 2) continue;
        Wire typeProto = bytes;
        while (typeProto.next(field, type, value, bytes)) {
            if (field != 1) continue;
            Wire tensorType = bytes;
            while (tensorType.next(field, type, value, bytes)) {
                if (field == 1) dataType = static_cast<int>(value);
                if (field != 2) continue;
                Wire shape = bytes;
                while (shape.next(field, type, value, bytes)) {
                    if (field != 1) continue;
                    Wire dim = bytes;
                    std::int64_t size = -1;
                    while (dim.next(field, type, value, inner)) {
                        if (field == 1 && type == 0) size = static_cast<std::int64_t>(value);
                    }
                    dims.push_back(size);
                }
            }
        }
    }
}

bool readGraph(Wire w, OnnxGraph& graph, std::string& error) {
    int field = 0, type = 0;
    std::uint64_t value = 0;
    Wire bytes;
    struct Input {
        std::string name;
        int dataType = 0;
        std::vector<std::int64_t> dims;
    };
    std::vector<Input> inputs;
    while (w.next(field, type, value, bytes)) {
        if (type != 2) continue;   // every field taken below is a run of bytes
        if (field == 1) {
            graph.nodes.emplace_back();
            if (!readNode(bytes, graph.nodes.back(), error)) return false;
        } else if (field == 5) {
            Tensor tensor;
            std::string name;
            if (!readTensor(bytes, tensor, name, error)) return false;
            graph.initializers[name] = std::move(tensor);
        } else if (field == 11) {
            inputs.emplace_back();
            readValueInfo(bytes, inputs.back().name, inputs.back().dataType, inputs.back().dims);
        } else if (field == 12) {
            std::vector<std::int64_t> dims;
            int dataType = 0;
            if (!graph.output.empty()) return error = "more than one output", false;
            readValueInfo(bytes, graph.output, dataType, dims);
        } else if (field == 15) {
            return error = "sparse weights", false;
        }
    }
    if (!w.ok) return error = "the graph is cut short", false;
    for (const Input& in : inputs) {
        if (graph.initializers.count(in.name)) continue;   // older files list the weights as inputs too
        if (!graph.input.empty()) return error = "more than one input", false;
        if (in.dataType != ONNX_FLOAT) {
            return error = "an input of data type " + std::to_string(in.dataType) + " (" + in.name + ")", false;
        }
        graph.input = in.name;
        graph.inputDims = in.dims;
    }
    if (graph.input.empty() || graph.output.empty()) return error = "no input or no output", false;
    return true;
}

// The version of the standard operator set a model asks for; a set of another domain is one the engine does not know
bool readOpset(Wire w, OnnxGraph& graph, std::string& error) {
    int field = 0, type = 0;
    std::uint64_t value = 0;
    Wire bytes;
    std::string domain;
    std::int64_t version = 0;
    while (w.next(field, type, value, bytes)) {
        if (field == 1 && type == 2) domain = bytes.text();
        if (field == 2 && type == 0) version = static_cast<std::int64_t>(value);
    }
    if (!w.ok) return error = "the operator set is cut short", false;
    if (!domain.empty() && domain != "ai.onnx") return error = "an operator set of the domain " + domain, false;
    graph.opset = static_cast<int>(version);
    return true;
}

}  // namespace

const OnnxAttribute* OnnxNode::attribute(const char* called) const {
    for (const OnnxAttribute& a : attributes) {
        if (a.name == called) return &a;
    }
    return nullptr;
}

std::int64_t OnnxNode::whole(const char* called, std::int64_t otherwise) const {
    const OnnxAttribute* a = attribute(called);
    return a ? a->i : otherwise;
}

float OnnxNode::number(const char* called, float otherwise) const {
    const OnnxAttribute* a = attribute(called);
    return a ? a->f : otherwise;
}

// The exporters write "to the end" as the largest int64: a number past int's range stays at int's end
std::vector<int> OnnxNode::wholes(const char* called) const {
    std::vector<int> out;
    if (const OnnxAttribute* a = attribute(called)) {
        for (std::int64_t v : a->ints) {
            out.push_back(static_cast<int>(v > INT_MAX ? INT_MAX : v < INT_MIN ? INT_MIN : v));
        }
    }
    return out;
}

bool readOnnx(const void* data, size_t size, OnnxGraph& graph, std::string& error) {
    graph = OnnxGraph();
    Wire w;
    w.p = static_cast<const unsigned char*>(data);
    w.end = w.p + size;
    int field = 0, type = 0;
    std::uint64_t value = 0;
    Wire bytes;
    bool found = false;
    while (w.next(field, type, value, bytes)) {
        if (type != 2) continue;   // the producer's numbers
        if (field == 8 && !readOpset(bytes, graph, error)) return false;
        if (field != 7) continue;
        if (!readGraph(bytes, graph, error)) return false;
        found = true;
    }
    if (!w.ok || !found) return error = "no ONNX model in these bytes", false;
    return true;
}

}  // namespace net
}  // namespace SCMiner
