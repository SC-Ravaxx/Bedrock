// loadOnnx (NetModel.h): the plan of a model, for the input shape its file fixes. In order: the file's nodes and
// weights (NetOnnx.h); the constants; the graphs' hardswish - Add 3, Clip 0..6, Mul, Div 6 - joined into one node;
// the nodes in the file's order, each one a step, a post op on the step that made its input, or - the shape
// arithmetic, which is constant once the input's shape is - worked out on the spot; the working buffers.
// The engine never guesses: an operator, an attribute, a data type or a shape it does not know ends the load with a
// message that names it.
#include "NetFloatMode.h"
#include "NetOnnx.h"
#include "NetPlan.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <initializer_list>
#include <map>
#include <string>

namespace SCMiner {
namespace net {

namespace {

// The operator sets the engine's reading of the operators holds for: the line nets come in set 9, the panel finder
// in set 13, and between the two no operator the engine takes changes its meaning in a way the checks below miss
constexpr int OPSET_FIRST = 9, OPSET_LAST = 13;
// No value of these nets comes near it: a shape whose product passes it is refused
constexpr long long MOST_NUMBERS = 1LL << 28;

bool countOf(const std::vector<int>& shape, size_t& count) {
    long long n = 1;
    for (int d : shape) {
        if (d < 1) return false;
        n *= d;
        if (n > MOST_NUMBERS) return false;
    }
    count = static_cast<size_t>(n);
    return true;
}

std::string shapeText(const std::vector<int>& shape) {
    std::string text = "[";
    for (size_t i = 0; i < shape.size(); i++) text += (i ? ", " : "") + std::to_string(shape[i]);
    return text + "]";
}

// The most values one Concat may join. The line nets' Concats join two to five (seven nodes in each net; the finder
// has none); a file that asks for more than this is not one of the engine's nets
constexpr size_t CONCAT_INPUTS_MOST = 64;

// The narrowest picture dnn takes its loop by columns for (below it another loop of its own, which the engine does
// not follow)
constexpr int COLUMNS_NARROWEST = 18;

// Whether a depthwise window is summed by its columns (NetRun.cpp, depthwiseByColumns) and not tap by tap: where
// dnn does on a CPU with AVX - three by three, at most two columns a step, at most one row and one column of
// padding at the top and the left - so that the two round alike
bool sumsByColumns(int kh, int kw, int sw, int pt, int pl, int W) {
    return kh == 3 && kw == 3 && sw <= 2 && pt <= 1 && pl <= 1 && W >= COLUMNS_NARROWEST;
}

class Builder {
public:
    Builder(OnnxGraph& graph, Model& model, std::string& error) : g_(graph), m_(model), error_(error) {}
    bool build();

private:
    OnnxGraph& g_;
    Model& m_;
    std::string& error_;
    std::map<std::string, int> valueOf_;      // a value of numbers by its name
    std::map<std::string, Tensor> wholes_;    // a value of the shape arithmetic by its name
    std::map<std::string, int> readers_;      // how many nodes read a name; the graph's output adds one
    std::map<std::string, std::vector<size_t>> readBy_;   // the nodes that read a name, as the file has them
    std::vector<char> folded_;                // per node: a batch normalisation that went into its convolution
    std::vector<int> madeBy_;                 // per value: the step that writes it, or -1
    std::vector<int> rawOf_;                  // per value: its constant's place in raw_, or -1
    std::deque<std::vector<float>> raw_;      // the constants as the file gives them
    std::vector<char> rawKept_;               // ...which of them the run reads
    std::vector<char> joined_;                // per node: part of a hardswish, taken with its last node
    std::vector<std::string> hardswishOf_;    // per node: the value a hardswish ending here works on

