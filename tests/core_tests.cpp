// Tests du coeur (lecture FITS -> vignette), sans dépendance ni Windows.
// Les fichiers sont construits en mémoire ; ctest lance cet exécutable.
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "render.h"

namespace {

int g_failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::fprintf(stderr, "  ECHEC %s:%d : %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                                        \
        }                                                                        \
    } while (0)

struct MemSource : fits::ByteSource {
    const std::vector<uint8_t>& d;
    explicit MemSource(const std::vector<uint8_t>& v) : d(v) {}
    bool read(uint64_t off, void* buf, size_t n) override {
        if (off > d.size() || n > d.size() - off) return false;
        std::memcpy(buf, d.data() + off, n);
        return true;
    }
};

std::string card(const std::string& key, const std::string& value = "") {
    std::string s = key;
    s.resize(8, ' ');
    if (!value.empty()) {
        std::string v = value;
        if (v.size() < 20) v.insert(0, 20 - v.size(), ' ');
        s += "= " + v;
    }
    s.resize(80, ' ');
    return s;
}

std::string str(const std::string& v) { return "'" + v + "'"; }

void appendHeader(std::vector<uint8_t>& out, std::vector<std::string> cards) {
    cards.push_back(card("END"));
    std::string h;
    for (auto& c : cards) h += c;
    h.resize((h.size() + 2879) / 2880 * 2880, ' ');
    out.insert(out.end(), h.begin(), h.end());
}

void padData(std::vector<uint8_t>& out) { out.resize((out.size() + 2879) / 2880 * 2880, 0); }

void putBE(std::vector<uint8_t>& out, uint64_t v, int bytes) {
    for (int i = bytes - 1; i >= 0; --i) out.push_back(uint8_t(v >> (8 * i)));
}

// Scène W x H, ligne 0 = haut de l'écran : moitié gauche-haute claire, reste sombre.
constexpr int W = 64, H = 48;
bool brightAt(int x, int y) { return x < W / 2 && y < H / 2; }

// Image mono 16 bits signée + BZERO 32768, ordre FITS standard (ligne 0 = bas).
std::vector<uint8_t> mono16(std::vector<std::string> extra = {}) {
    std::vector<uint8_t> f;
    std::vector<std::string> cs = {card("SIMPLE", "T"), card("BITPIX", "16"), card("NAXIS", "2"),
                                   card("NAXIS1", std::to_string(W)), card("NAXIS2", std::to_string(H)),
                                   card("BZERO", "32768"), card("BSCALE", "1")};
    cs.insert(cs.end(), extra.begin(), extra.end());
    appendHeader(f, cs);
    for (int fy = 0; fy < H; ++fy) {
        int y = H - 1 - fy;
        for (int x = 0; x < W; ++x) {
            int v = (brightAt(x, y) ? 50000 : 1000 + (x + y) % 7) - 32768;
            putBE(f, uint16_t(int16_t(v)), 2);
        }
    }
    padData(f);
    return f;
}

bool render(const std::vector<uint8_t>& f, int size, fits::Bitmap& bmp, std::string* err = nullptr) {
    MemSource src(f);
    std::string e;
    bool ok = fits::renderThumbnail(src, size, bmp, &e);
    if (err) *err = e;
    return ok;
}

// Pixel (x, y) de la vignette, coordonnées relatives 0..1 de la scène.
const uint8_t* px(const fits::Bitmap& b, double rx, double ry) {
    int x = int(rx * b.width), y = int(ry * b.height);
    return &b.bgra[(size_t(y) * b.width + x) * 4];
}

void testMonoOrientation() {
    fits::Bitmap b;
    CHECK(render(mono16(), 32, b));
    CHECK(b.width == 32 && b.height == 24);
    CHECK(px(b, 0.2, 0.2)[1] > 200);  // haut-gauche clair
    CHECK(px(b, 0.8, 0.8)[1] < 128);  // bas-droite sombre
    CHECK(px(b, 0.2, 0.8)[1] < 128);
}

void testTopDown() {
    // Même données mais déclarées TOP-DOWN : la scène apparaît retournée.
    fits::Bitmap b;
    CHECK(render(mono16({card("ROWORDER", str("TOP-DOWN"))}), 32, b));
    CHECK(px(b, 0.2, 0.8)[1] > 200);
    CHECK(px(b, 0.2, 0.2)[1] < 128);
}

void testRgbCube() {
    std::vector<uint8_t> f;
    appendHeader(f, {card("SIMPLE", "T"), card("BITPIX", "-32"), card("NAXIS", "3"),
                     card("NAXIS1", std::to_string(W)), card("NAXIS2", std::to_string(H)),
                     card("NAXIS3", "3"), card("ROWORDER", str("TOP-DOWN"))});
    for (int c = 0; c < 3; ++c)
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                float v = 0.1f + 0.001f * float((x * 3 + y) % 5);
                if (brightAt(x, y) && c == 0) v = 0.9f;  // carré rouge en haut à gauche
                if (!brightAt(x, y) && x >= W / 2 && y >= H / 2 && c == 2) v = 0.9f;  // bleu en bas à droite
                uint32_t u;
                std::memcpy(&u, &v, 4);
                putBE(f, u, 4);
            }
    padData(f);
    fits::Bitmap b;
    CHECK(render(f, 64, b));
    const uint8_t* tl = px(b, 0.2, 0.2);
    CHECK(tl[2] > 200 && tl[1] < 128 && tl[0] < 128);  // BGRA : rouge
    const uint8_t* br = px(b, 0.8, 0.8);
    CHECK(br[0] > 200 && br[1] < 128 && br[2] < 128);  // bleu
}

void testBayer() {
    // Mosaïque RGGB écrite de haut en bas : seule la couleur rouge est forte en haut à gauche.
    std::vector<uint8_t> f;
    appendHeader(f, {card("SIMPLE", "T"), card("BITPIX", "16"), card("NAXIS", "2"),
                     card("NAXIS1", std::to_string(W)), card("NAXIS2", std::to_string(H)),
                     card("BZERO", "32768"), card("BAYERPAT", str("RGGB")), card("ROWORDER", str("TOP-DOWN"))});
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            bool red = (y % 2 == 0) && (x % 2 == 0);
            int v = (brightAt(x, y) && red) ? 60000 : 1000 + (x + y) % 5;
            putBE(f, uint16_t(int16_t(v - 32768)), 2);
        }
    padData(f);
    fits::Bitmap b;
    CHECK(render(f, 64, b));
    CHECK(b.width == W / 2 && b.height == H / 2);
    const uint8_t* tl = px(b, 0.2, 0.2);
    CHECK(tl[2] > 200 && tl[1] < 128 && tl[0] < 128);
}

