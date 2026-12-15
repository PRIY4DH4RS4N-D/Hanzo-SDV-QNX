#ifndef VISIONDRIVE_VIDEO_IO_HPP
#define VISIONDRIVE_VIDEO_IO_HPP

#include "types.hpp"
#include <cstdio>
#include <string>

namespace vd {

class PipeStream {
public:
    PipeStream(const std::string& cmd, const char* mode);
    ~PipeStream();

    PipeStream(const PipeStream&) = delete;
    PipeStream& operator=(const PipeStream&) = delete;

    FILE* get() const { return handle_; }
    int finish();

private:
    FILE* handle_ = nullptr;
};

class VideoReader {
public:
    VideoReader(const std::string& path, int max_seconds, int target_fps, bool raw_rgb);
    ~VideoReader();

    bool read_frame(Frame& frame);
    int close();

private:
    bool raw_rgb_ = false;
    FILE* raw_file_ = nullptr;
    PipeStream* pipe_ = nullptr;
    int max_frames_ = 0;
    int read_count_ = 0;
};

class VideoWriter {
public:
    VideoWriter(const std::string& mp4_path, int target_fps, bool enabled);
    ~VideoWriter();

    void write_frame(const Frame& frame);
    int close();

private:
    bool enabled_ = false;
    PipeStream* pipe_ = nullptr;
};

std::string shell_quote(const std::string& arg);

} // namespace vd

#endif
