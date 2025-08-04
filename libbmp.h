#pragma once

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <variant>
#include <vector>


namespace libbmp {

    enum class CompressionType : std::uint32_t {
        RGB       = 0x00,
        BITFIELDS = 0x03,
    };

#pragma pack(push, 1)
    struct BitmapFileHeader {
        std::uint8_t fileType[2];
        std::uint32_t fileSize;
        std::uint16_t reserved1;
        std::uint16_t reserved2;
        std::uint32_t offset;
    };
#pragma pack(pop)

#pragma pack(push, 1)
    struct BitmapInfoHeader {
        std::uint32_t headerSize;
        std::int32_t width;
        std::int32_t height;
        std::uint16_t planes;
        std::uint16_t bitsPerPixel;
        CompressionType compressionType;
        std::uint32_t imageDataSize;
        std::int32_t pixelsPerMeterX;
        std::int32_t pixelsPerMeterY;
        std::uint32_t usedColors;
        std::uint32_t importantColors;
    };
#pragma pack(pop)

#pragma pack(push, 1)
    struct BitmapV4Header : BitmapInfoHeader {
        std::uint32_t rMask;
        std::uint32_t gMask;
        std::uint32_t bMask;
        std::uint32_t aMask;
        std::uint8_t colorSpaceType[4];
        struct {
            struct {
                std::uint32_t x; // 2.30 bits fixed point number.
                std::uint32_t y; // 2.30 bits fixed point number.
                std::uint32_t z; // 2.30 bits fixed point number.
            } r;
            struct {
                std::uint32_t x; // 2.30 bits fixed point number.
                std::uint32_t y; // 2.30 bits fixed point number.
                std::uint32_t z; // 2.30 bits fixed point number.
            } g;
            struct {
                std::uint32_t x; // 2.30 bits fixed point number.
                std::uint32_t y; // 2.30 bits fixed point number.
                std::uint32_t z; // 2.30 bits fixed point number.
            } b;
        } endpoints;
        std::uint32_t rGamma; // 16.16 bits fixed point number.
        std::uint32_t gGamma; // 16.16 bits fixed point number.
        std::uint32_t bGamma; // 16.16 bits fixed point number.
    };
#pragma pack(pop)

#pragma pack(push, 1)
    struct BitmapV5Header : BitmapV4Header {
        std::uint32_t intent;
        std::uint32_t profileOffset;
        std::uint32_t profileSize;
        std::uint32_t reserved;
    };
#pragma pack(pop)

    struct ColorMask {
        ColorMask(
            std::uint32_t r,
            std::uint32_t g,
            std::uint32_t b,
            std::uint32_t a
        ) :
            r(r),
            g(g),
            b(b),
            a(a),
            r_shiftr(std::countr_zero(r)),
            g_shiftr(std::countr_zero(g)),
            b_shiftr(std::countr_zero(b)),
            a_shiftr(std::countr_zero(a))
        { }

        std::uint32_t r;
        std::uint32_t g;
        std::uint32_t b;
        std::uint32_t a;
        std::uint8_t r_shiftr;
        std::uint8_t g_shiftr;
        std::uint8_t b_shiftr;
        std::uint8_t a_shiftr;
    };

    struct RGBA {
        std::uint8_t r;
        std::uint8_t g;
        std::uint8_t b;
        std::uint8_t a;
    };

    struct Image {
        std::int32_t width;
        std::int32_t height;
        std::vector<RGBA> pixels;
    };

    constexpr auto FILE_HEADER_SIZE = 14;

    constexpr std::array<std::uint16_t, 2> SUPPORTED_BPP = {
        24, 32
    };

    constexpr std::array<std::uint16_t, 3> SUPPORTED_DIB_HEADER_SIZE = {
        40, 108, 124
    };

    template <typename T>
    inline T Read(std::istream & in) {
        T t;
        in.read(reinterpret_cast<char *>(&t), sizeof(t));
        return t;
    }

    inline std::unique_ptr<BitmapInfoHeader> ReadDIBHeader(
        std::istream & in,
        decltype(BitmapInfoHeader::headerSize) headerSize
    ) {
        switch (headerSize) {
        case sizeof(BitmapInfoHeader) :
            return std::make_unique<BitmapInfoHeader>(Read<BitmapInfoHeader>(in));
        case sizeof(BitmapV4Header) :
            return std::make_unique<BitmapV4Header>(Read<BitmapV4Header>(in));
        case sizeof(BitmapV5Header) :
            return std::make_unique<BitmapV5Header>(Read<BitmapV5Header>(in));
        }
        throw std::runtime_error("Error: unsupported dib header type.");
    }

