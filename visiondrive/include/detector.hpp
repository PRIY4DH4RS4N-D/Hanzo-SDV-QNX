#ifndef VISIONDRIVE_DETECTOR_HPP
#define VISIONDRIVE_DETECTOR_HPP

#include "types.hpp"
#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace vd {

struct TfLiteModel;
struct TfLiteInterpreter;
struct TfLiteInterpreterOptions;
struct TfLiteTensor;

class Detector {
public:
    Detector(const std::string& library_path, const std::string& model_path, int num_threads = 3);
    ~Detector();

    Detector(const Detector&) = delete;
    Detector& operator=(const Detector&) = delete;

    // Returns COCO detections (filtered to road-relevant classes with score >= min_score)
    std::vector<Detection> run(const Frame& frame, float min_score = 0.25f);

    // Lightweight CV traffic-sign candidate detector (red regulatory & yellow warning signs)
    // combined with COCO stop_sign / traffic_light detections.
    std::vector<SignCandidate> detect_signs(const Frame& frame,
                                            const std::vector<Detection>& coco_dets) const;

private:
    void* library_ = nullptr;
    TfLiteModel* model_ = nullptr;
    TfLiteInterpreterOptions* options_ = nullptr;
    TfLiteInterpreter* interpreter_ = nullptr;

    void (*delete_interpreter_)(TfLiteInterpreter*) = nullptr;
    void (*delete_options_)(TfLiteInterpreterOptions*) = nullptr;
    void (*delete_model_)(TfLiteModel*) = nullptr;
    TfLiteTensor* (*get_input_)(const TfLiteInterpreter*, int) = nullptr;
    const TfLiteTensor* (*get_output_)(const TfLiteInterpreter*, int) = nullptr;
    int (*invoke_)(TfLiteInterpreter*) = nullptr;
    int (*copy_in_)(TfLiteTensor*, const void*, size_t) = nullptr;
    int (*copy_out_)(const TfLiteTensor*, void*, size_t) = nullptr;
    size_t (*tensor_bytes_)(const TfLiteTensor*) = nullptr;
    int (*tensor_type_)(const TfLiteTensor*) = nullptr;

    std::array<int, 4> out_indices_{{-1, -1, -1, -1}};
    std::array<unsigned char, kModelSide * kModelSide * 3> rgb_buf_{};

    void stop() noexcept;
    template <class T>
    T load_symbol(const char* name);
};

} // namespace vd

#endif
