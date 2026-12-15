// Phase 183.3: the stacking harness (core/StackHarness.h) and the
// readers for AutoStakkert's images (core/ImageRead.h).
//
// Readers: Deflate against streams made by Python's zlib, PNG with every
// filter at 8 and 16 bits, TIFF in both byte orders, planar, Deflate and
// predictor, float; FITS from the app's own writer.
//
// The comparison: synthetic stacks of a banded disc and a textured
// surface with known blur, noise, light and position. AutoStakkert's
// image is drawn at twice the grid (as a debayered stack is) and binned
// back. Equal blur reads as equal; a sharper AS as QUICK STACK losing; a
// noisier AS is not mistaken for a sharper one; positions come back to a
// tenth of a pixel. Then the tools end to end on a small SER.
#include "core/ImageRead.h"
#include "core/StackHarness.h"
#include "core/ToolRunner.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

using namespace raduk::core;
namespace fs = std::filesystem;
namespace sh = raduk::core::stackharness;
namespace ir = raduk::core::imageread;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("  FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++g_fail; } } while (0)

// Made with Python's zlib (tests/stack_harness.cpp, Gen(5000)): level 9 (a dynamic block) and Z_FIXED.
static const uint8_t kDyn[] = {
    0x78,0xda,0xbd,0x97,0x7b,0x48,0x53,0x71,0x14,0xc7,0x5b,0xb1,0xa2,0xab,0x29,0x16,0x19,0x91,0xd5,0xa5,
    0x28,0x17,0x52,0x04,0x95,0x11,0x84,0xb4,0x3f,0x92,0x7c,0xf5,0x60,0x58,0x61,0x62,0x0e,0xdb,0xc6,0x65,
    0xe8,0x6c,0x6e,0xa2,0xfd,0xe1,0x83,0x32,0x95,0xfa,0xb3,0x97,0x4a,0xfd,0x65,0x20,0x8d,0x55,0x18,0xce,
    0x17,0x3d,0x50,0x4b,0xc2,0x4a,0x0c,0xc3,0x42,0x31,0x1a,0x61,0x51,0x19,0x59,0x99,0x26,0x59,0xc1,0xee,
    0x6f,0x71,0xcf,0xbd,0xe7,0x77,0x1f,0x5b,0xf5,0xef,0xce,0xe7,0x7c,0xcf,0xf7,0x9c,0xfb,0x7b,0xcd,0xe8,
    0x76,0x39,0x4c,0x2e,0xb3,0xdd,0x6e,0x71,0xba,0x58,0xc6,0xea,0x34,0xe7,0x5b,0xd8,0x22,0x8b,0x85,0x2b,
    0xb0,0xb1,0x19,0x0e,0x47,0x01,0x5b,0xe4,0x32,0xe7,0xd9,0xd9,0x54,0x77,0x21,0xe7,0xb2,0x38,0x59,0xaf,
    0x11,0xe0,0x3d,0x52,0x92,0x33,0x99,0x5d,0x6e,0x67,0x01,0x0b,0xc1,0xb7,0x52,0x70,0x13,0x0a,0xf2,0x06,
    0x46,0x91,0xd2,0x32,0xf8,0x2d,0x01,0xde,0x8e,0x71,0x1c,0xcf,0xd5,0xa8,0x94,0x7d,0xce,0xe3,0x3b,0x05,
    0x78,0xe1,0x21,0x23,0x7d,0x50,0xbd,0xca,0x92,0x69,0x20,0x21,0x4f,0x75,0x6b,0x07,0x62,0x54,0xa3,0xf4,
    0xaf,0x16,0x4e,0x92,0x15,0x82,0x7b,0x79,0xe8,0x0a,0x89,0x7a,0x48,0x94,0x59,0xf8,0x5f,0x6c,0xfa,0x60,
    0x42,0x44,0x48,0xfa,0x71,0x10,0xdc,0x0c,0xa1,0x4c,0x19,0x4d,0x0e,0xa2,0x15,0x36,0xc6,0xf0,0x6f,0x86,
    0x8e,0x25,0xa5,0x57,0x2f,0x17,0x51,0x39,0x54,0xb9,0x2c,0x4c,0x27,0x99,0x46,0x27,0xd7,0x59,0x99,0xd3,
    0x70,0x1a,0x97,0x65,0x8c,0x0c,0x46,0xcf,0xca,0xd9,0xed,0x52,0xea,0xf1,0x1b,0xc3,0x70,0x24,0x7a,0x0a,
    0x46,0xf6,0x60,0xe5,0x62,0x02,0x12,0x1d,0x21,0x8d,0xb5,0x05,0xa5,0x73,0x14,0xe7,0xbf,0x16,0x51,0xbc,
    0x2f,0x62,0x74,0x90,0x69,0x35,0x8b,0xe2,0x5d,0x4c,0xb5,0xcf,0x8b,0xaa,0x3f,0x60,0x22,0xa2,0x04,0xb5,
    0x2b,0xc9,0xcf,0xf9,0x8a,0xab,0xa3,0x18,0xf6,0x31,0x2f,0xab,0xab,0x34,0x18,0xea,0xc7,0x0e,0x30,0xa1,
    0x52,0x4a,0x90,0x5c,0x06,0xc8,0x78,0x1b,0x81,0x3a,0x54,0x2c,0xc4,0xcf,0x74,0x6b,0x5f,0xb3,0x11,0xf7,
    0x3a,0x39,0xb5,0x9f,0x80,0x8f,0x1c,0x17,0xb1,0xfb,0x37,0x84,0x7f,0x5c,0xf8,0x6b,0x93,0x08,0x34,0x70,
    0x2e,0xee,0x18,0x22,0xd1,0x02,0x93,0x9b,0xe0,0xb2,0x74,0x4c,0x86,0xb4,0x79,0xb9,0xda,0x25,0x84,0x99,
    0xc8,0x94,0xf3,0x9a,0x74,0x93,0x60,0x7a,0x5e,0x26,0x21,0xda,0xf6,0x67,0x63,0x24,0x40,0xe5,0x47,0xea,
    0x8c,0x5c,0x23,0x65,0x9c,0x8c,0x07,0xbb,0xea,0x62,0xd2,0xd5,0xb6,0x50,0xcb,0xbc,0x20,0xcc,0x5c,0xe5,
    0x99,0xf7,0xb7,0x13,0xd6,0xc0,0xb3,0x1b,0xeb,0x3d,0x6e,0x5a,0x9d,0x52,0x4c,0xc0,0x0f,0xe8,0xbe,0x4a,
    0xd9,0x0f,0x3c,0x43,0x37,0x9f,0x02,0xc9,0xaa,0x06,0x7a,0x83,0x4b,0xd5,0x4e,0xa2,0x9a,0x80,0x6d,0x53,
    0x3b,0x42,0x3a,0x81,0x0c,0x84,0xfe,0x42,0x25,0x8c,0x9f,0xae,0x93,0xd8,0x19,0xb5,0x8b,0xdc,0xff,0x1a,
    0x21,0x87,0x31,0x43,0xb7,0x9b,0x42,0xba,0x94,0xca,0xc2,0xba,0xc4,0xe0,0x23,0x71,0xf5,0x98,0x4e,0xc0,
    0xbc,0x1c,0x93,0xd1,0xda,0xd5,0xb4,0x8e,0x14,0x5c,0x05,0x03,0xe7,0x9f,0xc4,0xea,0x41,0xde,0x59,0xa9,
    0x87,0x74,0x39,0xcf,0x9c,0x94,0x9f,0x13,0xe4,0x5f,0x69,0xeb,0xae,0x0a,0xe2,0x17,0x35,0x1e,0x50,0x5e,
    0x21,0x6f,0x98,0x50,0x39,0xe0,0x92,0x1e,0x14,0x7c,0x4f,0x98,0x5f,0xca,0x85,0xdf,0xd1,0xfa,0xf2,0xc0,
    0x85,0xd3,0x26,0xe5,0x5c,0xe5,0x98,0x60,0x06,0x0f,0x4e,0x07,0x90,0x5c,0x51,0xe9,0x66,0xd8,0xc3,0xfa,
    0x3c,0x51,0x3c,0x99,0xb9,0x2b,0x75,0x32,0xab,0x3c,0x8c,0x0f,0x68,0xa3,0xad,0x6f,0x78,0xe8,0x59,0xe8,
    0xcf,0xb0,0xa1,0xa3,0x28,0x98,0x4d,0xff,0xba,0xc7,0x13,0x1b,0x81,0xcc,0xf0,0x91,0x60,0x64,0x81,0xba,
    0x05,0xd5,0x2d,0x63,0xcd,0x1f,0xe0,0x3a,0xaf,0xde,0x03,0xc1,0x5c,0xa5,0xb5,0xd9,0x28,0xaa,0x36,0x33,
    0x15,0x8c,0xf8,0x64,0x3c,0x2d,0x6e,0xd3,0x38,0xac,0xe8,0x86,0xbf,0xf6,0xb8,0xdd,0x17,0xdc,0x3f,0xa9,
    0x3c,0x5b,0x47,0xa0,0x21,0x66,0xb7,0x54,0xa8,0x06,0x2d,0xbb,0x28,0xa4,0x27,0xc2,0xc8,0x63,0x1e,0x8d,
    0x47,0x19,0xc7,0x96,0x80,0x5a,0xb9,0xac,0xd0,0x43,0x52,0x78,0x1a,0x2d,0xda,0xee,0xa3,0xcd,0xe3,0x92,
    0x5e,0xdb,0xdc,0x46,0x7e,0x10,0xe4,0xa4,0xb6,0x16,0xb7,0x21,0x78,0x49,0x1a,0x09,0x5a,0x55,0xdc,0xec,
    0xbd,0x34,0x67,0xd9,0xca,0xdf,0xff,0x30,0x94,0x1f,0x10,0xdd,0x60,0xcd,0x02,0xb5,0x21,0xa2,0x16,0x49,
    0x9d,0x44,0x26,0x21,0xb6,0x12,0xc2,0x1e,0x88,0xcd,0x96,0x61,0x36,0xc8,0x59,0x30,0x29,0x48,0x6f,0x46,
    0xed,0x16,0x6b,0x5b,0x37,0x25,0xe1,0xbf,0x47,0x4f,0xac,0xa4,0x5c,0x22,0x3c,0x15,0x4b,0x17,0x5d,0x53,
    0xdc,0x29,0x2c,0xbc,0x5d,0xe3,0x86,0x4d,0x7c,0xaa,0x0c,0x8e,0x6a,0xed,0x26,0x96,0xdc,0xe8,0x77,0xe2,
    0x99,0x1b,0xe4,0x27,0x5d,0xf9,0xc1,0x6e,0x90,0x31,0x58,0x21,0xb4,0x51,0x2f,0x2b,0xde,0x27,0x44,0xbd,
    0x7a,0xc2,0x24,0x20,0xed,0x5c,0x08,0xea,0x8c,0x03,0x85,0xef,0xa6,0xf9,0xc8,0x04,0x3f,0xaa,0xdb,0x6c,
    0x51,0xe1,0x1c,0x69,0x3d,0x10,0xac,0x82,0x50,0x24,0xfe,0x2f,0x43,0x20,0xb7,0xc2,0x64,0xfe,0x0d,0xff,
    0xa3,0x4e,0xa1};
static const uint8_t kFixed[] = {
    0x78,0x01,0x73,0x2c,0x2d,0xc9,0x0f,0x2e,0x49,0xcc,0xce,0x4e,0x2d,0x2a,0x51,0xe0,0x4a,0x2b,0x4a,0xcc,
    0x4d,0x55,0x28,0x4e,0x4d,0xcd,0xcc,0x4b,0x57,0xf0,0xcd,0xcf,0xcf,0x53,0x28,0x2e,0x49,0x4c,0xce,0x56,
    0xf0,0x2a,0x2d,0xc8,0x2c,0x49,0x2d,0x52,0x58,0xeb,0x88,0xa2,0xfc,0x08,0xa6,0xca,0xcc,0xe0,0xc4,0x92,
    0xd2,0xa2,0x3c,0x05,0x54,0x85,0x2f,0x30,0x15,0xea,0x61,0x55,0x08,0x71,0xc0,0x3d,0x2c,0x56,0xe3,0x51,
    0xbe,0x19,0x49,0xf9,0x4e,0x6c,0xea,0x32,0x21,0xea,0x3a,0x88,0x34,0xf6,0x06,0x44,0xb9,0x0d,0x92,0xf2,
    0x82,0x70,0x47,0xdc,0x01,0x75,0x9c,0xb0,0x91,0xde,0x28,0x1a,0x92,0x89,0xf6,0x5a,0xa0,0x20,0xd1,0x4a,
    0x71,0xc7,0x1a,0x25,0x9a,0xd2,0x50,0x15,0xfa,0x41,0x14,0xcd,0x83,0xca,0xae,0x86,0xca,0x72,0x71,0xd2,
    0xc5,0x99,0xdb,0x50,0x35,0x70,0x93,0x65,0xbe,0x0c,0xaa,0x42,0x03,0x54,0x45,0xa1,0x78,0xcc,0xcc,0x44,
    0x55,0xda,0x90,0xce,0xa5,0x41,0x9b,0x40,0xc7,0xa6,0xc9,0xa7,0x5d,0x12,0x4d,0x55,0x1c,0x4e,0xe3,0xa2,
    0xb0,0x99,0xe3,0x86,0x4b,0xb5,0xdb,0xcc,0x34,0xae,0x36,0xd4,0xd0,0x98,0x8b,0xc7,0x21,0x57,0xf8,0xff,
    0xe2,0x73,0xee,0x21,0x42,0x7e,0xfc,0xc6,0xc5,0x95,0x09,0x95,0x6d,0x41,0x95,0xf1,0xc0,0x66,0x9d,0x20,
    0xd8,0x88,0x5d,0x64,0x05,0xeb,0x56,0xac,0xaa,0xe3,0x08,0x86,0xbf,0x32,0x16,0x13,0x8f,0xa2,0xa9,0x61,
    0x44,0x55,0xb3,0x3d,0x11,0x4d,0xfe,0x10,0x57,0xfb,0xb6,0xb5,0x58,0x4d,0x3f,0xc6,0xc5,0xcd,0x87,0x64,
    0x77,0x23,0x54,0x38,0x97,0x60,0xea,0x28,0x43,0xf5,0x07,0x73,0xd4,0xa1,0x4a,0x98,0xd4,0x79,0x6c,0x05,
    0x18,0xb2,0x49,0x9e,0x30,0x95,0xe2,0x28,0x2a,0xd5,0xd3,0xa1,0x8a,0x76,0x11,0x91,0x10,0x3f,0xe1,0x76,
    0xda,0x97,0x18,0x2c,0xae,0x67,0xc4,0x67,0xda,0x3f,0x14,0xf5,0x3c,0x6f,0xd1,0xd4,0x06,0x68,0x52,0x5e,
    0x5c,0x3c,0xea,0xb4,0x83,0x2a,0xba,0x38,0x45,0x26,0x05,0x8b,0x11,0x5b,0x51,0x35,0xaf,0x40,0x4d,0x96,
    0xf9,0x5f,0xc9,0xca,0xbc,0x99,0x9d,0xc2,0x50,0x35,0x1f,0x43,0xf1,0xb9,0xd5,0x6e,0x03,0x54,0x19,0x2b,
    0xc4,0x18,0x6d,0xfe,0x74,0x78,0xc6,0xd0,0x46,0x35,0xf9,0x0c,0x71,0x0e,0x59,0x05,0xb5,0xa6,0x88,0x6b,
    0x35,0xb6,0xaa,0x4e,0xd0,0x87,0x58,0x2f,0x74,0x72,0xdd,0x84,0xaa,0x61,0x22,0x1c,0xe6,0xe7,0x77,0x42,
    0xd5,0x6a,0x40,0xd4,0xea,0xce,0x5a,0x5d,0x8a,0xcb,0x9e,0x4a,0x6c,0x06,0x3c,0x42,0x51,0x7d,0xba,0x11,
    0x6f,0x04,0xff,0xc2,0xed,0x78,0x4f,0x54,0x95,0xad,0xb3,0x71,0x7b,0x50,0x94,0xd8,0x90,0x68,0x87,0x2a,
    0xdc,0xf1,0xdd,0x92,0xac,0x12,0x48,0x03,0xaa,0xfa,0x33,0x4e,0x15,0x8e,0x1f,0xd6,0x41,0xe5,0xba,0x89,
    0x4d,0xe4,0x8f,0x9e,0x60,0x51,0x79,0x1b,0x9b,0x83,0xf6,0xae,0x20,0xab,0x52,0xaa,0xa3,0xa8,0x12,0x43,
    0x6d,0x24,0xca,0x3f,0x63,0x44,0x52,0x73,0xff,0x19,0x1e,0xb3,0x1c,0x56,0xa8,0x42,0x2d,0x94,0x43,0x95,
    0x98,0x7a,0x4e,0x8c,0x15,0x45,0x5f,0x0f,0xa6,0x1b,0x7c,0xf0,0xb9,0x39,0x13,0x53,0x3d,0x03,0x4c,0xfd,
    0x43,0xd2,0x7c,0xd7,0x8a,0xaa,0x7c,0x3a,0x89,0x05,0xd4,0x5a,0x64,0xf5,0x1a,0x1f,0x89,0x0c,0xe0,0x8a,
    0x23,0x58,0x15,0xbe,0x86,0xaa,0xf9,0x4f,0xd8,0xe2,0x57,0xb8,0xfc,0xb5,0x1a,0x35,0xe1,0xec,0xc0,0x54,
    0x57,0x52,0x8f,0xcd,0x40,0x5f,0x88,0xc2,0x1f,0x60,0x25,0x09,0x68,0x56,0x6f,0x42,0xf5,0x83,0x5a,0x32,
    0x9a,0xbc,0x1b,0xd7,0x7e,0x4c,0x97,0xfc,0x25,0x1c,0x18,0x6f,0xb0,0x7a,0x74,0xfb,0x73,0x88,0xa2,0xab,
    0xe4,0x37,0xc3,0xae,0xc7,0x63,0x55,0x18,0x83,0x3b,0x76,0x0b,0xcd,0x96,0xa0,0x18,0x73,0x3b,0x1a,0x26,
    0xc3,0x4e,0x5c,0x82,0x3a,0x8c,0xc7,0x69,0x8f,0xc0,0xea,0x76,0x2f,0x3d,0x80,0x22,0x99,0x40,0x28,0x6d,
    0x2e,0x41,0xb3,0xed,0xd7,0x77,0x98,0xcc,0x36,0x3c,0x6e,0x12,0xda,0x41,0x62,0x60,0xf1,0xcf,0xa6,0x5a,
    0xe3,0xd6,0x1f,0x96,0x7f,0xbc,0x20,0x6a,0x67,0x42,0x15,0x5d,0xe7,0x72,0xc5,0x34,0xa8,0x03,0xab,0xb5,
    0xbc,0x64,0x35,0x11,0xee,0x9c,0x85,0x28,0x55,0xc7,0xaa,0x26,0xdf,0x18,0x6c,0x5a,0x3d,0x5e,0x83,0x4e,
    0x42,0x2d,0xfe,0x81,0xd5,0xd2,0x9d,0xdb,0x70,0x85,0xc7,0x0c,0x56,0xd2,0xc2,0xed,0xce,0x1f,0xa8,0x92,
    0x66,0xd2,0xbc,0x68,0x8a,0x45,0x79,0x85,0x37,0x54,0x32,0x8d,0x88,0x9a,0xfd,0x38,0x2e,0x97,0xc5,0x10,
    0x8e,0xff,0x08,0x54,0xe3,0x2f,0xa2,0xd5,0x60,0x9b,0x90,0x4c,0xbb,0x0e,0x35,0x8d,0x07,0x67,0x48,0x84,
    0x42,0x55,0x98,0x40,0x55,0x64,0x83,0xe5,0xfe,0xd6,0x61,0x73,0x06,0xb4,0x2c,0xf8,0x8a,0xa4,0x7d,0x13,
    0x56,0xe7,0x96,0x91,0x96,0x6e,0x2a,0x28,0x6f,0x8f,0x56,0xc9,0xe2,0xa8,0x44,0x20,0xaa,0xc4,0x70,0x1b,
    0xaa,0x54,0xb6,0x1b,0xd9,0x62,0x73,0x12,0x33,0xac,0xd9,0x25,0xc2,0x0a,0xef,0x91,0xea,0x1b,0x31,0x68,
    0x8d,0xbe,0x4f,0x9d,0x6b,0x3d,0x54,0x88,0xb1,0x3e,0xec,0x30,0x8a,0x8e,0x2b,0x0d,0xc8,0xce,0x98,0x85,
    0xd7,0xf0,0xd3,0xc8,0x4a,0xd7,0xb2,0x42,0xd5,0x68,0x63,0xf1,0xce,0x34,0x98,0x39,0x6f,0x51,0x4c,0xf8,
    0x19,0xcc,0x86,0x25,0x04,0xdf,0x11,0x97,0xd9,0xf8,0x28,0x29,0xd2,0x8e,0xa0,0x2a,0x6c,0x45,0x55,0xc4,
    0x83,0xbd,0x97,0x81,0x64,0x9c,0x74,0x70,0x22,0x00,0xff,0xa3,0x4e,0xa1};
// A 7x5 16-bit RGB PNG, zlib level 9: R=(x*9000+y*700)%65536, G=(x*123+y*4567)%65536, B=(60000-x*y*1000)%65536
static const uint8_t kPng16[] = {
    0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,0x49,0x48,0x44,0x52,0x00,0x00,0x00,0x07,
    0x00,0x00,0x00,0x05,0x10,0x02,0x00,0x00,0x00,0x56,0x68,0xbd,0xcc,0x00,0x00,0x00,0xe2,0x49,0x44,0x41,
    0x54,0x78,0xda,0x01,0xd7,0x00,0x28,0xff,0x00,0x00,0x00,0x00,0x00,0xea,0x60,0x23,0x28,0x00,0x7b,0xea,
    0x60,0x46,0x50,0x00,0xf6,0xea,0x60,0x69,0x78,0x01,0x71,0xea,0x60,0x8c,0xa0,0x01,0xec,0xea,0x60,0xaf,
    0xc8,0x02,0x67,0xea,0x60,0xd2,0xf0,0x02,0xe2,0xea,0x60,0x00,0x02,0xbc,0x11,0xd7,0xea,0x60,0x25,0xe4,
    0x12,0x52,0xe6,0x78,0x49,0x0c,0x12,0xcd,0xe2,0x90,0x6c,0x34,0x13,0x48,0xde,0xa8,0x8f,0x5c,0x13,0xc3,
    0xda,0xc0,0xb2,0x84,0x14,0x3e,0xd6,0xd8,0xd5,0xac,0x14,0xb9,0xd2,0xf0,0x00,0x05,0x78,0x23,0xae,0xea,
    0x60,0x28,0xa0,0x24,0x29,0xe2,0x90,0x4b,0xc8,0x24,0xa4,0xda,0xc0,0x6e,0xf0,0x25,0x1f,0xd2,0xf0,0x92,
    0x18,0x25,0x9a,0xcb,0x20,0xb5,0x40,0x26,0x15,0xc3,0x50,0xd8,0x68,0x26,0x90,0xbb,0x80,0x00,0x08,0x34,
    0x35,0x85,0xea,0x60,0x2b,0x5c,0x36,0x00,0xde,0xa8,0x4e,0x84,0x36,0x7b,0xd2,0xf0,0x71,0xac,0x36,0xf6,
    0xc7,0x38,0x94,0xd4,0x37,0x71,0xbb,0x80,0xb7,0xfc,0x37,0xec,0xaf,0xc8,0xdb,0x24,0x38,0x67,0xa4,0x10,
    0x00,0x0a,0xf0,0x47,0x5c,0xea,0x60,0x2e,0x18,0x47,0xd7,0xda,0xc0,0x51,0x40,0x48,0x52,0xcb,0x20,0x74,
    0x68,0x48,0xcd,0xbb,0x80,0x97,0x90,0x49,0x48,0xab,0xe0,0xba,0xb8,0x49,0xc3,0x9c,0x40,0xdd,0xe0,0x4a,
    0x3e,0x8c,0xa0,0xed,0xf8,0x66,0xbd,0xa8,0x94,0xa2,0x8f,0x00,0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,
    0x42,0x60,0x82};

static std::vector<uint8_t> Gen(size_t n) {
    static const char* words[8] = {"Jupiter ", "Saturn ", "Moon ", "stack ", "frame ", "seeing ", "AutoStakkert ", "\n"};
    std::vector<uint8_t> out;
    uint32_t x = 12345;
    while (out.size() < n) {
        x = (x * 1103515245u + 12345u) & 0x7fffffffu;
        if (x % 3) { const char* w = words[x % 8]; out.insert(out.end(), w, w + std::strlen(w)); }
        else out.push_back((uint8_t)((x >> 8) & 0xff));
    }
    out.resize(n);
    return out;
}

// ── Writers for the tests: zlib with stored blocks, PNG, TIFF ──

static uint32_t Crc(const uint8_t* p, size_t n, uint32_t c = 0xFFFFFFFFu) {
    for (size_t i = 0; i < n; ++i) { c ^= p[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return c;
}
static std::vector<uint8_t> ZlibStored(const std::vector<uint8_t>& d) {
    std::vector<uint8_t> z = {0x78, 0x01};
    size_t at = 0;
    do {
        const size_t n = (std::min)((size_t)65535, d.size() - at);
        z.push_back(at + n >= d.size() ? 1 : 0);
        z.push_back((uint8_t)(n & 0xFF)); z.push_back((uint8_t)(n >> 8));
        z.push_back((uint8_t)(~n & 0xFF)); z.push_back((uint8_t)((~n >> 8) & 0xFF));
        z.insert(z.end(), d.begin() + (long)at, d.begin() + (long)(at + n));
        at += n;
    } while (at < d.size());
    const uint32_t a = ir::inflate::Adler32(d.data(), d.size());
    for (int s = 24; s >= 0; s -= 8) z.push_back((uint8_t)(a >> s));
    return z;
}
static void Be32(std::vector<uint8_t>& b, uint32_t v) { for (int s = 24; s >= 0; s -= 8) b.push_back((uint8_t)(v >> s)); }
static void Chunk(std::vector<uint8_t>& png, const char* tag, const std::vector<uint8_t>& d) {
    Be32(png, (uint32_t)d.size());
    const size_t at = png.size();
    png.insert(png.end(), tag, tag + 4);
    png.insert(png.end(), d.begin(), d.end());
    Be32(png, ~Crc(&png[at], d.size() + 4));
}
// samples: interleaved, spp per pixel; each row filtered with (y % 5).
static std::vector<uint8_t> MakePng(int w, int h, int depth, int type, int spp, const std::vector<uint32_t>& samples) {
    const int bpp = spp * depth / 8;
    const size_t stride = (size_t)w * bpp;
    std::vector<uint8_t> raw, prev(stride, 0), cur(stride);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w * spp; ++x) {
            const uint32_t v = samples[(size_t)y * w * spp + x];
            if (depth == 8) cur[(size_t)x] = (uint8_t)v;
            else { cur[(size_t)x * 2] = (uint8_t)(v >> 8); cur[(size_t)x * 2 + 1] = (uint8_t)v; }
        }
        const int f = y % 5;
        raw.push_back((uint8_t)f);
        for (size_t x = 0; x < stride; ++x) {
            const int a = x >= (size_t)bpp ? cur[x - bpp] : 0, up = prev[x], c = x >= (size_t)bpp ? prev[x - bpp] : 0;
            int pred = 0;
            if (f == 1) pred = a; else if (f == 2) pred = up; else if (f == 3) pred = (a + up) / 2;
            else if (f == 4) { const int p = a + up - c, pa = std::abs(p - a), pb = std::abs(p - up), pc = std::abs(p - c);
                               pred = (pa <= pb && pa <= pc) ? a : (pb <= pc ? up : c); }
            raw.push_back((uint8_t)(cur[x] - pred));
        }
        prev = cur;
    }
    std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A}, ih;
    Be32(ih, (uint32_t)w); Be32(ih, (uint32_t)h);
    ih.push_back((uint8_t)depth); ih.push_back((uint8_t)type); ih.push_back(0); ih.push_back(0); ih.push_back(0);
    Chunk(png, "IHDR", ih);
    Chunk(png, "IDAT", ZlibStored(raw));
    Chunk(png, "IEND", {});
    return png;
}

