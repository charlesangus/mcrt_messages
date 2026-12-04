// Copyright 2023-2024 DreamWorks Animation LLC
// SPDX-License-Identifier: Apache-2.0

#include "DeepFrame.h"

#include <message_api/MessageFormatError.h>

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
    readWindow(in, mAperture);
    readWindow(in, mRegion);
    uint32_t nameCount = 0;
    in >> nameCount;
    mChannelNames.resize(nameCount);
    for (std::string& name : mChannelNames) {
        in >> name;
    }
    in >> mBandIndex >> mBandCount >> mRowBegin >> mRowEnd;
    if (mRowBegin > mRowEnd || mRowEnd > mHeight) {
        throw arras4::api::MessageFormatError("DeepFrame: band rows lie outside the frame");
    }

    mCounts.resize(bandPixelCount());
    readRaw(in, mCounts.data(), mCounts.size() * sizeof(uint32_t));

    uint64_t sampleFloats = 0;
    in >> sampleFloats;
    if (sampleFloats != bandSampleCount() * mChannelNames.size()) {
        throw arras4::api::MessageFormatError("DeepFrame: sample data does not match the counts");
    }
    mSamples.resize(sampleFloats);
    readRaw(in, mSamples.data(), mSamples.size() * sizeof(float));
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
