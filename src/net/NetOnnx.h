// The .onnx files as the engine reads them (NetModel.h): the nodes with their attributes, the weights (initializers
// and Constant nodes' tensors), the graph's input and output - through a protobuf wire reader for the fields these
// graphs use, so the exe needs no protobuf library. What says nothing about the numbers - names, doc strings, the
// producer - it passes over; what could change them and is not known to it (a tensor type other than float, int32
// and int64, a field of an attribute, a tensor or a node it does not take, an operator set of another domain) is an
// error that names it, never a guess.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace SCMiner {
namespace net {

// Numbers in a shape: floats, or the whole numbers of the graphs' shape arithmetic (kept as int64)
struct Tensor {
    std::vector<int> shape;   // empty: one number
    bool whole = false;
    std::vector<float> f;
    std::vector<std::int64_t> i;
    size_t count() const { return whole ? i.size() : f.size(); }
};

// What an attribute holds, numbered as onnx.proto numbers AttributeProto's types
enum AttributeKind : int {
    ATTRIBUTE_FLOAT = 1,
    ATTRIBUTE_WHOLE = 2,
    ATTRIBUTE_TEXT = 3,
    ATTRIBUTE_TENSOR = 4,
    ATTRIBUTE_FLOATS = 6,
    ATTRIBUTE_WHOLES = 7,
};

struct OnnxAttribute {
    std::string name;
    int kind = 0;             // an AttributeKind: as the file says, else by the one field it fills
    float f = 0.0f;
    std::int64_t i = 0;
    std::string s;
    std::vector<float> floats;
    std::vector<std::int64_t> ints;
    Tensor tensor;
};

// A node's attributes are read by the kind the operator gives them: the plan checks every attribute's name and kind
// before it asks for one (NetPlan.cpp, attributesKnown)
struct OnnxNode {
    std::string op;
    std::string name;
    std::vector<std::string> inputs, outputs;
    std::vector<OnnxAttribute> attributes;

    const OnnxAttribute* attribute(const char* called) const;
    std::int64_t whole(const char* called, std::int64_t otherwise) const;
    float number(const char* called, float otherwise) const;
    std::vector<int> wholes(const char* called) const;   // empty where the node has none; each held inside int
};

struct OnnxGraph {
    std::vector<OnnxNode> nodes;
    std::map<std::string, Tensor> initializers;
    std::string input;                    // the one input that is no initializer
    std::vector<std::int64_t> inputDims;  // as the file says; below 1 where it leaves one open
    std::string output;
    int opset = 0;                        // the version of the standard operator set the file asks for
};

// The graph of a model in ONNX bytes; false with the reason in `error`
bool readOnnx(const void* bytes, size_t size, OnnxGraph& graph, std::string& error);

}  // namespace net
}  // namespace SCMiner