struct TiffSpec { bool le = true; int depth = 16; int spp = 3; bool planar = false; bool deflate = false;
                  bool predictor = false; bool isFloat = false; int rowsPerStrip = 0; };
static std::vector<uint8_t> MakeTiff(int w, int h, const TiffSpec& t, const std::vector<float>& samples) {
    const int bps = t.depth / 8;
    auto put = [&](std::vector<uint8_t>& b, uint32_t v, int n) {
        for (int i = 0; i < n; ++i) b.push_back((uint8_t)(t.le ? v >> (8 * i) : v >> (8 * (n - 1 - i))));
    };
    // Pixel data in storage order.
    std::vector<uint32_t> st;
    const size_t np = (size_t)w * h;
    for (size_t k = 0; k < np * t.spp; ++k) {
        size_t i = t.planar ? k % np : k / t.spp; int c = t.planar ? (int)(k / np) : (int)(k % t.spp);
        float v = samples[i * t.spp + c];
        if (t.predictor && !t.planar && (i % w) > 0) v = std::fmod(v - samples[(i - 1) * t.spp + c] + 65536.0f * 2, t.depth == 8 ? 256.0f : 65536.0f);
        uint32_t u;
        if (t.isFloat) std::memcpy(&u, &v, 4); else u = (uint32_t)v;
        st.push_back(u);
    }
    const int rps = t.rowsPerStrip > 0 ? t.rowsPerStrip : h;
    const int strips = t.planar ? t.spp * ((h + rps - 1) / rps) : (h + rps - 1) / rps;
    std::vector<std::vector<uint8_t>> sdata((size_t)strips);
    const size_t rowSamples = t.planar ? (size_t)w : (size_t)w * t.spp;
    for (size_t k = 0; k < st.size(); ++k) {
        const size_t row = k / rowSamples;   // planes stack rows: plane c rows are rows c*h ..
        const int sIdx = (int)(row / rps) + (t.planar ? 0 : 0);
        const int plane = t.planar ? (int)(row / h) : 0;
        const int s = t.planar ? plane * ((h + rps - 1) / rps) + (int)((row % h) / rps) : sIdx;
        put(sdata[(size_t)s], st[k], bps);
    }
    if (t.deflate) for (auto& s : sdata) s = ZlibStored(s);
    std::vector<uint8_t> b;
    b.push_back(t.le ? 'I' : 'M'); b.push_back(t.le ? 'I' : 'M');
    put(b, 42, 2);
    put(b, 0, 4);   // IFD offset, set below
    std::vector<uint32_t> offs;
    for (auto& s : sdata) { offs.push_back((uint32_t)b.size()); b.insert(b.end(), s.begin(), s.end()); if (b.size() & 1) b.push_back(0); }
    // Out-of-line arrays.
    const uint32_t bitsAt = (uint32_t)b.size();
    for (int c = 0; c < t.spp; ++c) put(b, (uint32_t)t.depth, 2);
    const uint32_t offAt = (uint32_t)b.size();
    for (uint32_t o : offs) put(b, o, 4);
    const uint32_t cntAt = (uint32_t)b.size();
    for (auto& s : sdata) put(b, (uint32_t)s.size(), 4);
    const uint32_t ifd = (uint32_t)b.size();
    for (int i = 0; i < 4; ++i) b[4 + i] = (uint8_t)(t.le ? ifd >> (8 * i) : ifd >> (8 * (3 - i)));
    struct E { uint16_t tag, type; uint32_t count, value; };
    std::vector<E> es = {
        {256, 4, 1, (uint32_t)w}, {257, 4, 1, (uint32_t)h},
        {258, 3, (uint32_t)t.spp, t.spp == 1 ? (uint32_t)t.depth : bitsAt},
        {259, 3, 1, t.deflate ? 8u : 1u}, {262, 3, 1, t.spp >= 3 ? 2u : 1u},
        {273, 4, (uint32_t)offs.size(), offs.size() == 1 ? offs[0] : offAt},
        {277, 3, 1, (uint32_t)t.spp}, {278, 4, 1, (uint32_t)rps},
        {279, 4, (uint32_t)sdata.size(), sdata.size() == 1 ? (uint32_t)sdata[0].size() : cntAt},
        {284, 3, 1, t.planar ? 2u : 1u}, {317, 3, 1, t.predictor ? 2u : 1u}, {339, 3, 1, t.isFloat ? 3u : 1u}};
    put(b, (uint32_t)es.size(), 2);
    for (const auto& e : es) {
        put(b, e.tag, 2); put(b, e.type, 2); put(b, e.count, 4);
        if (e.type == 3 && e.count == 1) { put(b, e.value, 2); put(b, 0, 2); }
        else put(b, e.value, 4);
    }
    put(b, 0, 4);
    return b;
}
static void WriteFile(const fs::path& p, const std::vector<uint8_t>& b) {
    FILE* f = std::fopen(p.string().c_str(), "wb");
    std::fwrite(b.data(), 1, b.size(), f);
    std::fclose(f);
}

