// Copyright 2023-2024 DreamWorks Animation LLC
// SPDX-License-Identifier: Apache-2.0

#ifndef MCRT_MESSAGES_DEEP_FRAME_H
#define MCRT_MESSAGES_DEEP_FRAME_H

#include <message_api/ContentMacros.h>

#include <cstdint>
#include <string>
#include <vector>

namespace mcrt {

// One band of rows of a final frame's resolved deep buffer.
//
// A frame is sent as bandCount bands, bandIndex 0 first, each covering film rows [rowBegin, rowEnd) of a
// width x height frame, row 0 at the bottom. counts holds one sample count per pixel of the band, row by row
// with x increasing. samples holds the band's samples pixel by pixel, nearest first, each sample as
// channelNames.size() floats in channelNames' order. A frame with no deep buffer is one message with
// bandCount 0 and no rows.
class DeepFrame : public arras4::api::ObjectContent
{
public:
    ARRAS_CONTENT_CLASS(DeepFrame, "c48416c2-f35f-428d-b207-b765d077fd7e", 0);
    ~DeepFrame();

    void serialize(arras4::api::DataOutStream& to) const override;
    void deserialize(arras4::api::DataInStream& from, unsigned version) override;
    size_t serializedLength() const override;

    // Inclusive bounds, as BaseFrame's viewports.
    struct Window {
        int32_t mMinX = 0;
        int32_t mMinY = 0;
        int32_t mMaxX = 0;
        int32_t mMaxY = 0;
    };

    // Protocol limits a received message must keep within.
    static constexpr uint32_t kMaxChannels = 64;
    static constexpr uint32_t kMaxChannelNameLength = 256;
    static constexpr uint32_t kMaxDimension = 1u << 16;

    uint32_t bandRowCount() const { return mRowEnd - mRowBegin; }
    uint64_t bandPixelCount() const { return uint64_t(mWidth) * bandRowCount(); }
    uint64_t bandSampleCount() const;

    // The ProgressiveFrame frame id of the FINISHED frame this deep buffer belongs to.
    uint32_t mFrameId = 0;
    uint32_t mWidth = 0;
    uint32_t mHeight = 0;
    Window mAperture;
    Window mRegion;
    std::vector<std::string> mChannelNames;
    uint32_t mBandIndex = 0;
    uint32_t mBandCount = 0;
    uint32_t mRowBegin = 0;
    uint32_t mRowEnd = 0;
    std::vector<uint32_t> mCounts;
    std::vector<float> mSamples;
};

} // namespace mcrt

#endif
