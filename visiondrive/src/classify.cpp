#include <algorithm>
#include <chrono>
#include <cstdint>
#include <dlfcn.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

template<class T> T symbol(void* library, const char* name) {
    void* pointer = dlsym(library, name);
    if (!pointer) throw std::runtime_error(name);
    return reinterpret_cast<T>(pointer);
}

// Benchmark the published UINT8 ImageNet classifier on one RGB24 road frame.
int main(int argc, char** argv) {
    if (argc != 4) {
        std::cerr << "Usage: classify <tflite-library> <model> <320x180.rgb>\n";
        return 2;
    }
    void* library = dlopen(argv[1], RTLD_NOW);
    if (!library) { std::cerr << dlerror() << '\n'; return 1; }
    try {
        auto load = symbol<void*(*)(const char*)>(library, "TfLiteModelCreateFromFile");
        auto options_create = symbol<void*(*)()>(library, "TfLiteInterpreterOptionsCreate");
        auto threads = symbol<void(*)(void*, int)>(library, "TfLiteInterpreterOptionsSetNumThreads");
        auto create = symbol<void*(*)(const void*,const void*)>(library, "TfLiteInterpreterCreate");
        auto allocate = symbol<int(*)(void*)>(library, "TfLiteInterpreterAllocateTensors");
        auto input = symbol<void*(*)(const void*,int)>(library, "TfLiteInterpreterGetInputTensor");
        auto output = symbol<const void*(*)(const void*,int)>(library, "TfLiteInterpreterGetOutputTensor");
        auto bytes = symbol<size_t(*)(const void*)>(library, "TfLiteTensorByteSize");
        auto type = symbol<int(*)(const void*)>(library, "TfLiteTensorType");
        auto copy_in = symbol<int(*)(void*,const void*,size_t)>(library, "TfLiteTensorCopyFromBuffer");
        auto copy_out = symbol<int(*)(const void*,void*,size_t)>(library, "TfLiteTensorCopyToBuffer");
        auto invoke = symbol<int(*)(void*)>(library, "TfLiteInterpreterInvoke");
        void* model = load(argv[2]);
        void* options = options_create();
        if (!model || !options) throw std::runtime_error("Model/options unavailable");
        threads(options, 2);
        void* interpreter = create(model, options);
        if (!interpreter || allocate(interpreter)) throw std::runtime_error("Allocation failed");
        void* in = input(interpreter, 0);
        const void* out = output(interpreter, 0);
        if (type(in)!=3 || type(out)!=3 || bytes(in)!=224*224*3)
            throw std::runtime_error("Expected UINT8 224x224 ImageNet model");
        std::vector<uint8_t> frame(320*180*3), resized(224*224*3), scores(bytes(out));
        std::ifstream file(argv[3], std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(frame.data()), frame.size()))
            throw std::runtime_error("Incomplete RGB input");
        for(int y=0;y<224;++y)
            for(int x=0;x<224;++x)
                for(int channel=0;channel<3;++channel)
                    resized[(y*224+x)*3+channel]=frame[((y*180/224)*320+x*320/224)*3+channel];
        if(copy_in(in,resized.data(),resized.size())) throw std::runtime_error("Input copy failed");
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<10;++i)
            if(invoke(interpreter)) throw std::runtime_error("Inference failed");
        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count()/10;
        if(copy_out(out,scores.data(),scores.size())) throw std::runtime_error("Output copy failed");
        const auto best=std::max_element(scores.begin(),scores.end());
        std::cout << "{\"task\":\"imagenet_classification\",\"runs\":10,\"mean_ms\":" << ms
                  << ",\"class_index\":" << (best-scores.begin())
                  << ",\"quantized_score\":" << unsigned(*best) << "}\n";
        symbol<void(*)(void*)>(library,"TfLiteInterpreterDelete")(interpreter);
        symbol<void(*)(void*)>(library,"TfLiteInterpreterOptionsDelete")(options);
        symbol<void(*)(void*)>(library,"TfLiteModelDelete")(model);
        dlclose(library);
        return 0;
    } catch(const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