// ── Synthetic stacks ────────────────────────────────────────

static double DiscScene(double x, double y) {   // scene units, centre at 0
    const double r = std::sqrt(x * x + y * y);
    if (r > 40.0) return 300.0;
    double v = 6000.0 + 1800.0 * std::sin(y * 0.45) + 900.0 * std::sin(x * 0.33 + y * 0.21)
             + 2000.0 * std::exp(-((x - 10) * (x - 10) + (y + 8) * (y + 8)) / 12.0);
    v *= 1.0 - 0.35 * (r / 40.0) * (r / 40.0);   // limb darkening
    return v;
}
static double SurfaceScene(double x, double y) {
    double v = 5000.0 + 1400.0 * std::sin(x * 0.23) * std::cos(y * 0.19) + 900.0 * std::sin(x * 0.07 + y * 0.11)
             + 700.0 * std::cos(x * 0.41 - y * 0.31) + 500.0 * std::sin(x * 0.013 + y * 0.009);
    // Craters: dark floors with sharp walls (steps, as shadowed craters are).
    for (int k = 0; k < 9; ++k) {
        const double cx = -60 + 15.0 * k, cy = -40 + 11.0 * ((k * 7) % 9), rr = 4.0 + (k % 4) * 2.5;
        const double d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy));
        if (d < rr) v -= 2500.0;
    }
    return v;
}