    bool fail(const OnnxNode& node, const std::string& what) {
        const std::string name = !node.outputs.empty() ? node.outputs[0] : node.name;
        error_ = "the operator " + node.op + (name.empty() ? "" : " (" + name + ")") + ": " + what;
        return false;
    }
    // An attribute of an operator, and the kind of value it holds
    struct Known {
        const char* name;
        AttributeKind kind;
    };
    // The node has every attribute of `needed` and beside them none but those of `allowed`, each of the kind given
    // - as these graphs write the operator. The needed ones can then be asked for by name and kind
    bool attributesAre(const OnnxNode& node, std::initializer_list<Known> needed,
                       std::initializer_list<Known> allowed = {}) {
        for (const OnnxAttribute& a : node.attributes) {
            const Known* found = nullptr;
            for (const Known& k : needed) {
                if (a.name == k.name) found = &k;
            }
            for (const Known& k : allowed) {
                if (a.name == k.name) found = &k;
            }
            if (!found) return fail(node, "the attribute " + a.name + " is not known");
            if (a.kind != found->kind) return fail(node, "the attribute " + a.name + " holds another kind of value");
        }
        for (const Known& k : needed) {
            if (!node.attribute(k.name)) return fail(node, std::string("the attribute ") + k.name + " is missing");
        }
        return true;
    }
    bool inputs(const OnnxNode& node, size_t least, size_t most) {
        if (node.inputs.size() >= least && node.inputs.size() <= most && node.outputs.size() == 1) return true;
        return fail(node, std::to_string(node.inputs.size()) + " inputs and " + std::to_string(node.outputs.size()) +
                              " outputs are not known");
    }
    int addValue(const std::vector<int>& shape) {
        Value v;
        v.shape = shape;
        countOf(shape, v.count);
        m_.values.push_back(v);
        madeBy_.push_back(-1);
        rawOf_.push_back(-1);
        return static_cast<int>(m_.values.size()) - 1;
    }
    bool addConstant(const std::string& name, Tensor&& tensor) {
        if (valueOf_.count(name) || wholes_.count(name)) return error_ = "two values named " + name, false;
        if (tensor.whole) {
            wholes_[name] = std::move(tensor);
            return true;
        }
        size_t count = 0;
        if (!countOf(tensor.shape, count)) return error_ = "the constant " + name + " has no numbers", false;
        const int v = addValue(tensor.shape);
        raw_.push_back(std::move(tensor.f));
        rawKept_.push_back(0);
        rawOf_[v] = static_cast<int>(raw_.size()) - 1;
        m_.values[v].fixed = raw_.back().data();
        valueOf_[name] = v;
        return true;
    }
    bool isConstant(int v) const { return rawOf_[v] >= 0; }
    // A constant the run reads: its numbers stay with the model
    const float* kept(int v) {
        rawKept_[rawOf_[v]] = 1;
        return m_.values[v].fixed;
    }
    // A node's input that holds numbers: its value, or -1 with the reason
    int numbers(const OnnxNode& node, size_t i) {
        const auto it = valueOf_.find(node.inputs[i]);
        if (it != valueOf_.end()) return it->second;
        if (wholes_.count(node.inputs[i])) return fail(node, "whole numbers where it takes floats"), -1;
        return fail(node, "the input " + node.inputs[i] + " is made by no node before it"), -1;
    }
    // A node's output under its name, which must be new: a value of numbers, or whole numbers worked out here
    bool newName(const OnnxNode& node) {
        const std::string& name = node.outputs[0];
        if (valueOf_.count(name) || wholes_.count(name)) return fail(node, "two values of that name");
        return true;
    }
    bool bind(const OnnxNode& node, int v) {
        if (!newName(node)) return false;
        valueOf_[node.outputs[0]] = v;
        return true;
    }
    bool bindWhole(const OnnxNode& node, Tensor&& numbers) {
        if (!newName(node)) return false;
        wholes_[node.outputs[0]] = std::move(numbers);
        return true;
    }
    // A step that writes a new value of the given shape under the node's output name
    // (the shape by value: callers pass shapes that live in the list of values, which grows here)
    Step* addStep(const OnnxNode& node, StepKind kind, const std::vector<int>& in, std::vector<int> shape) {
        size_t count = 0;
        if (!countOf(shape, count)) return fail(node, "an output of the shape " + shapeText(shape)), nullptr;
        const int out = addValue(shape);
        if (!bind(node, out)) return nullptr;
        for (int v : in) {
            if (isConstant(v)) kept(v);
        }
        Step step;
        step.kind = kind;
        step.in = in;
        step.out = out;
        m_.steps.push_back(step);
        madeBy_[out] = static_cast<int>(m_.steps.size()) - 1;
        return &m_.steps.back();
    }
    bool oneNumber(int v, float& number) const {
        if (!isConstant(v) || m_.values[v].count != 1) return false;
        number = m_.values[v].fixed[0];
        return true;
    }
    // Whether an op on value v can ride on the step that made it: v has this one reader and is not what the graph
    // hands out
    Step* stepToFuseInto(const OnnxNode& node, size_t inputIndex, int v) {
        if (madeBy_[v] < 0 || readers_[node.inputs[inputIndex]] != 1) return nullptr;
        return &m_.steps[madeBy_[v]];
    }
    // An op with one number for every element, on its way out of the step that made v where that may be, else on a
    // copy of its own
    bool scalarPost(const OnnxNode& node, size_t inputIndex, int v, const PostOp& op) {
        if (isConstant(v)) return fail(node, "works on a constant alone");
        if (Step* step = stepToFuseInto(node, inputIndex, v)) {
            step->post.push_back(op);
            return bind(node, v);
        }
        Step* copy = addStep(node, StepKind::Copy, {v}, m_.values[v].shape);
        if (!copy) return false;
        copy->post.push_back(op);
        return true;
    }

    // The node that alone reads a node's output, which the graph does not hand out; -1 where there is none
    long long onlyReader(const OnnxNode& node) const {
        if (node.outputs.size() != 1 || node.outputs[0] == g_.output) return -1;
        const auto it = readBy_.find(node.outputs[0]);
        if (it == readBy_.end() || it->second.size() != 1) return -1;
        return static_cast<long long>(it->second[0]);
    }

