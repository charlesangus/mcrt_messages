// Copyright 2023-2024 DreamWorks Animation LLC
// SPDX-License-Identifier: Apache-2.0

#include "DeepFrame.h"

#include <message_api/MessageFormatError.h>

#include <algorithm>
#include <limits>
#include <string>

namespace mcrt {

ARRAS_CONTENT_IMPL(DeepFrame);

namespace {

void
writeWindow(arras4::api::DataOutStream& out, const DeepFrame::Window& w)
{
    out << w.mMinX << w.mMinY << w.mMaxX << w.mMaxY;
}

void
readWindow(arras4::api::DataInStream& in, DeepFrame::Window& w)
{
    in >> w.mMinX >> w.mMinY >> w.mMaxX >> w.mMaxY;
}

void
readRaw(arras4::api::DataInStream& in, void* buf, size_t len)
{
    if (len && in.read(buf, len) != len) {
        throw arras4::api::MessageFormatError("DeepFrame: truncated payload");
    }
}

[[noreturn]] void
reject(const char* why)
{
    throw arras4::api::MessageFormatError(std::string("DeepFrame: ") + why);
}

uint64_t
checkedAdd(uint64_t a, uint64_t b)
{
    uint64_t r;
    if (__builtin_add_overflow(a, b, &r)) {
        reject("sample count overflows");
    }
    return r;
}

uint64_t
checkedMul(uint64_t a, uint64_t b)
{
    uint64_t r;
    if (__builtin_mul_overflow(a, b, &r)) {
        reject("sample count overflows");
    }
    return r;
}

// The stream cannot tell how many payload bytes remain, so a wire count is trusted only as far as its bytes
// arrive: the array grows a chunk at a time, at most doubling, and a truncated payload throws before a lying
// count can allocate much more than was actually received.
template <typename T>
void
readArray(arras4::api::DataInStream& in, std::vector<T>& v, uint64_t count)
{
    constexpr uint64_t kChunk = (uint64_t(1) << 20) / sizeof(T);
    if (count > std::numeric_limits<size_t>::max() / sizeof(T)) {
        reject("array too large");
    }
    v.clear();
    uint64_t have = 0;
    while (have < count) {
        const uint64_t step = std::min(count - have, std::max(kChunk, have));
        v.resize(size_t(have + step));
        readRaw(in, v.data() + have, size_t(step) * sizeof(T));
        have += step;
    }
}

} // namespace

DeepFrame::~DeepFrame()
{
}

uint64_t
DeepFrame::bandSampleCount() const
{
    uint64_t total = 0;
    for (uint32_t c : mCounts) {
        total += c;
    }
    return total;
}

void
DeepFrame::serialize(arras4::api::DataOutStream& out) const
{
    out << mFrameId << mWidth << mHeight;
    writeWindow(out, mAperture);
    writeWindow(out, mRegion);
    out << static_cast<uint32_t>(mChannelNames.size());
    for (const std::string& name : mChannelNames) {
        out << name;
    }
    out << mBandIndex << mBandCount << mRowBegin << mRowEnd;
    out.write(mCounts.data(), mCounts.size() * sizeof(uint32_t));
    out << static_cast<uint64_t>(mSamples.size());
    out.write(mSamples.data(), mSamples.size() * sizeof(float));
}

void
DeepFrame::deserialize(arras4::api::DataInStream& in, unsigned)
{
    in >> mFrameId >> mWidth >> mHeight;
    if (mWidth > kMaxDimension || mHeight > kMaxDimension) {
        reject("frame size exceeds the protocol limit");
    }
    readWindow(in, mAperture);
    readWindow(in, mRegion);

    uint32_t nameCount = 0;
    in >> nameCount;
    if (nameCount > kMaxChannels) {
        reject("too many channels");
    }
    mChannelNames.assign(nameCount, std::string());
    for (std::string& name : mChannelNames) {
        uint32_t length = 0;
        in >> length;
        if (length > kMaxChannelNameLength) {
            reject("channel name too long");
        }
        name.resize(length);
        readRaw(in, &name[0], length);
    }

    in >> mBandIndex >> mBandCount >> mRowBegin >> mRowEnd;
    if (mBandCount == 0) {
        if (mBandIndex != 0 || mRowBegin != 0 || mRowEnd != 0) {
            reject("a frame without deep carries rows");
        }
    } else if (mWidth == 0 || mBandCount > mHeight || mBandIndex >= mBandCount || mRowBegin >= mRowEnd ||
               mRowEnd > mHeight) {
        reject("band lies outside the frame");
    }

    readArray(in, mCounts, bandPixelCount());

    uint64_t samples = 0;
    for (uint32_t c : mCounts) {
        samples = checkedAdd(samples, c);
    }
    const uint64_t expectedFloats = checkedMul(samples, mChannelNames.size());

    uint64_t sampleFloats = 0;
    in >> sampleFloats;
    if (sampleFloats != expectedFloats) {
        reject("sample data does not match the counts");
    }
    readArray(in, mSamples, sampleFloats);
}

size_t
DeepFrame::serializedLength() const
{
    size_t len = 3 * sizeof(uint32_t) + 8 * sizeof(int32_t) + sizeof(uint32_t);
    for (const std::string& name : mChannelNames) {
        len += sizeof(uint32_t) + name.size();
    }
    len += 4 * sizeof(uint32_t);
    len += mCounts.size() * sizeof(uint32_t);
    len += sizeof(uint64_t) + mSamples.size() * sizeof(float);
    return len;
}

} // namespace mcrt