struct Look { double cx = 0, cy = 0; double u = 1.0; double blur = 1.0; double gain = 1.0, offset = 0.0, noise = 30.0; unsigned seed = 1; };

// w x h pixels, each u scene units, the scene's origin at pixel (cx, cy);
// area-sampled 4x4, blurred by `blur` scene units, then light and noise.
static sh::Plane Render(int w, int h, bool surface, const Look& L) {
    sh::Plane p; p.w = w; p.h = h; p.v.assign((size_t)w * h, 0.0f);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            double s = 0;
            for (int j = 0; j < 4; ++j)
                for (int i = 0; i < 4; ++i) {
                    const double sx = (x + (i + 0.5) / 4.0 - L.cx) * L.u, sy = (y + (j + 0.5) / 4.0 - L.cy) * L.u;
                    s += surface ? SurfaceScene(sx, sy) : DiscScene(sx, sy);
                }
            p.v[(size_t)y * w + x] = (float)(s / 16.0);
        }
    const double sig = L.blur / L.u;
    if (sig > 0.05) {
        const int R = (int)std::ceil(sig * 4);
        std::vector<double> k((size_t)(2 * R + 1));
        double ks = 0;
        for (int i = -R; i <= R; ++i) { k[(size_t)(i + R)] = std::exp(-0.5 * i * i / (sig * sig)); ks += k[(size_t)(i + R)]; }
        for (auto& q : k) q /= ks;
        std::vector<float> t(p.v.size());
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            double s = 0; for (int i = -R; i <= R; ++i) s += k[(size_t)(i + R)] * p.v[(size_t)y * w + std::clamp(x + i, 0, w - 1)];
            t[(size_t)y * w + x] = (float)s; }
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
            double s = 0; for (int i = -R; i <= R; ++i) s += k[(size_t)(i + R)] * t[(size_t)std::clamp(y + i, 0, h - 1) * w + x];
            p.v[(size_t)y * w + x] = (float)s; }
    }
    std::mt19937 rng(L.seed);
    std::normal_distribution<double> nz(0.0, L.noise);
    for (auto& v : p.v) v = (float)(L.gain * v + L.offset + nz(rng));
    return p;
}

