/*
    SlateX - 2026
*/
#pragma once
#include <zlib.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <string>
#include <cstdint>
#include <cstring>

// minimal ZIP reader — handles STORE (0) and DEFLATE (8) entries only,
// no encryption, no zip64. Dat's everyting a normal build artifact
// (our own latest.zip) ever needs — no reason to vendor a whole
// general-purpose zip library just for dis
class ZipExtractor {
public:
    static bool Extract(const std::filesystem::path& ZipPath, const std::filesystem::path& DestDir) {
        std::ifstream In(ZipPath, std::ios::binary);
        if (!In) return false;

        In.seekg(0, std::ios::end);
        size_t FileSize = static_cast<size_t>(In.tellg());
        if (FileSize < 22) return false;

        std::vector<uint8_t> Data(FileSize);
        In.seekg(0);
        In.read(reinterpret_cast<char*>(Data.data()), static_cast<std::streamsize>(FileSize));
        In.close();

        // find End Of Central Directory record, scanning backward —
        // max zip comment length is 65535, record itself is 22 bytes
        constexpr uint32_t EOCD_SIG = 0x06054b50;
        size_t ScanFloor = (FileSize > 22 + 65535) ? FileSize - (22 + 65535) : 0;
        int64_t EocdPos = -1;
        for (size_t i = FileSize - 22; ; i--) {
            if (ReadU32(Data, i) == EOCD_SIG) { EocdPos = static_cast<int64_t>(i); break; }
            if (i == ScanFloor) break;
            if (i == 0) break;
        }
        if (EocdPos < 0) return false;

        uint16_t EntryCount = ReadU16(Data, static_cast<size_t>(EocdPos) + 10);
        uint32_t CdOffset   = ReadU32(Data, static_cast<size_t>(EocdPos) + 16);

        constexpr uint32_t CD_SIG = 0x02014b50;
        size_t Pos = CdOffset;

        for (uint16_t i = 0; i < EntryCount; i++) {
            if (Pos + 46 > Data.size() || ReadU32(Data, Pos) != CD_SIG) return false;

            uint16_t Method      = ReadU16(Data, Pos + 10);
            uint32_t CompSize    = ReadU32(Data, Pos + 20);
            uint32_t UncompSize  = ReadU32(Data, Pos + 24);
            uint16_t NameLen     = ReadU16(Data, Pos + 28);
            uint16_t ExtraLen    = ReadU16(Data, Pos + 30);
            uint16_t CommentLen  = ReadU16(Data, Pos + 32);
            uint32_t LocalOffset = ReadU32(Data, Pos + 42);

            if (Pos + 46 + NameLen > Data.size()) return false;
            std::string Name(reinterpret_cast<const char*>(&Data[Pos + 46]), NameLen);

            if (!ExtractEntry(Data, LocalOffset, Method, CompSize, UncompSize, Name, DestDir))
                return false;

            Pos += 46 + NameLen + ExtraLen + CommentLen;
        }

        return true;
    }

private:
    static uint16_t ReadU16(const std::vector<uint8_t>& D, size_t P) {
        return static_cast<uint16_t>(D[P]) | (static_cast<uint16_t>(D[P + 1]) << 8);
    }
    static uint32_t ReadU32(const std::vector<uint8_t>& D, size_t P) {
        return static_cast<uint32_t>(D[P]) | (static_cast<uint32_t>(D[P + 1]) << 8)
             | (static_cast<uint32_t>(D[P + 2]) << 16) | (static_cast<uint32_t>(D[P + 3]) << 24);
    }

    static bool ExtractEntry(const std::vector<uint8_t>& Data, uint32_t LocalOffset, uint16_t Method,
                              uint32_t CompSize, uint32_t UncompSize, const std::string& Name,
                              const std::filesystem::path& DestDir) {
        constexpr uint32_t LOCAL_SIG = 0x04034b50;
        if (LocalOffset + 30 > Data.size() || ReadU32(Data, LocalOffset) != LOCAL_SIG) return false;

        uint16_t LNameLen  = ReadU16(Data, LocalOffset + 26);
        uint16_t LExtraLen = ReadU16(Data, LocalOffset + 28);
        size_t DataStart = LocalOffset + 30 + LNameLen + LExtraLen;
        if (DataStart + CompSize > Data.size()) return false;

        std::filesystem::path OutPath = DestDir / Name;
        std::error_code Ec;

        // directory entry — name ends in '/', noting to decompress
        if (!Name.empty() && Name.back() == '/') {
            std::filesystem::create_directories(OutPath, Ec);
            return true;
        }

        std::filesystem::create_directories(OutPath.parent_path(), Ec);

        std::vector<uint8_t> Out(UncompSize);
        if (Method == 0) {
            if (CompSize != UncompSize) return false;
            if (UncompSize > 0) std::memcpy(Out.data(), &Data[DataStart], UncompSize);
        } else if (Method == 8) {
            z_stream Strm{};
            if (inflateInit2(&Strm, -MAX_WBITS) != Z_OK) return false; // raw deflate, no zlib/gzip wrapper — dat's what ZIP entries actually contain
            Strm.next_in   = const_cast<Bytef*>(&Data[DataStart]);
            Strm.avail_in  = CompSize;
            Strm.next_out  = Out.data();
            Strm.avail_out = UncompSize;
            int Res = inflate(&Strm, Z_FINISH);
            inflateEnd(&Strm);
            if (Res != Z_STREAM_END) return false;
        } else {
            return false; // unsupported method — never produced by our own build pipeline
        }

        std::ofstream OutFile(OutPath, std::ios::binary);
        if (!OutFile) return false;
        if (!Out.empty()) OutFile.write(reinterpret_cast<const char*>(Out.data()), static_cast<std::streamsize>(Out.size()));
        return true;
    }
};