    inline std::int32_t GetStride(std::uint16_t bitsPerPixel, std::int32_t width) {
        return (bitsPerPixel * std::uint64_t(width) + 31) / 32 * 4;
    }

    inline ColorMask GetColorMask(
        const BitmapInfoHeader * pInfoHeader
    ) {
        const ColorMask defaultMask {
            0x00ff0000,
            0x0000ff00,
            0x000000ff,
            0x00000000,
        };

        if (pInfoHeader->headerSize == sizeof(BitmapInfoHeader)) {
            return defaultMask;
        }
        else if (
            pInfoHeader->headerSize == sizeof(BitmapV4Header)
            || pInfoHeader->headerSize == sizeof(BitmapV5Header)
        ) {
            const auto compressionType = pInfoHeader->compressionType;
            const auto pV4Header = static_cast<const BitmapV4Header *>(pInfoHeader);

            if (compressionType == CompressionType::RGB) {
                return defaultMask;
            }
            else if (compressionType == CompressionType::BITFIELDS) {
                return {
                    pV4Header->rMask,
                    pV4Header->gMask,
                    pV4Header->bMask,
                    pV4Header->aMask,
                };
            }
            else {
                throw std::runtime_error("Error: unsupported compression type.");
            }
        }
        else {
            std::unreachable();
        }
    }

    inline void ReadRow(
        const std::vector<std::uint8_t> & buffer,
        RGBA * out,
        std::uint16_t bitsPerPixel,
        std::int32_t width,
        const ColorMask & mask
    ) {
        for (std::int32_t x = 0; x < width; ++x) {
            const std::uint32_t * pixel = reinterpret_cast<const std::uint32_t *>(buffer.data() + bitsPerPixel / 8 * x);
            out[x] = {
                .r = std::uint8_t((*pixel & mask.r) >> mask.r_shiftr),
                .g = std::uint8_t((*pixel & mask.g) >> mask.g_shiftr),
                .b = std::uint8_t((*pixel & mask.b) >> mask.b_shiftr),
                .a = mask.a
                    ? std::uint8_t((*pixel & mask.a) >> mask.a_shiftr)
                    : std::uint8_t(0xff),
            };
        }
    }

    inline Image LoadBitmapFile(std::filesystem::path path) {
        const auto fileSize = std::filesystem::file_size(path);
        if (auto file = std::ifstream(path, std::ios_base::binary)) {
            if (fileSize >= sizeof(BitmapFileHeader) + sizeof(BitmapInfoHeader::headerSize)) {
                const auto fileHeader = Read<BitmapFileHeader>(file);
                const auto dibHeaderSize = Read<decltype(BitmapInfoHeader::headerSize)>(file);

                if (
                    fileHeader.fileType[0] == 'B'
                    && fileHeader.fileType[1] == 'M'
                    && fileHeader.fileSize == fileSize
                    && fileSize >= sizeof(BitmapFileHeader) + dibHeaderSize
                ) {
                    file.seekg(sizeof(BitmapFileHeader));
                    const auto pInfoHeader = ReadDIBHeader(file, dibHeaderSize);

                    if (
                        pInfoHeader->width >= 0
                        && pInfoHeader->planes == 1
                        && std::ranges::contains(SUPPORTED_BPP, pInfoHeader->bitsPerPixel)
                    ) {
                        const auto bytesPerRow = (pInfoHeader->bitsPerPixel / 8) * pInfoHeader->width;
                        const auto stride = GetStride(pInfoHeader->bitsPerPixel, pInfoHeader->width);
                        const auto colorMask = GetColorMask(pInfoHeader.get());
                        const auto absHeight = std::abs(pInfoHeader->height);
                        std::vector<RGBA> pixels(pInfoHeader->width * absHeight);
                        std::vector<std::uint8_t> buffer(stride);

                        for (std::int32_t y = 0; y < absHeight; ++y) {
                            const auto row = pInfoHeader->height < 0 ? y : absHeight - y - 1;
                            const auto out = pixels.data() + pInfoHeader->width * row;

                            file.read(reinterpret_cast<char *>(buffer.data()), buffer.size());
                            ReadRow(buffer, out, pInfoHeader->bitsPerPixel, pInfoHeader->width, colorMask);
                        }

                        return {
                            .width  = pInfoHeader->width,
                            .height = absHeight,
                            .pixels = std::move(pixels),
                        };
                    }
                    else {
                        throw std::runtime_error("Error: unsupported header.");
                    }
                }
                else {
                    throw std::runtime_error("Error: this file is not supported.");
                }
            }
            else {
                throw std::runtime_error("Error: this file does not include bitmap headers.");
            }
        }
        else {
            throw std::runtime_error("Error: the file does not exist.");
        }
    }

}