// An AutoStakkert-like image: twice the grid, three planes, binned back by ToGrid.
static ir::Image AsImage(int gw, int gh, bool surface, Look L) {
    L.u *= 0.5; L.cx *= 2; L.cy *= 2; L.noise *= 2;   // 2x2 binning halves the noise again
    const sh::Plane p = Render(gw * 2, gh * 2, surface, L);
    ir::Image im; im.w = p.w; im.h = p.h; im.channels = 3; im.maxValue = 65535;
    im.px.resize(p.v.size() * 3);
    for (size_t i = 0; i < p.v.size(); ++i) im.px[i * 3] = im.px[i * 3 + 1] = im.px[i * 3 + 2] = p.v[i];
    return im;
}

static sh::Comparison Pair(bool surface, int gw, int gh, const Look& q, const Look& a) {
    const sh::Plane qs = Render(gw, gh, surface, q);
    const ir::Image im = AsImage(gw, gh, surface, a);
    sh::Plane as; double scale = 0, factor = 0; std::string err;
    if (!sh::ToGrid(im, gw * 2, gh * 2, true, as, scale, factor, err)) { std::printf("  ToGrid: %s\n", err.c_str()); return {}; }
    const std::vector<uint8_t> valid((size_t)gw * gh, 1);
    sh::Comparison c = sh::CompareLum(qs, valid, as, surface);
    if (!c.ok) std::printf("  compare: %s\n", c.error.c_str());
    return c;
}
static void Show(const char* what, const sh::Comparison& c) {
    std::printf("  %-34s hf %.3f  edges %3d  width QS %.2f AS %.2f (%.3f)  shift %.2f,%.2f ncc %.3f%s\n", what, c.hfRatio,
                c.edges, c.widthQs, c.widthAs, c.edgeRatio, c.shiftX, c.shiftY, c.ncc, c.loses ? "  LOSES" : "");
}

