#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Reads the .uz files of UE1 package redirects (made by "ucc compress", the same format in 436 and
// 469). Written from the observed format, see docs/multiplayer.md:
//   int32 1234, FString file name, then four stages undone in this order:
//   Huffman (one stream), move-to-front, Burrows-Wheeler (blocks) and run length.
// Signature 5678 (seen on a 451 server's redirect, read by ucc 451) adds one run length stage
// between Huffman and move-to-front.
// Returns false and a message in error when the data is not a valid .uz file.
bool DecompressUz(const std::vector<uint8_t>& in, std::vector<uint8_t>& out, std::string& fileName, std::string& error);
