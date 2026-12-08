// Fuzzer libFuzzer du pipeline complet (lecture FITS -> vignette).
//   cmake -S . -B build-fuzz -DCMAKE_CXX_COMPILER=clang++ -DFITSLENS_FUZZ=ON
//         -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -g"
//   cmake --build build-fuzz --target fuzz_render
//   build-fuzz/fuzz_render -max_total_time=60 -timeout=5
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "render.h"

namespace {
struct MemSource : fits::ByteSource {
    const uint8_t* d;
    size_t n;
    bool read(uint64_t off, void* buf, size_t k) override {
        if (off > n || k > n - off) return false;
        std::memcpy(buf, d + off, k);
        return true;
    }
};
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    // Le premier octet choisit la taille de vignette (1..256), comme l'Explorateur varie cx.
    if (size < 1) return 0;
    MemSource src;
    src.d = data + 1;
    src.n = size - 1;
    fits::Bitmap bmp;
    std::string err;
    fits::renderThumbnail(src, int(data[0]) + 1, bmp, &err);
    return 0;
}