// A small RGGB SER of the disc with jitter and changing blur.
template <class T> static void Put(std::vector<uint8_t>& b, size_t at, T v) { std::memcpy(b.data() + at, &v, sizeof(T)); }
static void WriteSer(const std::string& path, int frames, int w, int h) {
    std::vector<uint8_t> b(178, 0);
    std::memcpy(b.data(), "LUCAM-RECORDER", 14);
    Put<int32_t>(b, 18, 8); Put<int32_t>(b, 22, 0); Put<int32_t>(b, 26, w); Put<int32_t>(b, 30, h);
    Put<int32_t>(b, 34, 16); Put<int32_t>(b, 38, frames);
    std::mt19937 rng(3);
    std::normal_distribution<double> jit(0.0, 2.0);
    for (int i = 0; i < frames; ++i) {
        Look L; L.u = 0.5; L.cx = w / 2.0 + jit(rng); L.cy = h / 2.0 + jit(rng);
        L.blur = 0.8 + 1.2 * std::fabs(std::sin(i * 0.37)); L.noise = 60; L.seed = 100 + (unsigned)i;
        const sh::Plane p = Render(w, h, false, L);
        for (float v : p.v) { const uint16_t o = (uint16_t)std::clamp(v, 0.0f, 65535.0f); const size_t at = b.size(); b.resize(at + 2); std::memcpy(&b[at], &o, 2); }
    }
    FILE* f = std::fopen(path.c_str(), "wb");
    std::fwrite(b.data(), 1, b.size(), f);
    std::fclose(f);
}
// The QUICK STACK of that SER at recording scale, as a 16-bit RGB TIFF:
// what an AutoStakkert that stacked exactly like QUICK STACK would write.
static std::vector<uint8_t> UpsampledTiff(const quickstack::Result& r) {
    const int w = r.sw * 2, h = r.sh * 2;
    std::vector<float> s((size_t)w * h * 3);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) for (int c = 0; c < 3; ++c)
        s[((size_t)y * w + x) * 3 + c] = std::round(std::clamp(r.stack[((size_t)(y / 2) * r.sw + x / 2) * 3 + c], 0.0f, 65535.0f));
    TiffSpec t;
    return MakeTiff(w, h, t, s);
}

static int Body();
int main() {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try { return Body(); }
    catch (const std::exception& e) { std::printf("  FAIL exception: %s\n", e.what()); return 1; }
}

