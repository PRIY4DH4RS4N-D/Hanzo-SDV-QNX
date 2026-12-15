#include "detector.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <dlfcn.h>
#include <stdexcept>

namespace vd {

template <class T>
T Detector::load_symbol(const char* name) {
    auto sym = reinterpret_cast<T>(dlsym(library_, name));
    if (!sym) {
        throw std::runtime_error(std::string("Missing TFLite C API symbol: ") + name);
    }
    return sym;
}

Detector::Detector(const std::string& library_path, const std::string& model_path, int num_threads) {
    library_ = dlopen(library_path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!library_) {
        const char* err = dlerror();
        throw std::runtime_error(err ? err : "Failed to dlopen TFLite C library");
    }

    try {
        delete_interpreter_ = load_symbol<decltype(delete_interpreter_)>("TfLiteInterpreterDelete");
        delete_options_     = load_symbol<decltype(delete_options_)>("TfLiteInterpreterOptionsDelete");
        delete_model_       = load_symbol<decltype(delete_model_)>("TfLiteModelDelete");

        auto create_model   = load_symbol<TfLiteModel* (*)(const char*)>("TfLiteModelCreateFromFile");
        auto create_options = load_symbol<TfLiteInterpreterOptions* (*)()>("TfLiteInterpreterOptionsCreate");
        auto set_threads    = load_symbol<void (*)(TfLiteInterpreterOptions*, int)>("TfLiteInterpreterOptionsSetNumThreads");
        auto create_interp  = load_symbol<TfLiteInterpreter* (*)(const TfLiteModel*, const TfLiteInterpreterOptions*)>("TfLiteInterpreterCreate");
        auto alloc_tensors  = load_symbol<int (*)(TfLiteInterpreter*)>("TfLiteInterpreterAllocateTensors");

        model_ = create_model(model_path.c_str());
        options_ = create_options();
        if (!model_ || !options_) {
            throw std::runtime_error("Cannot load TFLite model: " + model_path);
        }

        set_threads(options_, std::max(1, std::min(4, num_threads)));
        interpreter_ = create_interp(model_, options_);
        if (!interpreter_ || alloc_tensors(interpreter_) != 0) {
            throw std::runtime_error("Cannot create/allocate TFLite interpreter");
        }

        get_input_    = load_symbol<decltype(get_input_)>("TfLiteInterpreterGetInputTensor");
        get_output_   = load_symbol<decltype(get_output_)>("TfLiteInterpreterGetOutputTensor");
        invoke_       = load_symbol<decltype(invoke_)>("TfLiteInterpreterInvoke");
        copy_in_      = load_symbol<decltype(copy_in_)>("TfLiteTensorCopyFromBuffer");
        copy_out_     = load_symbol<decltype(copy_out_)>("TfLiteTensorCopyToBuffer");
        tensor_bytes_ = load_symbol<decltype(tensor_bytes_)>("TfLiteTensorByteSize");
        tensor_type_  = load_symbol<decltype(tensor_type_)>("TfLiteTensorType");

        auto tensor_name = load_symbol<const char* (*)(const TfLiteTensor*)>("TfLiteTensorName");
        auto out_count   = load_symbol<int (*)(const TfLiteInterpreter*)>("TfLiteInterpreterGetOutputTensorCount");

        const int count = out_count(interpreter_);
        for (int i = 0; i < count; ++i) {
            const TfLiteTensor* tensor = get_output_(interpreter_, i);
            std::string name = tensor_name(tensor);
            for (int j = 0; j < 4; ++j) {
                std::string expected = "TFLite_Detection_PostProcess";
                if (j > 0) expected += ":" + std::to_string(j);
                if (name == expected && tensor_type_(tensor) == 1 /* kTfLiteFloat32 */) {
                    out_indices_[j] = i;
                }
            }
        }

        const TfLiteTensor* in0 = get_input_(interpreter_, 0);
        if (!in0 || tensor_type_(in0) != 3 /* kTfLiteUInt8 */ ||
            tensor_bytes_(in0) != rgb_buf_.size() ||
            std::find(out_indices_.begin(), out_indices_.end(), -1) != out_indices_.end()) {
            throw std::runtime_error("Unexpected model signature. Expected UINT8 300x300x3 COCO SSD.");
        }
    } catch (...) {
        stop();
        throw;
    }
}

Detector::~Detector() {
    stop();
}

void Detector::stop() noexcept {
    if (interpreter_ && delete_interpreter_) delete_interpreter_(interpreter_);
    if (options_ && delete_options_) delete_options_(options_);
    if (model_ && delete_model_) delete_model_(model_);
    if (library_) dlclose(library_);
    interpreter_ = nullptr;
    options_ = nullptr;
    model_ = nullptr;
    library_ = nullptr;
}

std::vector<Detection> Detector::run(const Frame& frame, float min_score) {
    // Fast nearest-neighbor resize from 320x180 -> 300x300
    for (int y = 0; y < kModelSide; ++y) {
        const int sy = (y * kFrameHeight) / kModelSide;
        const unsigned char* src_row = &frame[sy * kFrameWidth * 3];
        unsigned char* dst_row = &rgb_buf_[y * kModelSide * 3];
        for (int x = 0; x < kModelSide; ++x) {
            const int sx = (x * kFrameWidth) / kModelSide;
            std::memcpy(&dst_row[x * 3], &src_row[sx * 3], 3);
        }
    }

    if (copy_in_(get_input_(interpreter_, 0), rgb_buf_.data(), rgb_buf_.size()) != 0 ||
        invoke_(interpreter_) != 0) {
        throw std::runtime_error("TFLite SSD inference failed");
    }

    std::array<std::vector<float>, 4> tensors;
    for (int i = 0; i < 4; ++i) {
        const TfLiteTensor* t = get_output_(interpreter_, out_indices_[i]);
        const size_t bytes = tensor_bytes_(t);
        tensors[i].resize(bytes / sizeof(float));
        if (copy_out_(t, tensors[i].data(), bytes) != 0) {
            throw std::runtime_error("TFLite SSD output copy failed");
        }
    }

    std::vector<Detection> result;
    const size_t max_count = std::min({tensors[0].size() / 4, tensors[1].size(), tensors[2].size()});
    const size_t num_det = tensors[3].empty() ? 0 : static_cast<size_t>(std::max(0.0f, tensors[3][0]));

    for (size_t i = 0; i < max_count && i < num_det; ++i) {
        const float* box = &tensors[0][i * 4];
        const float cls_f = tensors[1][i];
        const float score = tensors[2][i];
        if (!std::isfinite(cls_f) || cls_f < 0.0f || cls_f > 90.0f ||
            !std::isfinite(score) || score < min_score ||
            !std::isfinite(box[0]) || !std::isfinite(box[1]) ||
            !std::isfinite(box[2]) || !std::isfinite(box[3])) {
            continue;
        }
        const int cls = static_cast<int>(cls_f);
        // Road-relevant COCO classes:
        // 0:person, 1:bicycle, 2:car, 3:motorcycle, 5:bus, 7:truck, 9:traffic_light, 12:stop_sign
        if (cls != 0 && cls != 1 && cls != 2 && cls != 3 &&
            cls != 5 && cls != 7 && cls != 9 && cls != 12) {
            continue;
        }
        Detection d;
        d.l = std::clamp(box[1], 0.0f, 1.0f);
        d.t = std::clamp(box[0], 0.0f, 1.0f);
        d.r = std::clamp(box[3], 0.0f, 1.0f);
        d.b = std::clamp(box[2], 0.0f, 1.0f);
        if (d.r <= d.l || d.b <= d.t) continue;
        d.score = score;
        d.cls = cls;
        result.push_back(d);
    }
    // Suppress conflicting vehicle labels on the same box before assigning IDs.
    std::stable_sort(result.begin(), result.end(), [](const Detection& a, const Detection& b) {
        return a.score > b.score;
    });
    std::vector<Detection> distinct;
    for (const auto& d : result) {
        const auto overlaps = [&d](const Detection& other) {
            auto vehicle = [](int cls) { return cls == 2 || cls == 5 || cls == 7; };
            if (d.cls != other.cls && !(vehicle(d.cls) && vehicle(other.cls))) return false;
            const float width = std::min(d.r,other.r) - std::max(d.l,other.l);
            const float height = std::min(d.b,other.b) - std::max(d.t,other.t);
            if (width <= 0 || height <= 0) return false;
            const float intersection = width * height;
            const float area = (d.r-d.l)*(d.b-d.t) + (other.r-other.l)*(other.b-other.t);
            return intersection > .75f * (area-intersection);
        };
        if (std::none_of(distinct.begin(), distinct.end(), overlaps)) distinct.push_back(d);
    }
    return distinct;
}

std::vector<SignCandidate> Detector::detect_signs(const Frame& frame,
                                                  const std::vector<Detection>& coco_dets) const {
    std::vector<SignCandidate> signs;

    // 1. Include pretrained COCO traffic_light (9) & stop_sign (12)
    for (const auto& d : coco_dets) {
        if (d.cls == 9 && d.score >= 0.35f) {
            signs.push_back({d.l, d.t, d.r, d.b, d.score, "TRAFFIC_LIGHT"});
        } else if (d.cls == 12 && d.score >= 0.35f) {
            signs.push_back({d.l, d.t, d.r, d.b, d.score, "STOP_SIGN"});
        }
    }

    // 2. Lightweight color/shape candidate scan for regulatory (red) & warning (amber/yellow) signs
    //    in upper 62% of frame on 8x8 block grid (fast on ARM64).
    constexpr int kCell = 8;
    constexpr int kCols = kFrameWidth / kCell;      // 40
    constexpr int kRows = (kFrameHeight * 62 / 100) / kCell; // 13
    std::array<uint8_t, kCols * kRows> grid{}; // 1=red, 2=yellow

    for (int gy = 0; gy < kRows; ++gy) {
        for (int gx = 0; gx < kCols; ++gx) {
            int red_px = 0;
            int yel_px = 0;
            for (int dy = 0; dy < kCell; dy += 2) {
                const int y = gy * kCell + dy;
                for (int dx = 0; dx < kCell; dx += 2) {
                    const int x = gx * kCell + dx;
                    const unsigned char* p = &frame[(y * kFrameWidth + x) * 3];
                    const int r = p[0], g = p[1], b = p[2];
                    if (r > 145 && r > g * 1.65f && r > b * 1.75f) ++red_px;
                    else if (r > 155 && g > 135 && b < 95 && std::abs(r - g) < 55) ++yel_px;
                }
            }
            if (red_px >= 6) grid[gy * kCols + gx] = 1;
            else if (yel_px >= 6) grid[gy * kCols + gx] = 2;
        }
    }

    std::array<bool, kCols * kRows> visited{};
    for (int gy = 0; gy < kRows; ++gy) {
        for (int gx = 0; gx < kCols; ++gx) {
            const uint8_t kind = grid[gy * kCols + gx];
            if (!kind || visited[gy * kCols + gx]) continue;

            // Simple 4-connected flood fill
            std::vector<int> stack{gy * kCols + gx};
            visited[gy * kCols + gx] = true;
            int min_x = gx, max_x = gx, min_y = gy, max_y = gy, count = 0;
            while (!stack.empty()) {
                int idx = stack.back();
                stack.pop_back();
                int cy = idx / kCols, cx = idx % kCols;
                min_x = std::min(min_x, cx); max_x = std::max(max_x, cx);
                min_y = std::min(min_y, cy); max_y = std::max(max_y, cy);
                ++count;
                const int dirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                for (const auto& dir : dirs) {
                    int nx = cx + dir[0], ny = cy + dir[1];
                    if (nx >= 0 && nx < kCols && ny >= 0 && ny < kRows) {
                        int nidx = ny * kCols + nx;
                        if (!visited[nidx] && grid[nidx] == kind) {
                            visited[nidx] = true;
                            stack.push_back(nidx);
                        }
                    }
                }
            }
            const int bw = max_x - min_x + 1;
            const int bh = max_y - min_y + 1;
            const float aspect = static_cast<float>(bw) / std::max(1, bh);
            if (count >= 2 && count <= 18 && aspect >= 0.55f && aspect <= 1.65f) {
                float l = static_cast<float>(min_x * kCell) / kFrameWidth;
                float t = static_cast<float>(min_y * kCell) / kFrameHeight;
                float r = static_cast<float>((max_x + 1) * kCell) / kFrameWidth;
                float b = static_cast<float>((max_y + 1) * kCell) / kFrameHeight;
                // Skip if already covered by a COCO sign
                bool dup = false;
                for (const auto& s : signs) {
                    float ix = std::max(0.0f, std::min(r, s.r) - std::max(l, s.l));
                    float iy = std::max(0.0f, std::min(b, s.b) - std::max(t, s.t));
                    if (ix * iy > 0.0f) { dup = true; break; }
                }
                if (!dup) {
                    signs.push_back({l, t, r, b, 0.62f, kind == 1 ? "REG_SIGN" : "WARN_SIGN"});
                }
            }
        }
    }
    return signs;
}

} // namespace vd