void testNanAndExtension() {
    std::vector<uint8_t> f;
    appendHeader(f, {card("SIMPLE", "T"), card("BITPIX", "8"), card("NAXIS", "0"), card("EXTEND", "T")});
    appendHeader(f, {card("XTENSION", str("IMAGE")), card("BITPIX", "-64"), card("NAXIS", "2"),
                     card("NAXIS1", std::to_string(W)), card("NAXIS2", std::to_string(H)),
                     card("PCOUNT", "0"), card("GCOUNT", "1")});
    for (int fy = 0; fy < H; ++fy)
        for (int x = 0; x < W; ++x) {
            double v = fy < 4 ? NAN : 0.2 + 0.01 * ((x + fy) % 7);  // 4 lignes du bas en NaN
            uint64_t u;
            std::memcpy(&u, &v, 8);
            putBE(f, u, 8);
        }
    padData(f);
    fits::Bitmap b;
    CHECK(render(f, 64, b));
    const uint8_t* bottom = px(b, 0.5, 0.99);
    CHECK(bottom[0] == 0 && bottom[1] == 0 && bottom[2] == 0);  // NaN -> noir
    CHECK(px(b, 0.5, 0.5)[1] > 0);
}

void testSizeLimit() {
    fits::Bitmap b;
    for (int s : {1, 7, 16, 33, 256}) {
        CHECK(render(mono16(), s, b));
        CHECK(b.width >= 1 && b.height >= 1 && b.width <= s && b.height <= s);
        CHECK(b.bgra.size() == size_t(b.width) * b.height * 4);
    }
}

