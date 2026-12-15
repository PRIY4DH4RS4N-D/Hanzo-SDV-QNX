#define _POSIX_C_SOURCE 200809L
#include "video_io.hpp"

#include <sstream>
#include <stdexcept>

namespace vd {

std::string shell_quote(const std::string& arg) {
    std::string out = "'";
    for (char ch : arg) {
        out += (ch == '\'') ? "'\\''" : std::string(1, ch);
    }
    out += "'";
    return out;
}

PipeStream::PipeStream(const std::string& cmd, const char* mode)
    : handle_(popen(cmd.c_str(), mode)) {
    if (!handle_) {
        throw std::runtime_error("Failed to start pipe: " + cmd);
    }
}

PipeStream::~PipeStream() {
    if (handle_) {
        pclose(handle_);
        handle_ = nullptr;
    }
}

int PipeStream::finish() {
    if (!handle_) return 0;
    FILE* p = handle_;
    handle_ = nullptr;
    return pclose(p);
}

VideoReader::VideoReader(const std::string& path, int max_seconds, int target_fps, bool raw_rgb)
    : raw_rgb_(raw_rgb),
      max_frames_(std::max(1, max_seconds * target_fps)) {
    if (raw_rgb_) {
        raw_file_ = std::fopen(path.c_str(), "rb");
        if (!raw_file_) {
            throw std::runtime_error("Cannot open raw RGB24 input: " + path);
        }
    } else {
        std::ostringstream cmd;
        cmd << "ffmpeg -nostdin -loglevel error -i " << shell_quote(path)
            << " -t " << max_seconds
            << " -an -vf 'fps=" << target_fps
            << ",scale=" << kFrameWidth << ":" << kFrameHeight
            << ":force_original_aspect_ratio=decrease,pad=" << kFrameWidth << ":" << kFrameHeight
            << ":(ow-iw)/2:(oh-ih)/2' -c:v rawvideo -pix_fmt rgb24 -f rawvideo -";
        pipe_ = new PipeStream(cmd.str(), "r");
    }
}

VideoReader::~VideoReader() {
    if (raw_file_) std::fclose(raw_file_);
    delete pipe_;
}

bool VideoReader::read_frame(Frame& frame) {
    if (read_count_ >= max_frames_) return false;
    FILE* f = raw_rgb_ ? raw_file_ : pipe_->get();
    if (!f) return false;
    const size_t n = std::fread(frame.data(), 1, frame.size(), f);
    if (n != frame.size()) return false;
    ++read_count_;
    return true;
}

int VideoReader::close() {
    if (raw_rgb_) {
        if (raw_file_) {
            std::fclose(raw_file_);
            raw_file_ = nullptr;
        }
        return 0;
    }
    if (pipe_) {
        int rc = pipe_->finish();
        delete pipe_;
        pipe_ = nullptr;
        return rc;
    }
    return 0;
}

VideoWriter::VideoWriter(const std::string& mp4_path, int target_fps, bool enabled)
    : enabled_(enabled) {
    if (enabled_) {
        std::ostringstream cmd;
        cmd << "ffmpeg -nostdin -loglevel error -y -f rawvideo -pix_fmt rgb24 -s "
            << kFrameWidth << "x" << kFrameHeight << " -r " << target_fps
            << " -i - -c:v mpeg4 -q:v 4 -pix_fmt yuv420p " << shell_quote(mp4_path);
        pipe_ = new PipeStream(cmd.str(), "w");
    }
}

VideoWriter::~VideoWriter() {
    delete pipe_;
}

void VideoWriter::write_frame(const Frame& frame) {
    if (!enabled_ || !pipe_) return;
    if (std::fwrite(frame.data(), 1, frame.size(), pipe_->get()) != frame.size()) {
        throw std::runtime_error("Video encoder pipe closed unexpectedly");
    }
}

int VideoWriter::close() {
    if (!enabled_ || !pipe_) return 0;
    int rc = pipe_->finish();
    delete pipe_;
    pipe_ = nullptr;
    return rc;
}

} // namespace vd