    bool constants();
    void joinHardswish();
    bool walk(size_t index);
    bool conv(const OnnxNode& node);
    bool normConstants(const OnnxNode& node, int channels, std::vector<float>& scale, std::vector<float>& shift);
    bool arithmetic(const OnnxNode& node, BinaryOp op);
    bool matMul(const OnnxNode& node);
    bool unary(const OnnxNode& node, StepKind kind);
    bool pow(const OnnxNode& node);
    bool softmax(const OnnxNode& node);
    bool reduceMean(const OnnxNode& node);
    bool transpose(const OnnxNode& node);
    bool slice(const OnnxNode& node);
    bool concat(const OnnxNode& node);
    bool reshape(const OnnxNode& node);
    bool squeeze(const OnnxNode& node);
    bool shapeOf(const OnnxNode& node);
    bool cast(const OnnxNode& node);
    bool globalAveragePool(const OnnxNode& node);
    bool averagePool(const OnnxNode& node);
    bool resize(const OnnxNode& node);
    bool hardswish(const OnnxNode& node, const std::string& of);
    bool activation(const OnnxNode& node);
    void buffers();
};

bool Builder::constants() {
    for (auto& entry : g_.initializers) {
        if (!addConstant(entry.first, std::move(entry.second))) return false;
    }
    for (OnnxNode& node : g_.nodes) {
        if (node.op != "Constant") continue;
        if (!attributesAre(node, {{"value", ATTRIBUTE_TENSOR}}) || !inputs(node, 0, 0)) return false;
        if (node.attributes.size() != 1) return fail(node, "more than one value in it");
        if (!addConstant(node.outputs[0], std::move(node.attributes[0].tensor))) return false;
    }
    return true;
}

// The graphs spell hardswish as four nodes: Add(x, 3) -> Clip(0, 6) -> Mul(x, .) -> Div(., 6). Where the three
// inner values have no other reader the Div stands for the four, and x has one reader in them instead of two
void Builder::joinHardswish() {
    joined_.assign(g_.nodes.size(), 0);
    hardswishOf_.assign(g_.nodes.size(), std::string());
    auto onlyReaderOf = [&](const OnnxNode& node, const char* op) -> long long {
        const long long reader = onlyReader(node);
        return reader >= 0 && g_.nodes[reader].op == op ? reader : -1;
    };
    auto constantIs = [&](const std::string& name, float number) {
        const auto it = valueOf_.find(name);
        float value = 0.0f;
        return it != valueOf_.end() && oneNumber(it->second, value) && value == number;
    };
    auto floatIs = [](const OnnxNode& node, const char* name, float number) {
        const OnnxAttribute* a = node.attribute(name);
        return a && a->kind == ATTRIBUTE_FLOAT && a->f == number;
    };
    for (size_t i = 0; i < g_.nodes.size(); i++) {
        const OnnxNode& add = g_.nodes[i];
        if (add.op != "Add" || add.inputs.size() != 2 || !add.attributes.empty()) continue;
        const std::string& x = add.inputs[0];
        const auto known = valueOf_.find(x);   // so far the constants and the graph's input
        const bool constant = wholes_.count(x) || (known != valueOf_.end() && isConstant(known->second));
        if (!constantIs(add.inputs[1], 3.0f) || constant) continue;
        const long long c = onlyReaderOf(add, "Clip");
        if (c < 0) continue;
        const OnnxNode& clip = g_.nodes[c];
        if (clip.inputs.size() != 1 || clip.attributes.size() != 2 || !floatIs(clip, "min", 0.0f) ||
            !floatIs(clip, "max", 6.0f)) {
            continue;
        }
        const long long m = onlyReaderOf(clip, "Mul");
        if (m < 0) continue;
        const OnnxNode& mul = g_.nodes[m];
        if (mul.inputs.size() != 2 || !mul.attributes.empty() || mul.inputs[0] != x ||
            mul.inputs[1] != clip.outputs[0]) {
            continue;
        }
        const long long d = onlyReaderOf(mul, "Div");
        if (d < 0) continue;
        const OnnxNode& div = g_.nodes[d];
        if (div.inputs.size() != 2 || !div.attributes.empty() || div.inputs[0] != mul.outputs[0] ||
            !constantIs(div.inputs[1], 6.0f)) {
            continue;
        }
        joined_[i] = joined_[c] = joined_[m] = 1;
        hardswishOf_[d] = x;
    }
}

bool Builder::conv(const OnnxNode& node) {
    if (!attributesAre(node, {{"dilations", ATTRIBUTE_WHOLES}, {"group", ATTRIBUTE_WHOLE},
                              {"kernel_shape", ATTRIBUTE_WHOLES}, {"pads", ATTRIBUTE_WHOLES},
                              {"strides", ATTRIBUTE_WHOLES}}) ||
        !inputs(node, 2, 3)) {
        return false;
    }
    const int x = numbers(node, 0);
    const int w = x < 0 ? -1 : numbers(node, 1);
    const int b = w < 0 || node.inputs.size() < 3 ? -1 : numbers(node, 2);
    if (x < 0 || w < 0 || (node.inputs.size() == 3 && b < 0)) return false;
    if (isConstant(x) || !isConstant(w) || (b >= 0 && !isConstant(b))) {
        return fail(node, "takes a computed picture and constant weights");
    }
    const std::vector<int> in = m_.values[x].shape, ws = m_.values[w].shape;
    if (in.size() != 4 || in[0] != 1 || ws.size() != 4) {
        return fail(node, "a picture of the shape " + shapeText(in) + " or weights of " + shapeText(ws));
    }
    const std::vector<int> dilations = node.wholes("dilations"), pads = node.wholes("pads");
    const std::vector<int> strides = node.wholes("strides"), kernel = node.wholes("kernel_shape");
    const int cin = in[1], H = in[2], W = in[3], cout = ws[0], kh = ws[2], kw = ws[3];
    const int group = static_cast<int>(node.whole("group"));
    if (dilations.size() != 2 || pads.size() != 4 || strides.size() != 2 || dilations[0] < 1 || dilations[1] < 1 ||
        strides[0] < 1 || strides[1] < 1 || pads[0] < 0 || pads[1] < 0 || pads[2] < 0 || pads[3] < 0 ||
        kernel.size() != 2 || kernel[0] != kh || kernel[1] != kw ||
        (b >= 0 && m_.values[b].count != static_cast<size_t>(cout))) {
        return fail(node, "its window does not fit its weights");
    }
    const int spanH = H + pads[0] + pads[2] - dilations[0] * (kh - 1) - 1;
    const int spanW = W + pads[1] + pads[3] - dilations[1] * (kw - 1) - 1;
    if (spanH < 0 || spanW < 0) return fail(node, "a window larger than the picture");
    const int OH = spanH / strides[0] + 1, OW = spanW / strides[1] + 1;
    const bool depthwise = group == cin && cout == cin && ws[1] == 1 && group > 1;
    if (!depthwise && (group != 1 || ws[1] != cin)) {
        return fail(node, "group " + std::to_string(group) + " with weights of " + shapeText(ws) + " is not known");
    }
    if (depthwise && (dilations[0] != 1 || dilations[1] != 1)) return fail(node, "a dilated depthwise window");
    // A batch normalisation that alone reads the convolution goes into it (normConstants): every weight times its
    // channel's scale, rounded once, and the bias times the scale plus the shift
    std::vector<float> scale, shift;
    const long long next = onlyReader(node);
    if (next >= 0 && g_.nodes[next].op == "BatchNormalization") {
        if (!normConstants(g_.nodes[next], cout, scale, shift)) return false;
        folded_[next] = 1;
    }
    const int taps = kh * kw;
    const float* file = m_.values[w].fixed;   // [cout][cin or 1][kh][kw]
    const float* fileBias = b >= 0 ? m_.values[b].fixed : nullptr;
    const size_t perChannel = static_cast<size_t>(depthwise ? 1 : cin) * taps;
    std::vector<float> weights(file, file + perChannel * cout);
    std::vector<float> bias(cout, 0.0f);
    for (int co = 0; co < cout; co++) {
        if (fileBias) bias[co] = fileBias[co];
        if (scale.empty()) continue;
        for (size_t k = 0; k < perChannel; k++) weights[co * perChannel + k] *= scale[co];
        bias[co] = bias[co] * scale[co];
        bias[co] = bias[co] + shift[co];
    }
    const bool hasBias = fileBias || !scale.empty();
    Step* step = addStep(node, depthwise ? StepKind::Depthwise : StepKind::Conv, {x}, {1, cout, OH, OW});
    if (!step) return false;
    step->cin = cin, step->cout = cout, step->H = H, step->W = W, step->OH = OH, step->OW = OW;
    step->kh = kh, step->kw = kw, step->sh = strides[0], step->sw = strides[1];
    step->pt = pads[0], step->pl = pads[1], step->dh = dilations[0], step->dw = dilations[1];
    if (depthwise) {
        step->K = taps;
        step->byColumns = sumsByColumns(kh, kw, strides[1], pads[0], pads[1], W);
        step->weights = m_.keep(std::move(weights));
        step->start = m_.keep(std::move(bias));
        return true;
    }
    // The weights by tiles of six output channels, [tile][k][6], the rows past the last channel zero. The terms of
    // a sum in dnn's order, k = (ky * kw + kx) * cin + ci: the window's cell first, the input channel within it
    const int K = cin * taps, tiles = (cout + TILE_ROWS - 1) / TILE_ROWS;
    std::vector<float> packed(static_cast<size_t>(tiles) * K * TILE_ROWS, 0.0f);
    for (int co = 0; co < cout; co++) {
        float* tile = packed.data() + static_cast<size_t>(co / TILE_ROWS) * K * TILE_ROWS + co % TILE_ROWS;
        const float* from = weights.data() + static_cast<size_t>(co) * K;   // [cin][taps]
        for (int ci = 0; ci < cin; ci++) {
            for (int t = 0; t < taps; t++) tile[(static_cast<size_t>(t) * cin + ci) * TILE_ROWS] = from[ci * taps + t];
        }
    }
    step->K = K;
    step->weights = m_.keep(std::move(packed));
    // the bias is added to the finished sum, as dnn adds it
    if (hasBias) step->post.push_back(PostOp{POST_ADD, 0.0f, 0.0f, m_.keep(std::move(bias))});
    return true;
}

// The scale and the shift a batch normalisation gives each channel, in dnn's arithmetic:
// scale = gamma / sqrt(variance + epsilon), shift = beta - scale * mean
bool Builder::normConstants(const OnnxNode& node, int channels, std::vector<float>& scale,
                            std::vector<float>& shift) {
    // momentum is for training only
    if (!attributesAre(node, {{"epsilon", ATTRIBUTE_FLOAT}}, {{"momentum", ATTRIBUTE_FLOAT}}) ||
        !inputs(node, 5, 5)) {
        return false;
    }
    const float* numbersOf[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    for (size_t i = 1; i < 5; i++) {
        const int v = numbers(node, i);
        if (v < 0) return false;
        if (!isConstant(v) || m_.values[v].count != static_cast<size_t>(channels)) {
            return fail(node, "its numbers do not fit the convolution before it");
        }
        numbersOf[i] = m_.values[v].fixed;
    }
    const float epsilon = node.number("epsilon");
    scale.resize(channels);
    shift.resize(channels);
    for (int c = 0; c < channels; c++) {
        const float deviation = std::sqrt(numbersOf[4][c] + epsilon);
        scale[c] = numbersOf[1][c] / deviation;
        const float moved = scale[c] * numbersOf[3][c];
        shift[c] = numbersOf[2][c] - moved;
    }
    return true;
}

// Add, Sub, Mul, Div. With a constant of one number: a post op. A constant a column added to a product with a
// constant matrix: what the product's sums start from, as in dnn. Else a step of two values, the smaller spread
// over the larger as numpy does
bool Builder::arithmetic(const OnnxNode& node, BinaryOp op) {
    if (!attributesAre(node, {}) || !inputs(node, 2, 2)) return false;
    const int a = numbers(node, 0);
    const int b = a < 0 ? -1 : numbers(node, 1);
    if (a < 0 || b < 0) return false;
    if (isConstant(a) && isConstant(b)) return fail(node, "works on constants alone");
    const bool commutes = op == BIN_ADD || op == BIN_MUL;
    const bool constantFirst = isConstant(a);
    if ((isConstant(a) || isConstant(b)) && (commutes || !constantFirst)) {
        const size_t at = constantFirst ? 1 : 0;
        const int x = constantFirst ? b : a, c = constantFirst ? a : b;
        const Value& value = m_.values[x];
        const Value& constant = m_.values[c];
        const int kind = op == BIN_ADD ? POST_ADD : op == BIN_SUB ? POST_SUB : op == BIN_MUL ? POST_MUL : POST_DIV;
        float number = 0.0f;
        if (oneNumber(c, number) && constant.shape.size() <= value.shape.size()) {
            return scalarPost(node, at, x, PostOp{kind, number, 0.0f, nullptr});
        }
        Step* step = stepToFuseInto(node, at, x);
        if (step && step->kind == StepKind::MatMulConst && op == BIN_ADD && step->post.empty() && !step->start &&
            constant.shape.size() == 1 && constant.shape[0] == step->N) {
            const int blocks = (step->N + TILE_COLS - 1) / TILE_COLS;
            std::vector<float> start(static_cast<size_t>(blocks) * TILE_COLS, 0.0f);
            std::copy(constant.fixed, constant.fixed + step->N, start.begin());
            step->start = m_.keep(std::move(start));
            return bind(node, x);
        }
    }
    // the shape of the two spread over each other, dimension by dimension from the last
    const std::vector<int>& sa = m_.values[a].shape;
    const std::vector<int>& sb = m_.values[b].shape;
    std::vector<int> shape((std::max)(sa.size(), sb.size()), 1);
    for (size_t i = 0; i < shape.size(); i++) {
        const int da = i < sa.size() ? sa[sa.size() - 1 - i] : 1;
        const int db = i < sb.size() ? sb[sb.size() - 1 - i] : 1;
        if (da != db && da != 1 && db != 1) {
            return fail(node, "the shapes " + shapeText(sa) + " and " + shapeText(sb) + " do not go together");
        }
        shape[shape.size() - 1 - i] = (std::max)(da, db);
    }
    Step* step = addStep(node, StepKind::Binary, {a, b}, shape);
    if (!step) return false;
    step->op = op;
    return true;
}

bool Builder::matMul(const OnnxNode& node) {
    if (!attributesAre(node, {}) || !inputs(node, 2, 2)) return false;
    const int a = numbers(node, 0);
    const int b = a < 0 ? -1 : numbers(node, 1);
    if (a < 0 || b < 0) return false;
    const std::vector<int> sa = m_.values[a].shape, sb = m_.values[b].shape;
    if (isConstant(a) || sa.size() < 2) return fail(node, "a left side of the shape " + shapeText(sa));
    const int K = sa.back();
    std::vector<int> shape(sa.begin(), sa.end() - 1);
    if (isConstant(b)) {
        if (sb.size() != 2 || sb[0] != K) {
            return fail(node, "the shapes " + shapeText(sa) + " and " + shapeText(sb) + " do not go together");
        }
        // The matrix by blocks of sixteen columns: [block][k][16], the columns past the last zero
        const int N = sb[1], blocks = (N + TILE_COLS - 1) / TILE_COLS;
        const float* matrix = m_.values[b].fixed;
        std::vector<float> packed(static_cast<size_t>(blocks) * K * TILE_COLS, 0.0f);
        for (int k = 0; k < K; k++) {
            for (int n = 0; n < N; n++) {
                packed[(static_cast<size_t>(n / TILE_COLS) * K + k) * TILE_COLS + n % TILE_COLS] =
                    matrix[static_cast<size_t>(k) * N + n];
            }
        }
        shape.push_back(N);
        Step* step = addStep(node, StepKind::MatMulConst, {a}, shape);
        if (!step) return false;
        step->K = K, step->N = N, step->R = static_cast<int>(m_.values[a].count / K);
        step->weights = m_.keep(std::move(packed));
        return true;
    }
    if (sb.size() != sa.size() || sb[sb.size() - 2] != K ||
        !std::equal(sa.begin(), sa.end() - 2, sb.begin(), sb.end() - 2)) {
        return fail(node, "the shapes " + shapeText(sa) + " and " + shapeText(sb) + " do not go together");
    }
    shape.push_back(sb.back());
    Step* step = addStep(node, StepKind::MatMul, {a, b}, shape);
    if (!step) return false;
    step->K = K, step->N = sb.back(), step->R = sa[sa.size() - 2];
    step->stacks = static_cast<int>(m_.values[a].count / (static_cast<size_t>(step->R) * K));
    return true;
}

bool Builder::unary(const OnnxNode& node, StepKind kind) {
    if (!attributesAre(node, {}) || !inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    if (isConstant(x)) return fail(node, "works on a constant alone");
    return addStep(node, kind, {x}, m_.values[x].shape) != nullptr;
}

bool Builder::pow(const OnnxNode& node) {
    if (!attributesAre(node, {}) || !inputs(node, 2, 2)) return false;
    const int x = numbers(node, 0);
    const int e = x < 0 ? -1 : numbers(node, 1);
    if (x < 0 || e < 0) return false;
    float exponent = 0.0f;
    if (isConstant(x) || !oneNumber(e, exponent) || exponent != 2.0f) {
        return fail(node, "only a computed value to the power 2 is known");
    }
    return addStep(node, StepKind::Square, {x}, m_.values[x].shape) != nullptr;
}

bool Builder::softmax(const OnnxNode& node) {
    if (!attributesAre(node, {{"axis", ATTRIBUTE_WHOLE}}) || !inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    const int rank = static_cast<int>(m_.values[x].shape.size());
    const long long axis = node.whole("axis");
    // along the last dimension the older sets' softmax - over everything from the axis on - is the newer sets' too
    if (isConstant(x) || (axis != -1 && axis != rank - 1)) return fail(node, "only along the last dimension is known");
    return addStep(node, StepKind::SoftmaxLast, {x}, m_.values[x].shape) != nullptr;
}

bool Builder::reduceMean(const OnnxNode& node) {
    if (!attributesAre(node, {{"axes", ATTRIBUTE_WHOLES}}) || !inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    std::vector<int> shape = m_.values[x].shape;
    const std::vector<int> axes = node.wholes("axes");
    const int rank = static_cast<int>(shape.size());
    if (isConstant(x) || axes.size() != 1 || (axes[0] != -1 && axes[0] != rank - 1)) {
        return fail(node, "only the mean over the last dimension is known");
    }
    shape.back() = 1;
    return addStep(node, StepKind::ReduceMeanLast, {x}, shape) != nullptr;
}

bool Builder::transpose(const OnnxNode& node) {
    if (!attributesAre(node, {{"perm", ATTRIBUTE_WHOLES}}) || !inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    const std::vector<int> in = m_.values[x].shape, perm = node.wholes("perm");
    std::vector<int> seen(in.size(), 0), shape(in.size());
    if (isConstant(x) || in.empty() || perm.size() != in.size()) {
        return fail(node, "its perm does not fit its input");
    }
    for (size_t i = 0; i < perm.size(); i++) {
        if (perm[i] < 0 || perm[i] >= static_cast<int>(in.size()) || seen[perm[i]]++) {
            return fail(node, "its perm does not fit its input");
        }
        shape[i] = in[perm[i]];
    }
    Step* step = addStep(node, StepKind::Transpose, {x}, shape);
    if (!step) return false;
    step->perm = perm;
    return true;
}

// Slice of the operator sets before 10: axes, starts and ends as attributes. Of whole numbers: worked out. Of a
// computed value: a run of one dimension
bool Builder::slice(const OnnxNode& node) {
    if (!attributesAre(node, {{"axes", ATTRIBUTE_WHOLES}, {"starts", ATTRIBUTE_WHOLES},
                              {"ends", ATTRIBUTE_WHOLES}}) ||
        !inputs(node, 1, 1)) {
        return false;
    }
    const std::vector<int> starts = node.wholes("starts"), ends = node.wholes("ends"), axes = node.wholes("axes");
    if (starts.size() != 1 || ends.size() != 1 || axes.size() != 1) {
        return fail(node, "only a run of one dimension is known");
    }
    const auto whole = wholes_.find(node.inputs[0]);
    std::vector<int> shape;
    if (whole != wholes_.end()) {
        shape = whole->second.shape;
    } else {
        const int x = numbers(node, 0);
        if (x < 0) return false;
        if (isConstant(x)) return fail(node, "works on a constant alone");
        shape = m_.values[x].shape;
    }
    const int rank = static_cast<int>(shape.size());
    const int axis = axes[0] < 0 ? axes[0] + rank : axes[0];
    if (axis < 0 || axis >= rank) return fail(node, "its axis is outside its input");
    const int size = shape[axis];
    const int from = std::clamp(starts[0] < 0 ? starts[0] + size : starts[0], 0, size);
    const int to = std::clamp(ends[0] < 0 ? ends[0] + size : ends[0], 0, size);
    if (to <= from) return fail(node, "an empty run");
    shape[axis] = to - from;
    if (whole != wholes_.end()) {
        if (rank != 1) return fail(node, "whole numbers in more than one dimension");
        Tensor part;
        part.whole = true;
        part.shape = shape;
        part.i.assign(whole->second.i.begin() + from, whole->second.i.begin() + to);
        return bindWhole(node, std::move(part));
    }
    Step* step = addStep(node, StepKind::Slice, {valueOf_[node.inputs[0]]}, shape);
    if (!step) return false;
    step->axis = axis, step->from = from;
    return true;
}

bool Builder::concat(const OnnxNode& node) {
    if (!attributesAre(node, {{"axis", ATTRIBUTE_WHOLE}}) || !inputs(node, 1, CONCAT_INPUTS_MOST)) return false;
    int axis = static_cast<int>(node.whole("axis"));
    if (wholes_.count(node.inputs[0])) {
        Tensor all;
        all.whole = true;
        for (const std::string& name : node.inputs) {
            const auto part = wholes_.find(name);
            if (part == wholes_.end() || part->second.shape.size() != 1) {
                return fail(node, "whole numbers together with floats, or in more than one dimension");
            }
            all.i.insert(all.i.end(), part->second.i.begin(), part->second.i.end());
        }
        if (axis != 0) return fail(node, "whole numbers along an axis other than 0");
        all.shape = {static_cast<int>(all.i.size())};
        return bindWhole(node, std::move(all));
    }
    std::vector<int> in, shape;
    bool computed = false;
    for (size_t i = 0; i < node.inputs.size(); i++) {
        const int v = numbers(node, i);
        if (v < 0) return false;
        const std::vector<int>& s = m_.values[v].shape;
        if (i == 0) {
            shape = s;
            if (axis < 0) axis += static_cast<int>(s.size());
            if (axis < 0 || axis >= static_cast<int>(s.size())) return fail(node, "its axis is outside its input");
        } else {
            if (s.size() != shape.size()) return fail(node, "inputs of different ranks");
            for (size_t d = 0; d < s.size(); d++) {
                if (static_cast<int>(d) != axis && s[d] != shape[d]) return fail(node, "inputs that do not line up");
            }
            shape[axis] += s[axis];
        }
        computed = computed || !isConstant(v);
        in.push_back(v);
    }
    if (!computed) return fail(node, "works on constants alone");
    Step* step = addStep(node, StepKind::Concat, in, shape);
    if (!step) return false;
    step->axis = axis;
    return true;
}

bool Builder::reshape(const OnnxNode& node) {
    if (!attributesAre(node, {}) || !inputs(node, 2, 2)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    const auto target = wholes_.find(node.inputs[1]);
    if (isConstant(x) || target == wholes_.end() || target->second.shape.size() != 1) {
        return fail(node, "takes a computed value and a constant shape");
    }
    const std::vector<int>& in = m_.values[x].shape;
    std::vector<int> shape;
    long long known = 1;
    int open = -1;
    for (size_t i = 0; i < target->second.i.size(); i++) {
        long long d = target->second.i[i];
        if (d == 0) {
            if (i >= in.size()) return fail(node, "a 0 past the input's dimensions");
            d = in[i];
        }
        if (d == -1) {
            if (open >= 0) return fail(node, "two open dimensions");
            open = static_cast<int>(i);
            d = 1;
        } else if (d < 1 || d > MOST_NUMBERS) {
            return fail(node, "a dimension of " + std::to_string(d));
        }
        known *= d;
        if (known > MOST_NUMBERS) return fail(node, "a shape that is too large");
        shape.push_back(static_cast<int>(d));
    }
    const long long count = static_cast<long long>(m_.values[x].count);
    if (open >= 0) {
        if (count % known != 0) return fail(node, "the input does not fill its shape");
        shape[open] = static_cast<int>(count / known);
    } else if (known != count) {
        return fail(node, "the input does not fill its shape");
    }
    return addStep(node, StepKind::Copy, {x}, shape) != nullptr;
}

// Squeeze of the operator sets before 13: the dimensions to drop as an attribute
bool Builder::squeeze(const OnnxNode& node) {
    if (!attributesAre(node, {{"axes", ATTRIBUTE_WHOLES}}) || !inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    const std::vector<int>& in = m_.values[x].shape;
    const std::vector<int> axes = node.wholes("axes");
    if (isConstant(x) || axes.empty()) return fail(node, "takes a computed value and the axes to drop");
    std::vector<char> drop(in.size(), 0);
    for (int axis : axes) {
        if (axis < 0) axis += static_cast<int>(in.size());
        if (axis < 0 || axis >= static_cast<int>(in.size()) || in[axis] != 1) {
            return fail(node, "an axis that is not a dimension of 1");
        }
        drop[axis] = 1;
    }
    std::vector<int> shape;
    for (size_t i = 0; i < in.size(); i++) {
        if (!drop[i]) shape.push_back(in[i]);
    }
    return addStep(node, StepKind::Copy, {x}, shape) != nullptr;
}

bool Builder::shapeOf(const OnnxNode& node) {
    if (!attributesAre(node, {}) || !inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    Tensor shape;
    shape.whole = true;
    shape.shape = {static_cast<int>(m_.values[x].shape.size())};
    for (int d : m_.values[x].shape) shape.i.push_back(d);
    return bindWhole(node, std::move(shape));
}

// Cast is known between whole numbers only (ONNX's types 6, int32, and 7, int64): the shape arithmetic's
bool Builder::cast(const OnnxNode& node) {
    if (!attributesAre(node, {{"to", ATTRIBUTE_WHOLE}}) || !inputs(node, 1, 1)) return false;
    const auto whole = wholes_.find(node.inputs[0]);
    const long long to = node.whole("to");
    if (whole == wholes_.end()) return fail(node, "of floats is not known");
    if (to != 6 && to != 7) return fail(node, "to the data type " + std::to_string(to) + " is not known");
    Tensor same = whole->second;
    return bindWhole(node, std::move(same));
}

bool Builder::globalAveragePool(const OnnxNode& node) {
    if (!attributesAre(node, {}) || !inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    const std::vector<int> in = m_.values[x].shape;
    if (isConstant(x) || in.size() != 4 || in[0] != 1) return fail(node, "a picture of the shape " + shapeText(in));
    Step* step = addStep(node, StepKind::GlobalAveragePool, {x}, {1, in[1], 1, 1});
    if (!step) return false;
    step->cin = step->cout = in[1], step->H = in[2], step->W = in[3], step->OH = step->OW = 1;
    return true;
}

bool Builder::averagePool(const OnnxNode& node) {
    // without padding count_include_pad says nothing
    if (!attributesAre(node, {{"kernel_shape", ATTRIBUTE_WHOLES}, {"pads", ATTRIBUTE_WHOLES},
                              {"strides", ATTRIBUTE_WHOLES}},
                       {{"count_include_pad", ATTRIBUTE_WHOLE}}) ||
        !inputs(node, 1, 1)) {
        return false;
    }
    const int x = numbers(node, 0);
    if (x < 0) return false;
    const std::vector<int> in = m_.values[x].shape, kernel = node.wholes("kernel_shape");
    const std::vector<int> strides = node.wholes("strides");
    if (isConstant(x) || in.size() != 4 || in[0] != 1) return fail(node, "a picture of the shape " + shapeText(in));
    for (int pad : node.wholes("pads")) {
        if (pad != 0) return fail(node, "padding is not known");
    }
    if (kernel.size() != 2 || strides.size() != 2 || kernel[0] < 1 || kernel[1] < 1 || strides[0] < 1 ||
        strides[1] < 1 || kernel[0] > in[2] || kernel[1] > in[3]) {
        return fail(node, "its window does not fit the picture");
    }
    const int OH = (in[2] - kernel[0]) / strides[0] + 1, OW = (in[3] - kernel[1]) / strides[1] + 1;
    Step* step = addStep(node, StepKind::AveragePool, {x}, {1, in[1], OH, OW});
    if (!step) return false;
    step->cin = step->cout = in[1], step->H = in[2], step->W = in[3], step->OH = OH, step->OW = OW;
    step->kh = kernel[0], step->kw = kernel[1], step->sh = strides[0], step->sw = strides[1];
    return true;
}

// Resize as the panel finder has it: nearest, each cell repeated a whole number of times (asymmetric, floor)
bool Builder::resize(const OnnxNode& node) {
    // cubic_coeff_a is for another mode
    if (!attributesAre(node, {{"coordinate_transformation_mode", ATTRIBUTE_TEXT}, {"mode", ATTRIBUTE_TEXT},
                              {"nearest_mode", ATTRIBUTE_TEXT}},
                       {{"cubic_coeff_a", ATTRIBUTE_FLOAT}}) ||
        !inputs(node, 3, 3)) {
        return false;
    }
    if (node.attribute("mode")->s != "nearest" ||
        node.attribute("coordinate_transformation_mode")->s != "asymmetric" ||
        node.attribute("nearest_mode")->s != "floor") {
        return fail(node, "only the nearest cell by floor at asymmetric coordinates is known");
    }
    const int x = numbers(node, 0);
    if (x < 0) return false;
    if (!node.inputs[1].empty()) return fail(node, "a region of interest is not known");
    const int s = numbers(node, 2);
    if (s < 0) return false;
    const std::vector<int> in = m_.values[x].shape;
    if (isConstant(x) || in.size() != 4 || in[0] != 1 || !isConstant(s) || m_.values[s].count != 4) {
        return fail(node, "takes a computed picture and four constant scales");
    }
    const float* scales = m_.values[s].fixed;
    const int fh = static_cast<int>(scales[2]), fw = static_cast<int>(scales[3]);
    if (scales[0] != 1.0f || scales[1] != 1.0f || fh < 1 || fw < 1 || scales[2] != static_cast<float>(fh) ||
        scales[3] != static_cast<float>(fw)) {
        return fail(node, "only whole scales down and across are known");
    }
    Step* step = addStep(node, StepKind::ResizeNearest, {x}, {1, in[1], in[2] * fh, in[3] * fw});
    if (!step) return false;
    step->cin = step->cout = in[1], step->H = in[2], step->W = in[3], step->OH = in[2] * fh, step->OW = in[3] * fw;
    step->sh = fh, step->sw = fw;
    return true;
}

// The Div that stands for the four nodes of a hardswish (joinHardswish), x the value named `of`: the op rides on
// the step that made x where the four nodes were x's only readers, else on a copy of x
bool Builder::hardswish(const OnnxNode& node, const std::string& of) {
    const auto x = valueOf_.find(of);
    if (x == valueOf_.end() || node.outputs.size() != 1) return fail(node, "a hardswish of no value");
    if (isConstant(x->second)) return fail(node, "works on a constant alone");
    const PostOp post{POST_HARDSWISH, 0.0f, 0.0f, nullptr};
    if (madeBy_[x->second] >= 0 && readers_[x->first] == 1) {
        m_.steps[madeBy_[x->second]].post.push_back(post);
        return bind(node, x->second);
    }
    Step* copy = addStep(node, StepKind::Copy, {x->second}, m_.values[x->second].shape);
    if (!copy) return false;
    copy->post.push_back(post);
    return true;
}

// Relu, Clip, HardSigmoid: a post op, its numbers the node's attributes
bool Builder::activation(const OnnxNode& node) {
    if (!inputs(node, 1, 1)) return false;
    const int x = numbers(node, 0);
    if (x < 0) return false;
    PostOp post{POST_RELU, 0.0f, 0.0f, nullptr};
    if (node.op == "Relu") {
        if (!attributesAre(node, {})) return false;
    } else if (node.op == "Clip") {
        // the operator sets before 11 give the bounds as attributes
        if (!attributesAre(node, {{"min", ATTRIBUTE_FLOAT}, {"max", ATTRIBUTE_FLOAT}})) return false;
        post.kind = POST_CLIP;
        post.a = node.number("min");
        post.b = node.number("max");
    } else {
        if (!attributesAre(node, {{"alpha", ATTRIBUTE_FLOAT}, {"beta", ATTRIBUTE_FLOAT}})) return false;
        post.kind = POST_HARDSIGMOID;
        post.a = node.number("alpha");
        post.b = node.number("beta");
    }
    return scalarPost(node, 0, x, post);
}

bool Builder::walk(size_t index) {
    const OnnxNode& node = g_.nodes[index];
    const std::string& op = node.op;
    if (!hardswishOf_[index].empty()) return hardswish(node, hardswishOf_[index]);
    if (op == "Conv") return conv(node);
    if (op == "BatchNormalization") {
        if (!folded_[index]) return fail(node, "is known only as the one reader of a convolution");
        return bind(node, valueOf_[node.inputs[0]]);
    }
    if (op == "Add") return arithmetic(node, BIN_ADD);
    if (op == "Sub") return arithmetic(node, BIN_SUB);
    if (op == "Mul") return arithmetic(node, BIN_MUL);
    if (op == "Div") return arithmetic(node, BIN_DIV);
    if (op == "MatMul") return matMul(node);
    if (op == "Sigmoid") return unary(node, StepKind::Sigmoid);
    if (op == "Sqrt") return unary(node, StepKind::Sqrt);
    if (op == "Pow") return pow(node);
    if (op == "Softmax") return softmax(node);
    if (op == "ReduceMean") return reduceMean(node);
    if (op == "Transpose") return transpose(node);
    if (op == "Slice") return slice(node);
    if (op == "Concat") return concat(node);
    if (op == "Reshape") return reshape(node);
    if (op == "Squeeze") return squeeze(node);
    if (op == "Shape") return shapeOf(node);
    if (op == "Cast") return cast(node);
    if (op == "GlobalAveragePool") return globalAveragePool(node);
    if (op == "AveragePool") return averagePool(node);
    if (op == "Resize") return resize(node);
    if (op == "Relu" || op == "Clip" || op == "HardSigmoid") return activation(node);
    error_ = "the operator " + op + " is not known";
    return false;
}

// The working buffers, by which values are alive together: a step's output takes the smallest free buffer that
// holds it, else the largest free one, grown, else a new one - and only then the buffers of the inputs this step
// read last are freed, so an output never shares one with its own inputs
void Builder::buffers() {
    std::vector<int> last(m_.values.size(), -1);
    for (size_t s = 0; s < m_.steps.size(); s++) {
        for (int v : m_.steps[s].in) last[v] = static_cast<int>(s);
    }
    last[m_.output] = INT_MAX;
    std::vector<char> busy;
    for (size_t s = 0; s < m_.steps.size(); s++) {
        Value& out = m_.values[m_.steps[s].out];
        int best = -1;
        for (size_t k = 0; k < m_.slots.size(); k++) {
            if (busy[k]) continue;
            const bool holds = m_.slots[k] >= out.count;
            const bool bestHolds = best >= 0 && m_.slots[best] >= out.count;
            if (best < 0 || (holds && (!bestHolds || m_.slots[k] < m_.slots[best])) ||
                (!holds && !bestHolds && m_.slots[k] > m_.slots[best])) {
                best = static_cast<int>(k);
            }
        }
        if (best < 0) {
            m_.slots.push_back(0);
            busy.push_back(0);
            best = static_cast<int>(m_.slots.size()) - 1;
        }
        m_.slots[best] = (std::max)(m_.slots[best], out.count);
        busy[best] = 1;
        out.slot = best;
        for (int v : m_.steps[s].in) {
            if (m_.values[v].slot >= 0 && last[v] == static_cast<int>(s)) busy[m_.values[v].slot] = 0;
        }
        if (last[m_.steps[s].out] < 0) busy[best] = 0;   // nobody reads it
    }
}

bool Builder::build() {
    if (g_.opset < OPSET_FIRST || g_.opset > OPSET_LAST) {
        error_ = "the operator set " + std::to_string(g_.opset) + " is not known (" + std::to_string(OPSET_FIRST) +
                 " to " + std::to_string(OPSET_LAST) + " are)";
        return false;
    }
    std::vector<int> shape;
    for (std::int64_t d : g_.inputDims) shape.push_back(d > 0 && d <= MOST_NUMBERS ? static_cast<int>(d) : 0);
    size_t count = 0;
    if (shape.empty() || !countOf(shape, count)) {
        error_ = "the input " + g_.input + " has no fixed shape";
        return false;
    }
    m_.input = addValue(shape);
    m_.values[m_.input].input = true;
    valueOf_[g_.input] = m_.input;
    folded_.assign(g_.nodes.size(), 0);
    for (size_t i = 0; i < g_.nodes.size(); i++) {
        for (const std::string& name : g_.nodes[i].inputs) readBy_[name].push_back(i);
    }
    if (!constants()) return false;
    joinHardswish();
    for (size_t i = 0; i < g_.nodes.size(); i++) {
        if (joined_[i]) continue;
        if (!hardswishOf_[i].empty()) {
            readers_[hardswishOf_[i]]++;
            continue;
        }
        for (const std::string& name : g_.nodes[i].inputs) readers_[name]++;
    }
    readers_[g_.output]++;
    for (size_t i = 0; i < g_.nodes.size(); i++) {
        if (joined_[i] || g_.nodes[i].op == "Constant") continue;
        if (!walk(i)) return false;
    }
    const auto out = valueOf_.find(g_.output);
    if (out == valueOf_.end() || madeBy_[out->second] < 0) {
        error_ = "the output " + g_.output + " is made by no node";
        return false;
    }
    m_.output = out->second;
    for (size_t k = 0; k < raw_.size(); k++) {
        if (rawKept_[k]) m_.fixed.push_back(std::move(raw_[k]));   // the numbers stay where they are
    }
    for (size_t v = 0; v < m_.values.size(); v++) {
        if (rawOf_[v] >= 0 && !rawKept_[rawOf_[v]]) m_.values[v].fixed = nullptr;   // went into a step, or unused
    }
    buffers();
    return true;
}

}  // namespace

std::shared_ptr<const Model> loadOnnx(const void* bytes, size_t size, std::string& error) {
    error.clear();
    OnnxGraph graph;
    if (!bytes || !readOnnx(bytes, size, graph, error)) {
        if (error.empty()) error = "no ONNX model in these bytes";
        return nullptr;
    }
    auto model = std::make_shared<Model>();
    Builder builder(graph, *model, error);
    FloatMode mode;   // what is worked out here - a batch normalisation into its convolution - as a pass would
    if (!builder.build()) return nullptr;
    return model;
}

const std::vector<int>& inputShape(const Model& model) { return model.values[model.input].shape; }
const std::vector<int>& outputShape(const Model& model) { return model.values[model.output].shape; }
size_t stepCount(const Model& model) { return model.steps.size(); }

}  // namespace net
}  // namespace SCMiner