// Fichiers malformés : doivent échouer proprement et vite.
void expectFailFast(const char* name, const std::vector<uint8_t>& f) {
    auto t0 = std::chrono::steady_clock::now();
    fits::Bitmap b;
    std::string err;
    bool ok = render(f, 256, b, &err);
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    if (ok || s > 1.0) std::fprintf(stderr, "  %s : ok=%d en %.2f s (%s)\n", name, ok, s, err.c_str());
    CHECK(!ok);
    CHECK(s < 1.0);
}

std::vector<uint8_t> headerOnly(std::vector<std::string> cs) {
    std::vector<uint8_t> f;
    appendHeader(f, cs);
    return f;
}

void testMalformed() {
    expectFailFast("vide", {});
    expectFailFast("pas FITS", std::vector<uint8_t>(2880, 'x'));
    expectFailFast("NAXIS enorme", headerOnly({card("SIMPLE", "T"), card("BITPIX", "16"), card("NAXIS", "1000000000000000000")}));
    expectFailFast("NAXIS negatif", headerOnly({card("SIMPLE", "T"), card("BITPIX", "16"), card("NAXIS", "-3")}));
    expectFailFast("BITPIX hors plage", headerOnly({card("SIMPLE", "T"), card("BITPIX", "1E300"), card("NAXIS", "2"),
                                                    card("NAXIS1", "0"), card("NAXIS2", "5")}));
    expectFailFast("taille de HDU qui deborde",
                   headerOnly({card("SIMPLE", "T"), card("BITPIX", "16"), card("NAXIS", "3"), card("NAXIS1", "0"),
                               card("NAXIS2", "9000000000000000000"), card("NAXIS3", "9000000000000000000")}));
    expectFailFast("dimensions trop grandes",
                   headerOnly({card("SIMPLE", "T"), card("BITPIX", "16"), card("NAXIS", "2"),
                               card("NAXIS1", "2000000"), card("NAXIS2", "10")}));
    expectFailFast("donnees tronquees", headerOnly({card("SIMPLE", "T"), card("BITPIX", "16"), card("NAXIS", "2"),
                                                    card("NAXIS1", "100"), card("NAXIS2", "100")}));
    std::vector<uint8_t> noEnd;
    for (int i = 0; i < 36 * 4; ++i) {
        std::string c = card("SIMPLE", "T");
        noEnd.insert(noEnd.end(), c.begin(), c.end());
    }
    expectFailFast("sans END", noEnd);
}

// Écrit les fichiers valides des tests dans dir : corpus de départ du fuzzer.
void writeSeeds(const std::string& dir) {
    const std::pair<const char*, std::vector<uint8_t>> seeds[] = {
        {"mono16.fits", mono16()},
        {"mono16_topdown.fits", mono16({card("ROWORDER", str("TOP-DOWN"))})},
        {"bayer.fits", mono16({card("BAYERPAT", str("RGGB")), card("XBAYROFF", "1")})},
    };
    for (auto& s : seeds) {
        std::string path = dir + "/" + s.first;
        if (FILE* f = std::fopen(path.c_str(), "wb")) {
            // Premier octet : taille de vignette lue par fuzz_render.
            std::fputc(63, f);
            std::fwrite(s.second.data(), 1, s.second.size(), f);
            std::fclose(f);
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::string(argv[1]) == "--write-seeds") {
        writeSeeds(argv[2]);
        return 0;
    }
    const std::pair<const char*, std::function<void()>> tests[] = {
        {"orientation mono", testMonoOrientation},
        {"ROWORDER TOP-DOWN", testTopDown},
        {"cube RGB", testRgbCube},
        {"Bayer RGGB", testBayer},
        {"NaN et extension IMAGE", testNanAndExtension},
        {"taille de vignette", testSizeLimit},
        {"fichiers malformes", testMalformed},
    };
    for (auto& t : tests) {
        int before = g_failures;
        t.second();
        std::printf("%s %s\n", g_failures == before ? "OK   " : "ECHEC", t.first);
    }
    if (g_failures) std::printf("%d verification(s) en echec\n", g_failures);
    return g_failures ? 1 : 0;
}
