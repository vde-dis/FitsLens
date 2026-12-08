#include "fits_reader.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <map>

namespace fits {
namespace {

constexpr size_t kBlock = 2880;
constexpr size_t kCard = 80;
constexpr int kMaxHeaderBlocks = 2000;  // ~200 000 cartes : largement suffisant
constexpr int kMaxHdus = 32;
constexpr int64_t kMaxDim = 1 << 20;
constexpr int64_t kMaxNaxis = 999;      // limite de la norme FITS

using KeyMap = std::map<std::string, std::string>;

void setErr(std::string* err, const char* msg) {
    if (err) *err = msg;
}

std::string trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

std::string upper(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// Extrait la valeur d'une carte "KEY     = valeur / commentaire".
std::string parseValue(const char* card) {
    std::string rest(card + 10, kCard - 10);
    size_t i = 0;
    while (i < rest.size() && rest[i] == ' ') ++i;
    if (i < rest.size() && rest[i] == '\'') {
        std::string v;
        for (++i; i < rest.size(); ++i) {
            if (rest[i] == '\'') {
                if (i + 1 < rest.size() && rest[i + 1] == '\'') { v += '\''; ++i; }
                else break;
            } else {
                v += rest[i];
            }
        }
        return trim(v);
    }
    size_t slash = rest.find('/', i);
    return trim(rest.substr(i, slash == std::string::npos ? std::string::npos : slash - i));
}

bool toDouble(const KeyMap& k, const char* key, double& out) {
    auto it = k.find(key);
    if (it == k.end()) return false;
    std::string v = it->second;
    for (auto& c : v) if (c == 'D' || c == 'd') c = 'E';  // exposant Fortran
    char* end = nullptr;
    double d = std::strtod(v.c_str(), &end);
    if (end == v.c_str()) return false;
    out = d;
    return true;
}

bool toInt(const KeyMap& k, const char* key, int64_t& out) {
    double d;
    if (!toDouble(k, key, d)) return false;
    // Hors de la plage int64, llround n'est pas défini : on ignore la valeur.
    if (!(d > -9.0e18 && d < 9.0e18)) return false;
    out = static_cast<int64_t>(std::llround(d));
    return true;
}

// Lit un en-tête complet à partir de offset. Retourne l'offset des données.
bool readHeaderKeys(ByteSource& src, uint64_t offset, KeyMap& keys, uint64_t& dataOffset) {
    char block[kBlock];
    for (int b = 0; b < kMaxHeaderBlocks; ++b) {
        if (!src.read(offset + uint64_t(b) * kBlock, block, kBlock)) return false;
        for (size_t c = 0; c < kBlock / kCard; ++c) {
            const char* card = block + c * kCard;
            std::string key = trim(std::string(card, 8));
            if (key == "END") {
                dataOffset = offset + uint64_t(b + 1) * kBlock;
                return true;
            }
            if (key.empty() || card[8] != '=' ) continue;
            if (keys.find(key) == keys.end()) keys[key] = parseValue(card);
        }
    }
    return false;
}

// Multiplication sans débordement : retourne false si le résultat dépasse UINT64_MAX.
bool mulChecked(uint64_t a, uint64_t b, uint64_t& out) {
    if (a != 0 && b > UINT64_MAX / a) return false;
    out = a * b;
    return true;
}

bool validBayer(const std::string& p) {
    return p == "RGGB" || p == "BGGR" || p == "GRBG" || p == "GBRG";
}

float swapToFloat(const unsigned char* p, int bitpix) {
    switch (bitpix) {
    case 8:
        return float(p[0]);
    case 16: {
        int16_t v = int16_t((uint16_t(p[0]) << 8) | p[1]);
        return float(v);
    }
    case 32: {
        int32_t v = int32_t((uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]);
        return float(v);
    }
    case 64: {
        uint64_t u = 0;
        for (int i = 0; i < 8; ++i) u = (u << 8) | p[i];
        return float(int64_t(u));
    }
    case -32: {
        uint32_t u = (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
        float f;
        std::memcpy(&f, &u, 4);
        return f;
    }
    case -64: {
        uint64_t u = 0;
        for (int i = 0; i < 8; ++i) u = (u << 8) | p[i];
        double d;
        std::memcpy(&d, &u, 8);
        return float(d);
    }
    }
    return NAN;
}

// Indices de lignes/colonnes à lire. Avec pairs, on garde des paires (k*step, k*step+1)
// pour préserver la parité de la matrice de Bayer (step est alors pair).
std::vector<int64_t> pickIndices(int64_t dim, int64_t step, bool pairs) {
    std::vector<int64_t> idx;
    if (pairs) {
        for (int64_t k = 0; k + 1 < dim; k += step) { idx.push_back(k); idx.push_back(k + 1); }
    } else {
        for (int64_t k = 0; k < dim; k += step) idx.push_back(k);
    }
    return idx;
}

} // namespace

bool findImageHeader(ByteSource& src, Header& out, std::string* err) {
    uint64_t offset = 0;
    KeyMap primary;
    for (int hdu = 0; hdu < kMaxHdus; ++hdu) {
        KeyMap keys;
        uint64_t dataOffset = 0;
        if (!readHeaderKeys(src, offset, keys, dataOffset)) {
            setErr(err, hdu == 0 ? "en-tete FITS illisible" : "aucune image trouvee");
            return false;
        }
        if (hdu == 0) {
            if (keys.find("SIMPLE") == keys.end()) { setErr(err, "pas un fichier FITS"); return false; }
            primary = keys;
        }

        int64_t bitpix = 0, naxis = 0, pcount = 0, gcount = 1;
        toInt(keys, "BITPIX", bitpix);
        toInt(keys, "NAXIS", naxis);
        toInt(keys, "PCOUNT", pcount);
        toInt(keys, "GCOUNT", gcount);
        // Un NAXIS aberrant ferait tourner la boucle ci-dessous indéfiniment.
        if (naxis < 0 || naxis > kMaxNaxis) {
            setErr(err, "NAXIS invalide");
            return false;
        }
        int64_t naxes[3] = {0, 0, 0};
        uint64_t nelem = naxis > 0 ? 1 : 0;
        bool sizeOk = true;
        for (int64_t i = 0; i < naxis; ++i) {
            int64_t n = 0;
            std::string k = "NAXIS" + std::to_string(i + 1);
            toInt(keys, k.c_str(), n);
            if (i < 3) naxes[i] = n;
            if (!mulChecked(nelem, uint64_t(std::max<int64_t>(n, 0)), nelem)) sizeOk = false;
        }

        bool isImageHdu = hdu == 0 || upper(keys["XTENSION"]) == "IMAGE";
        bool goodBitpix = bitpix == 8 || bitpix == 16 || bitpix == 32 || bitpix == 64 ||
                          bitpix == -32 || bitpix == -64;
        if (isImageHdu && goodBitpix && naxis >= 2 && naxes[0] > 0 && naxes[1] > 0 &&
            naxes[0] <= kMaxDim && naxes[1] <= kMaxDim) {
            Header h;
            h.bitpix = int(bitpix);
            h.naxis = int(naxis);
            for (int i = 0; i < 3; ++i) h.naxes[i] = naxes[i];
            toDouble(keys, "BZERO", h.bzero);
            toDouble(keys, "BSCALE", h.bscale);
            if (h.bscale == 0.0) h.bscale = 1.0;

            // Mots-clés d'acquisition : dans l'extension, sinon hérités du HDU primaire.
            auto lookup = [&](const char* k) -> const std::string* {
                auto it = keys.find(k);
                if (it != keys.end()) return &it->second;
                it = primary.find(k);
                return it != primary.end() ? &it->second : nullptr;
            };
            if (auto p = lookup("BAYERPAT")) h.bayerpat = upper(trim(*p));
            if (!validBayer(h.bayerpat)) h.bayerpat.clear();
            KeyMap merged = primary;
            for (auto& kv : keys) merged[kv.first] = kv.second;
            int64_t v = 0;
            if (toInt(merged, "XBAYROFF", v)) h.xbayroff = int(v & 1);
            if (toInt(merged, "YBAYROFF", v)) h.ybayroff = int(v & 1);
            if (auto p = lookup("ROWORDER")) h.topDown = upper(trim(*p)) == "TOP-DOWN";
            h.dataOffset = dataOffset;
            out = h;
            return true;
        }

        // Taille des données du HDU à sauter. Si elle déborde, le fichier est incohérent :
        // on s'arrête plutôt que de lire à un offset arbitraire.
        uint64_t bytes = 0;
        const uint64_t pc = uint64_t(std::max<int64_t>(pcount, 0));
        sizeOk = sizeOk && nelem <= UINT64_MAX - pc &&
                 mulChecked(uint64_t(bitpix < 0 ? -bitpix : bitpix) / 8, pc + nelem, bytes) &&
                 mulChecked(bytes, uint64_t(std::max<int64_t>(gcount, 1)), bytes) &&
                 bytes <= UINT64_MAX - kBlock - dataOffset;
        if (!sizeOk) {
            setErr(err, "taille de HDU invalide");
            return false;
        }
        offset = dataOffset + (bytes + kBlock - 1) / kBlock * kBlock;
    }
    setErr(err, "aucune image trouvee");
    return false;
}

bool readImage(ByteSource& src, int targetSize, Image& out, std::string* err) {
    Header h;
    if (!findImageHeader(src, h, err)) return false;

    const int64_t W = h.naxes[0], H = h.naxes[1];
    const int planes = (h.naxis >= 3 && h.naxes[2] == 3) ? 3 : 1;
    const bool bayer = planes == 1 && !h.bayerpat.empty() && W >= 2 && H >= 2;

    const int64_t want = std::max(2 * int64_t(std::max(targetSize, 16)), int64_t(32));
    int64_t step = std::max<int64_t>(1, std::max(W, H) / want);
    if (bayer) step = std::max<int64_t>(2, step & ~int64_t(1));

    const auto xs = pickIndices(W, step, bayer);
    const auto ys = pickIndices(H, step, bayer);
    if (xs.empty() || ys.empty()) { setErr(err, "image vide"); return false; }

    const size_t bpp = size_t(std::abs(h.bitpix) / 8);
    const uint64_t rowBytes = uint64_t(W) * bpp;
    const uint64_t planeBytes = rowBytes * uint64_t(H);

    out = Image{};
    out.width = int(xs.size());
    out.height = int(ys.size());
    out.channels = planes;
    out.bayer = bayer;
    out.bayerpat = h.bayerpat;
    out.xbayroff = h.xbayroff;
    out.ybayroff = h.ybayroff;
    out.topDown = h.topDown;
    out.data.resize(size_t(out.width) * out.height * planes);

    const float bz = float(h.bzero), bs = float(h.bscale);
    std::vector<unsigned char> row(static_cast<size_t>(rowBytes));
    for (int c = 0; c < planes; ++c) {
        for (size_t yi = 0; yi < ys.size(); ++yi) {
            uint64_t off = h.dataOffset + uint64_t(c) * planeBytes + uint64_t(ys[yi]) * rowBytes;
            if (!src.read(off, row.data(), row.size())) {
                setErr(err, "donnees tronquees");
                return false;
            }
            float* dst = out.data.data() + (size_t(c) * out.height + yi) * out.width;
            for (size_t xi = 0; xi < xs.size(); ++xi) {
                float v = swapToFloat(row.data() + size_t(xs[xi]) * bpp, h.bitpix);
                dst[xi] = bz + bs * v;
            }
        }
    }
    return true;
}

} // namespace fits