static int Body() {
    std::printf("\n=== 183.3 stacking harness ===\n");
    const fs::path dir = fs::temp_directory_path() / "rc_stack_harness";
    fs::remove_all(dir);
    fs::create_directories(dir);

    // 1. Deflate.
    {
        const auto want = Gen(5000);
        std::vector<uint8_t> out;
        CHECK(ir::inflate::Zlib(kDyn, sizeof kDyn, out) && out == want);
        CHECK(ir::inflate::Zlib(kFixed, sizeof kFixed, out) && out == want);
        const auto st = ZlibStored(Gen(70000));   // two stored blocks
        CHECK(ir::inflate::Zlib(st.data(), st.size(), out) && out == Gen(70000));
        std::vector<uint8_t> bad(kDyn, kDyn + sizeof kDyn);
        bad.back() ^= 1;                              // the checksum
        CHECK(!ir::inflate::Zlib(bad.data(), bad.size(), out));
        bad.assign(kDyn, kDyn + sizeof kDyn / 2);     // cut short
        CHECK(!ir::inflate::Zlib(bad.data(), bad.size(), out));
        std::printf("  deflate: dynamic, fixed and stored blocks read; bad checksum and short stream refused\n");
    }

    // 2. PNG.
    {
        ir::Image im; std::string err;
        std::vector<uint8_t> b(kPng16, kPng16 + sizeof kPng16);
        CHECK(ir::ReadPng(b, im, err));
        CHECK(im.w == 7 && im.h == 5 && im.channels == 3 && im.maxValue == 65535.0f);
        bool same = true;
        for (int y = 0; y < 5; ++y) for (int x = 0; x < 7; ++x) {
            const float* p = &im.px[((size_t)y * 7 + x) * 3];
            same = same && p[0] == (float)((x * 9000 + y * 700) % 65536) && p[1] == (float)((x * 123 + y * 4567) % 65536)
                        && p[2] == (float)(((60000 - x * y * 1000) % 65536 + 65536) % 65536);
        }
        CHECK(same);
        // Every filter, 8 and 16 bits, grey, grey+alpha, RGB, RGBA.
        const int types[4] = {0, 4, 2, 6}, spps[4] = {1, 2, 3, 4};
        int ok = 0;
        for (int depth : {8, 16})
            for (int t = 0; t < 4; ++t) {
                const int w = 13, h = 11, spp = spps[t];
                std::vector<uint32_t> s((size_t)w * h * spp);
                for (size_t i = 0; i < s.size(); ++i) s[i] = (uint32_t)(((uint32_t)i * 2654435761u) >> (depth == 8 ? 24 : 16));
                ir::Image p;
                if (!ir::ReadPng(MakePng(w, h, depth, types[t], spp, s), p, err)) { std::printf("  png: %s\n", err.c_str()); continue; }
                const int keep = spp >= 3 ? 3 : 1;
                bool eq = p.channels == keep;
                for (size_t i = 0; eq && i < (size_t)w * h; ++i)
                    for (int c = 0; c < keep; ++c) eq = eq && p.px[i * keep + c] == (float)s[i * spp + c];
                ok += eq;
            }
        CHECK(ok == 8);
        std::vector<uint32_t> pal(9, 1);
        CHECK(!ir::ReadPng(MakePng(3, 3, 8, 3, 1, pal), im, err) && err.find("colour type 3") != std::string::npos);
        std::printf("  png: zlib-compressed 16-bit RGB, and filters 0-4 in %d of 8 layouts; palette refused\n", ok);
    }

    // 3. TIFF.
    {
        const int w = 21, h = 9;
        int ok = 0, n = 0;
        auto trial = [&](TiffSpec t) {
            ++n;
            std::vector<float> s((size_t)w * h * t.spp);
            for (size_t i = 0; i < s.size(); ++i)
                s[i] = t.isFloat ? (float)i / 1000.0f : (float)((i * 40503u) % (t.depth == 8 ? 256u : 65536u));
            ir::Image im; std::string err;
            if (!ir::ReadTiff(MakeTiff(w, h, t, s), im, err)) { std::printf("  tiff %d: %s\n", n, err.c_str()); return; }
            const int keep = t.spp >= 3 ? 3 : 1;
            bool eq = im.w == w && im.h == h && im.channels == keep;
            for (size_t i = 0; eq && i < (size_t)w * h; ++i)
                for (int c = 0; c < keep; ++c) eq = eq && im.px[i * keep + c] == s[i * t.spp + c];
            if (!eq) std::printf("  tiff %d: wrong pixels\n", n);
            ok += eq;
        };
        TiffSpec t;
        trial(t);                                                   // II, 16-bit RGB, one strip
        t.le = false; t.rowsPerStrip = 2; trial(t);                 // MM, five strips
        t = TiffSpec(); t.depth = 8; t.spp = 1; t.rowsPerStrip = 4; trial(t);   // 8-bit grey
        t = TiffSpec(); t.planar = true; t.rowsPerStrip = 3; trial(t);           // planar
        t = TiffSpec(); t.deflate = true; t.predictor = true; trial(t);          // Deflate + predictor
        t = TiffSpec(); t.spp = 4; t.le = false; trial(t);                       // RGBA
        t = TiffSpec(); t.depth = 32; t.isFloat = true; trial(t);                // float
        CHECK(ok == n);
        std::vector<uint8_t> lzw = MakeTiff(w, h, TiffSpec(), std::vector<float>((size_t)w * h * 3, 1.0f));
        // Compression tag (259) value patched to 5, LZW.
        for (size_t i = 0; i + 12 < lzw.size(); ++i)
            if (lzw[i] == 0x03 && lzw[i + 1] == 0x01 && lzw[i + 2] == 3 && lzw[i + 3] == 0 && lzw[i + 4] == 1) { lzw[i + 8] = 5; break; }
        ir::Image im; std::string err;
        CHECK(!ir::ReadTiff(lzw, im, err) && err.find("compression 5") != std::string::npos);
        std::printf("  tiff: %d of %d layouts read; LZW refused with its reason\n", ok, n);
    }

    // 4. FITS from the app's own writer.
    {
        const int w = 19, h = 7;
        std::vector<uint16_t> s((size_t)w * h * 3);
        for (size_t i = 0; i < s.size(); ++i) s[i] = (uint16_t)((i * 977u) % 65536u);
        const auto f = livestack::RgbFits16(s, w, h, 10, false, "test");
        ir::Image im; std::string err;
        CHECK(ir::ReadFits(f, im, err));
        bool eq = im.w == w && im.h == h && im.channels == 3;
        for (size_t i = 0; eq && i < s.size(); ++i) eq = im.px[i] == (float)s[i];
        CHECK(eq);
        const fs::path p = dir / "x.fits";
        WriteFile(p, f);
        ir::Image im2;
        CHECK(ir::Read(p.string(), im2, err) && im2.format == "FITS" && im2.px == im.px);
        std::printf("  fits: the app's 16-bit RGB cube read back exactly\n");
    }

    // 5. The comparison on synthetic stacks (grid 192x144, disc radius 40).
    const int gw = 192, gh = 144;
    double widthAt[3] = {};
    {
        Look q; q.cx = gw / 2.0; q.cy = gh / 2.0; q.blur = 1.2; q.noise = 30; q.seed = 1;
        Look a = q; a.cx += 3.4; a.cy -= 2.7; a.gain = 0.6; a.offset = 800; a.seed = 2;
        auto c = Pair(false, gw, gh, q, a);
        Show("disc, same blur, moved and dimmer", c);
        CHECK(c.ok && !c.surface);
        CHECK(std::fabs(c.shiftX + 3.4) < 0.1 && std::fabs(c.shiftY - 2.7) < 0.1);
        CHECK(std::fabs(c.gain - 0.6) < 0.02);
        CHECK(c.hfRatio > 0.85 && c.hfRatio < 1.15);
        CHECK(c.edges >= 10 && c.edgeRatio > 0.93 && c.edgeRatio < 1.07);
        CHECK(!c.loses);

        Look qb = q; qb.blur = 1.8;
        Look as = a; as.blur = 1.0;
        c = Pair(false, gw, gh, qb, as);
        Show("disc, AS sharper", c);
        CHECK(c.ok && c.loses && c.hfRatio < 0.8 && c.edgeRatio < 0.9);

        Look qs2 = q; qs2.blur = 1.0;
        Look ab = a; ab.blur = 1.8;
        c = Pair(false, gw, gh, qs2, ab);
        Show("disc, AS blurrier", c);
        CHECK(c.ok && !c.loses && c.hfRatio > 1.2 && c.edgeRatio > 1.1);

        Look an = a; an.noise = 90;   // three times the noise, same blur
        c = Pair(false, gw, gh, q, an);
        Show("disc, AS three times as noisy", c);
        CHECK(c.ok && c.hfRatio > 0.8 && c.hfRatio < 1.25 && !c.loses);
        CHECK(c.noiseAs > 2.0 * c.noiseQs);

        // Wider edges as the blur grows, read the same in both.
        int k = 0;
        for (double bl : {0.8, 1.3, 1.9}) {
            Look x = q; x.blur = bl; Look y = a; y.blur = bl;
            c = Pair(false, gw, gh, x, y);
            widthAt[k++] = c.widthQs;
        }
        CHECK(widthAt[0] < widthAt[1] && widthAt[1] < widthAt[2]);
        std::printf("  edge width QS at blur 0.8, 1.3, 1.9: %.2f, %.2f, %.2f px\n", widthAt[0], widthAt[1], widthAt[2]);
    }
    {
        Look q; q.cx = gw / 2.0; q.cy = gh / 2.0; q.blur = 1.0; q.noise = 30; q.seed = 3;
        Look a = q; a.cx += 17.3; a.cy -= 11.6; a.gain = 1.7; a.offset = -2000; a.seed = 4;
        auto c = Pair(true, gw, gh, q, a);
        Show("surface, moved 17.3, -11.6 px", c);
        CHECK(c.ok && c.surface);
        CHECK(std::fabs(c.shiftX + 17.3) < 0.15 && std::fabs(c.shiftY - 11.6) < 0.15);
        CHECK(c.hfRatio > 0.85 && c.hfRatio < 1.15 && c.edgeRatio > 0.93 && c.edgeRatio < 1.07 && !c.loses);
        Look as = a; as.blur = 0.6; Look qb = q; qb.blur = 1.4;
        c = Pair(true, gw, gh, qb, as);
        Show("surface, AS sharper", c);
        CHECK(c.ok && c.loses && c.hfRatio < 0.8 && c.edges >= 10 && c.edgeRatio < 0.9);
    }
    {
        // Not the same recording: a disc against a surface.
        Look q; q.cx = gw / 2.0; q.cy = gh / 2.0;
        const sh::Plane qs = Render(gw, gh, true, q);
        Look a = q; a.seed = 9;
        const sh::Plane other = Render(gw, gh, false, a);
        const sh::Comparison c = sh::CompareLum(qs, std::vector<uint8_t>((size_t)gw * gh, 1), other, true);
        CHECK(!c.ok && !c.error.empty());
        std::printf("  a different scene refused: %s\n", c.error.c_str());
    }
    {
        // Scales: 1.5x drizzle is averaged by 3 on a colour grid; an odd size is refused.
        ir::Image im; im.w = 960; im.h = 720; im.channels = 1; im.px.assign((size_t)960 * 720, 1.0f);
        sh::Plane p; double s = 0, f = 0; std::string err;
        CHECK(sh::ToGrid(im, 640, 480, true, p, s, f, err) && s == 1.5 && f == 3.0 && p.w == 320 && p.h == 240);
        CHECK(sh::ToGrid(im, 960, 720, false, p, s, f, err) && s == 1.0 && f == 1.0 && p.w == 960);
        im.w = 1100; im.px.assign((size_t)1100 * 720, 1.0f);
        CHECK(!sh::ToGrid(im, 640, 480, true, p, s, f, err));
    }

    // 6. Finding AutoStakkert's output.
    {
        const fs::path ser = dir / "night.ser";
        WriteFile(ser, {0});
        fs::create_directories(dir / "night_AS" / "AS_P20");
        fs::create_directories(dir / "night_AS" / "AS_P50");
        fs::create_directories(dir / "night_AS" / "notes");
        WriteFile(dir / "night_AS" / "AS_P20" / "night_lapl4_ap120.tif", {0});
        WriteFile(dir / "night_AS" / "AS_P20" / "night_lapl4_ap120_conv.tif", {0});
        WriteFile(dir / "night_AS" / "AS_P20" / "night.as3", {0});
        WriteFile(dir / "night_AS" / "AS_P50" / "night_lapl4_ap120.png", {0});
        auto f = sh::FindAsOutputs(ser.string(), 25);
        CHECK(f.size() == 2 && f[0].percent == 20 && f[0].path.find("_conv") == std::string::npos && f[1].percent == 50);
        f = sh::FindAsOutputs(ser.string(), 45);
        CHECK(!f.empty() && f[0].percent == 50);
        CHECK(sh::FindAsOutputs((dir / "none.ser").string()).empty());
        std::printf("  AS_P20 picked for 25%%, AS_P50 for 45%%; sharpened and session files left out\n");
    }

    // 7. The tools, end to end, on a small SER.
    {
        const fs::path sub = dir / "captures" / "2026-11-24";
        fs::create_directories(sub);
        const std::string name = sh::FixedSet()[1].file;   // a Saturn name from the fixed set
        const std::string ser = (sub / name).string();
        WriteSer(ser, 48, 192, 144);
        quickstack::Options qo; qo.percent = 25;
        const auto r = quickstack::Run(ser, qo);
        CHECK(r.ok && r.sw == 96);
        const fs::path asTif = dir / "as_like.tif";
        WriteFile(asTif, UpsampledTiff(r));

        tools::ToolOut o;
        int rc = tools::RunStackCompare({ser, "--as", asTif.string(), "--percent", "25"}, o);
        std::printf("%s", o.text.c_str());
        CHECK(rc == 0);
        CHECK(o.text.find("QUICK STACK holds") != std::string::npos);
        CHECK(fs::exists(quickstack::BaseOf(ser) + "_harness.txt") && fs::exists(quickstack::BaseOf(ser) + "_harness.ppm"));

        // The set: AutoStakkert "run" by a stand-in that writes its output.
        int ran = 0;
        tools::AutoStakkertHook() = [&](const std::string& s, std::string& err) {
            ++ran;
            const fs::path out = fs::path(quickstack::BaseOf(s) + "_AS") / "AS_P25";
            fs::create_directories(out);
            std::error_code ec;
            fs::copy_file(asTif, out / "stack_lapl4_ap50.tif", fs::copy_options::overwrite_existing, ec);
            if (ec) { err = ec.message(); return false; }
            return true;
        };
        o = tools::ToolOut();
        rc = tools::RunStackHarness({(dir / "captures").string()}, o);
        std::printf("%s", o.text.c_str());
        CHECK(rc == 0 && ran == 1);
        CHECK(o.text.find("(run now)") != std::string::npos);
        CHECK(o.text.find("not found under the folders given") != std::string::npos);
        CHECK(o.text.find("Gate G1: not decided, 1 recording compared") != std::string::npos);
        int csvs = 0;
        for (const auto& e : fs::directory_iterator(dir / "captures"))
            if (e.path().filename().string().rfind("stack-harness-", 0) == 0) {
                ++csvs;
                std::ifstream f(e.path());
                std::string head, line; std::getline(f, head);
                int rows = 0, compared = 0;
                while (std::getline(f, line)) { ++rows; compared += line.find(",1,0.") != std::string::npos || line.find(",1,1.") != std::string::npos; }
                CHECK(rows == 5 && compared == 1);
            }
        CHECK(csvs == 1);
        // A second run finds AutoStakkert's output and does not run it again.
        o = tools::ToolOut();
        rc = tools::RunStackHarness({(dir / "captures").string(), "--only", "Saturn_20261123_204423", "--no-files"}, o);
        CHECK(rc == 0 && ran == 1 && o.text.find("(run now)") == std::string::npos);
        // Phase 196.2: the clips kept beside telemetry.db, found by name, the
        // target read from the samples.txt beside each; other files ignored.
        {
            CHECK(sh::ClipStem("Saturn_0001_clip300.ser") == "Saturn_0001");
            CHECK(sh::ClipStem("Moon_0002_CLIP120.SER") == "Moon_0002");
            CHECK(sh::ClipStem("Saturn_0001_clip.ser").empty() && sh::ClipStem("Saturn_0001_clip3x.ser").empty());
            CHECK(sh::ClipStem("Saturn_0001.ser").empty() && sh::ClipStem("_clip300.ser").empty());
            const fs::path night = dir / "samples" / "2026-12-17";
            const fs::path a = night / "Saturn_0001", b = night / "Jupiter_0002";
            fs::create_directories(a); fs::create_directories(b);
            fs::copy_file(ser, a / "Saturn_0001_clip300.ser");
            std::ofstream(a / "Saturn_0001_samples.txt") << "# RadukCapture phase 196.2 pixel samples\ntarget = Saturn\r\n";
            fs::copy_file(ser, b / "Jupiter_0002_clip300.ser");   // no samples.txt
            WriteFile(b / "Jupiter_0002_best1.fits", {0});
            const auto clips = sh::FindSampleClips((dir / "samples").string());
            CHECK(clips.size() == 2);
            CHECK(clips.size() == 2 && clips[0].target == "(not known)" && clips[1].target == "Saturn");
            const int before = ran;
            o = tools::ToolOut();
            rc = tools::RunStackHarness({"--samples", (dir / "samples").string(), "--no-files"}, o);
            std::printf("%s", o.text.c_str());
            CHECK(rc == 0 && ran == before + 2);
            CHECK(o.text.find("fixed test set") == std::string::npos);
            CHECK(o.text.find("Pixel sample clips: 2 of 2 compared") != std::string::npos);
            o = tools::ToolOut();
            rc = tools::RunStackHarness({"--samples", (dir / "samples").string(), "--only", "Saturn_0001"}, o);
            CHECK(rc == 0 && ran == before + 2);   // AutoStakkert's output found, not run again
            CHECK(o.text.find("Pixel sample clips: 1 of 1 compared") != std::string::npos);
            int csvs = 0;
            for (const auto& e : fs::directory_iterator(dir / "samples"))
                csvs += e.path().filename().string().rfind("stack-harness-", 0) == 0;
            CHECK(csvs == 1);
            o = tools::ToolOut();
            CHECK(tools::RunStackHarness({"--samples"}, o) == 2);
            o = tools::ToolOut();
            CHECK(tools::RunStackHarness({"--samples", (dir / "none").string(), "--no-files"}, o) == 1);
            CHECK(o.text.find("Pixel sample clips: none found.") != std::string::npos);
        }
        tools::AutoStakkertHook() = nullptr;
        o = tools::ToolOut();
        CHECK(tools::RunStackHarness({}, o) == 2);
        o = tools::ToolOut();
        CHECK(tools::RunStackCompare({(dir / "none.ser").string(), "--no-files"}, o) == 1);
    }

    {
        std::vector<sh::RunRow> rows(3);
        for (auto& r : rows) { r.cmp.ok = true; r.cmp.loses = true; }
        rows[2].cmp.loses = false;
        CHECK(sh::GateText(rows).find("loses on 2 of 3") != std::string::npos);
        rows[1].cmp.loses = false;
        CHECK(sh::GateText(rows).find("holds on 2 of 3") != std::string::npos);
    }

    std::error_code ec;
    fs::remove_all(dir, ec);
    std::printf(g_fail ? "\n%d FAILED\n" : "\nall passed\n", g_fail);
    return g_fail ? 1 : 0;
}
