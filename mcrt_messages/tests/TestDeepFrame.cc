// Copyright 2023-2024 DreamWorks Animation LLC
// SPDX-License-Identifier: Apache-2.0

#include <mcrt_messages/DeepFrame.h>

#include <message_api/MessageFormatError.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {

using namespace arras4::api;

class BufferOut : public DataOutStream
{
public:
    std::vector<unsigned char> mBytes;

    size_t write(const void* buf, size_t len) override
    {
        const unsigned char* p = static_cast<const unsigned char*>(buf);
        mBytes.insert(mBytes.end(), p, p + len);
        return len;
    }
    size_t fill(unsigned char byte, size_t count) override
    {
        mBytes.insert(mBytes.end(), count, byte);
        return count;
    }
    void flush() override {}
    size_t bytesWritten() const override { return mBytes.size(); }

    size_t write(bool v) override { return write(&v, sizeof(v)); }
    size_t write(int8_t v) override { return write(&v, sizeof(v)); }
    size_t write(int16_t v) override { return write(&v, sizeof(v)); }
    size_t write(int32_t v) override { return write(&v, sizeof(v)); }
    size_t write(int64_t v) override { return write(&v, sizeof(v)); }
    size_t write(uint8_t v) override { return write(&v, sizeof(v)); }
    size_t write(uint16_t v) override { return write(&v, sizeof(v)); }
    size_t write(uint32_t v) override { return write(&v, sizeof(v)); }
    size_t write(uint64_t v) override { return write(&v, sizeof(v)); }
    size_t write(float v) override { return write(&v, sizeof(v)); }
    size_t write(double v) override { return write(&v, sizeof(v)); }
    size_t write(const std::string& s) override
    {
        const uint32_t len = uint32_t(s.size());
        return write(len) + write(s.data(), s.size());
    }
    size_t writeLongString(const std::string& s) override
    {
        const uint64_t len = s.size();
        return write(len) + write(s.data(), s.size());
    }
    size_t write(const UUID&) override { throw std::logic_error("unused"); }
    size_t write(const ArrasTime&) override { throw std::logic_error("unused"); }
    size_t write(const Address&) override { throw std::logic_error("unused"); }
};

class BufferIn : public DataInStream
{
public:
    BufferIn(const std::vector<unsigned char>& bytes, size_t size) : mBytes(bytes), mSize(size) {}

    size_t read(void* buf, size_t len) override
    {
        if (mPos + len > mSize) {
            throw MessageFormatError("read past the end of the buffer");
        }
        std::memcpy(buf, mBytes.data() + mPos, len);
        mPos += len;
        return len;
    }
    size_t skip(size_t len) override
    {
        mPos += len;
        return len;
    }
    size_t bytesRead() const override { return mPos; }

    size_t read(bool& v) override { return read(&v, sizeof(v)); }
    size_t read(int8_t& v) override { return read(&v, sizeof(v)); }
    size_t read(int16_t& v) override { return read(&v, sizeof(v)); }
    size_t read(int32_t& v) override { return read(&v, sizeof(v)); }
    size_t read(int64_t& v) override { return read(&v, sizeof(v)); }
    size_t read(uint8_t& v) override { return read(&v, sizeof(v)); }
    size_t read(uint16_t& v) override { return read(&v, sizeof(v)); }
    size_t read(uint32_t& v) override { return read(&v, sizeof(v)); }
    size_t read(uint64_t& v) override { return read(&v, sizeof(v)); }
    size_t read(float& v) override { return read(&v, sizeof(v)); }
    size_t read(double& v) override { return read(&v, sizeof(v)); }
    size_t read(std::string& s) override
    {
        uint32_t len = 0;
        read(len);
        s.resize(len);
        return sizeof(len) + read(&s[0], len);
    }
    size_t readLongString(std::string& s) override
    {
        uint64_t len = 0;
        read(len);
        s.resize(len);
        return sizeof(len) + read(&s[0], len);
    }
    size_t read(UUID&) override { throw std::logic_error("unused"); }
    size_t read(ArrasTime&) override { throw std::logic_error("unused"); }
    size_t read(Address&) override { throw std::logic_error("unused"); }

private:
    const std::vector<unsigned char>& mBytes;
    size_t mSize;
    size_t mPos = 0;
};

int gFailures = 0;

void
check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s\n", what);
        ++gFailures;
    }
}

// A whole frame whose floats include values a lossy path would change: -0, a denormal, infinities and a NaN
// with a payload.
struct Frame {
    uint32_t width = 7;
    uint32_t height = 5;
    std::vector<std::string> channels{"Z", "ZBack", "A", "R", "G", "B"};
    std::vector<uint32_t> counts;
    std::vector<float> samples;
};

float
bitsToFloat(uint32_t bits)
{
    float f;
    std::memcpy(&f, &bits, sizeof(f));
    return f;
}

Frame
makeFrame()
{
    Frame f;
    const float special[] = {-0.0f, std::numeric_limits<float>::denorm_min(), std::numeric_limits<float>::infinity(),
                             -std::numeric_limits<float>::infinity(), bitsToFloat(0x7fc01234u), 1.0f / 3.0f};
    uint32_t seed = 12345u;
    size_t next = 0;
    for (uint32_t i = 0; i < f.width * f.height; ++i) {
        seed = seed * 1664525u + 1013904223u;
        const uint32_t n = (i % 4 == 0) ? 0 : (seed >> 28);
        f.counts.push_back(n);
        for (uint32_t s = 0; s < n * f.channels.size(); ++s) {
            seed = seed * 1664525u + 1013904223u;
            f.samples.push_back((next++ % 9 == 0) ? special[seed % 6] : bitsToFloat(seed & 0xbf7fffffu));
        }
    }
    return f;
}

bool
sameBits(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
}

void
testThreeBandRoundTrip()
{
    const Frame frame = makeFrame();
    const uint32_t rowsPerBand = 2;
    const uint32_t bandCount = (frame.height + rowsPerBand - 1) / rowsPerBand;
    check(bandCount == 3, "the frame splits into three bands");

    const size_t nc = frame.channels.size();
    std::vector<uint32_t> joinedCounts;
    std::vector<float> joinedSamples;
    size_t sampleCursor = 0;

    for (uint32_t band = 0; band < bandCount; ++band) {
        mcrt::DeepFrame sent;
        sent.mFrameId = 42;
        sent.mWidth = frame.width;
        sent.mHeight = frame.height;
        sent.mAperture = {-1, -2, 9, 8};
        sent.mRegion = {0, 0, 6, 4};
        sent.mChannelNames = frame.channels;
        sent.mBandIndex = band;
        sent.mBandCount = bandCount;
        sent.mRowBegin = band * rowsPerBand;
        sent.mRowEnd = std::min(frame.height, sent.mRowBegin + rowsPerBand);
        const size_t p0 = size_t(sent.mRowBegin) * frame.width;
        const size_t p1 = size_t(sent.mRowEnd) * frame.width;
        sent.mCounts.assign(frame.counts.begin() + p0, frame.counts.begin() + p1);
        const size_t floats = sent.bandSampleCount() * nc;
        sent.mSamples.assign(frame.samples.begin() + sampleCursor, frame.samples.begin() + sampleCursor + floats);
        sampleCursor += floats;

        BufferOut out;
        sent.serialize(out);
        check(out.bytesWritten() == sent.serializedLength(), "serializedLength matches the bytes written");

        BufferIn in(out.mBytes, out.mBytes.size());
        mcrt::DeepFrame got;
        got.deserialize(in, mcrt::DeepFrame::CLASS_VERSION());
        check(in.bytesRead() == out.mBytes.size(), "deserialize consumes the whole payload");
        check(got.mFrameId == 42 && got.mWidth == frame.width && got.mHeight == frame.height, "frame id and size");
        check(got.mAperture.mMinX == -1 && got.mAperture.mMinY == -2 && got.mAperture.mMaxX == 9 &&
              got.mAperture.mMaxY == 8, "aperture");
        check(got.mRegion.mMaxX == 6 && got.mRegion.mMaxY == 4, "region");
        check(got.mChannelNames == frame.channels, "channel names");
        check(got.mBandIndex == band && got.mBandCount == bandCount, "band index and count");
        check(got.mRowBegin == sent.mRowBegin && got.mRowEnd == sent.mRowEnd, "row range");
        check(got.mCounts == sent.mCounts, "counts");
        check(sameBits(got.mSamples, sent.mSamples), "samples are bit-exact");

        joinedCounts.insert(joinedCounts.end(), got.mCounts.begin(), got.mCounts.end());
        joinedSamples.insert(joinedSamples.end(), got.mSamples.begin(), got.mSamples.end());
    }

    check(joinedCounts == frame.counts, "the bands' counts rebuild the frame");
    check(sameBits(joinedSamples, frame.samples), "the bands' samples rebuild the frame bit-exactly");
}

void
testEmptyFrame()
{
    mcrt::DeepFrame sent;
    sent.mFrameId = 7;
    sent.mChannelNames = {"Z", "ZBack", "A"};
    BufferOut out;
    sent.serialize(out);
    BufferIn in(out.mBytes, out.mBytes.size());
    mcrt::DeepFrame got;
    got.deserialize(in, 0);
    check(got.mBandCount == 0 && got.mCounts.empty() && got.mSamples.empty(), "a frame without deep has no bands");
}

void
testRejectsMismatch()
{
    mcrt::DeepFrame sent;
    sent.mWidth = 2;
    sent.mHeight = 1;
    sent.mChannelNames = {"Z", "ZBack", "A"};
    sent.mBandCount = 1;
    sent.mRowEnd = 1;
    sent.mCounts = {1, 1};
    sent.mSamples = {1.0f, 1.0f, 0.5f};
    BufferOut out;
    sent.serialize(out);

    bool threw = false;
    try {
        BufferIn in(out.mBytes, out.mBytes.size());
        mcrt::DeepFrame got;
        got.deserialize(in, 0);
    } catch (const MessageFormatError&) {
        threw = true;
    }
    check(threw, "samples that do not match the counts are rejected");

    sent.mSamples.resize(6, 0.0f);
    BufferOut whole;
    sent.serialize(whole);
    threw = false;
    try {
        BufferIn in(whole.mBytes, whole.mBytes.size() - 1);
        mcrt::DeepFrame got;
        got.deserialize(in, 0);
    } catch (const MessageFormatError&) {
        threw = true;
    }
    check(threw, "a truncated payload is rejected");
}

// A hand-written payload, for headers serialize() would never produce.
struct Wire {
    uint32_t width = 2;
    uint32_t height = 1;
    uint32_t nameCount = 3;
    std::vector<std::string> names{"Z", "ZBack", "A"};
    uint32_t bandIndex = 0;
    uint32_t bandCount = 1;
    uint32_t rowBegin = 0;
    uint32_t rowEnd = 1;
    std::vector<uint32_t> counts{1, 0};
    bool writeSampleFloats = true;
    uint64_t sampleFloats = 3;
    std::vector<float> samples{1.0f, 1.0f, 0.5f};

    std::vector<unsigned char> bytes() const
    {
        BufferOut out;
        out << uint32_t(9) << width << height;
        for (int i = 0; i < 8; ++i) {
            out << int32_t(0);
        }
        out << nameCount;
        for (const std::string& name : names) {
            out << name;
        }
        out << bandIndex << bandCount << rowBegin << rowEnd;
        out.write(counts.data(), counts.size() * sizeof(uint32_t));
        if (writeSampleFloats) {
            out << sampleFloats;
            out.write(samples.data(), samples.size() * sizeof(float));
        }
        return out.mBytes;
    }
};

bool
rejects(const std::vector<unsigned char>& bytes, size_t size)
{
    try {
        BufferIn in(bytes, size);
        mcrt::DeepFrame got;
        got.deserialize(in, 0);
    } catch (const MessageFormatError&) {
        return true;
    }
    return false;
}

bool
rejects(const Wire& w)
{
    const std::vector<unsigned char> bytes = w.bytes();
    return rejects(bytes, bytes.size());
}

void
testWireBaseline()
{
    check(!rejects(Wire()), "the hand-written baseline payload is accepted");
}

void
testRejectsHugeCounts()
{
    // 2 x (2^32 - 1) samples of 3 channels: about 100 GiB of floats the payload does not carry.
    Wire w;
    w.counts = {0xffffffffu, 0xffffffffu};
    w.sampleFloats = uint64_t(0xffffffffu) * 2 * 3;
    w.samples.clear();
    check(rejects(w), "huge counts whose samples never arrive are rejected without allocating them");

    w.sampleFloats = (uint64_t(0xffffffffu) * 2 * 3) & 0xffffffffu;
    w.samples.assign(size_t(w.sampleFloats % 4096), 0.0f);
    check(rejects(w), "a sample count that only matches the counts modulo 2^32 is rejected");
}

void
testRejectsOversizedNames()
{
    Wire w;
    w.nameCount = 0xffffffffu;
    check(rejects(w), "a nameCount of 2^32 - 1 is rejected");

    w = Wire();
    w.nameCount = mcrt::DeepFrame::kMaxChannels + 1;
    w.names.assign(w.nameCount, "C");
    w.sampleFloats = w.nameCount;
    w.samples.assign(w.nameCount, 0.0f);
    check(rejects(w), "more channels than the protocol limit are rejected");

    w = Wire();
    w.names[2] = std::string(mcrt::DeepFrame::kMaxChannelNameLength + 1, 'A');
    check(rejects(w), "a channel name longer than the protocol limit is rejected");

    // A name length field claiming 4 GiB with nothing behind it.
    w = Wire();
    w.nameCount = 1;
    w.names.clear();
    std::vector<unsigned char> bytes = w.bytes();
    const size_t nameAt = 3 * sizeof(uint32_t) + 8 * sizeof(int32_t) + sizeof(uint32_t);
    bytes.resize(nameAt);
    const uint32_t huge = 0xffffffffu;
    bytes.insert(bytes.end(), reinterpret_cast<const unsigned char*>(&huge),
                 reinterpret_cast<const unsigned char*>(&huge) + sizeof(huge));
    check(rejects(bytes, bytes.size()), "a 4 GiB channel name length is rejected");
}

void
testRejectsBadBands()
{
    Wire w;
    w.width = mcrt::DeepFrame::kMaxDimension + 1;
    w.counts.assign(w.width, 0);
    w.sampleFloats = 0;
    w.samples.clear();
    check(rejects(w), "a frame wider than the protocol limit is rejected");

    w = Wire();
    w.bandIndex = 1;
    check(rejects(w), "a band index past the band count is rejected");

    w = Wire();
    w.bandCount = 2;
    check(rejects(w), "more bands than rows are rejected");

    w = Wire();
    w.rowBegin = 1;
    w.counts.clear();
    w.sampleFloats = 0;
    w.samples.clear();
    check(rejects(w), "an empty row range is rejected");

    w = Wire();
    w.rowBegin = 1;
    w.rowEnd = 2;
    check(rejects(w), "rows past the frame height are rejected");

    w = Wire();
    w.bandCount = 0;
    check(rejects(w), "a frame without deep that carries rows is rejected");

    w = Wire();
    w.width = mcrt::DeepFrame::kMaxDimension;
    w.height = mcrt::DeepFrame::kMaxDimension;
    w.rowEnd = w.height;
    w.counts.clear();
    w.writeSampleFloats = false;
    check(rejects(w), "a 2^32 pixel band whose counts never arrive is rejected without allocating them");
}

void
testRejectsEveryTruncation()
{
    const std::vector<unsigned char> bytes = Wire().bytes();
    int accepted = 0;
    for (size_t size = 0; size < bytes.size(); ++size) {
        accepted += rejects(bytes, size) ? 0 : 1;
    }
    check(accepted == 0, "the payload truncated at every byte is rejected");
}

} // namespace

int
main()
{
    testThreeBandRoundTrip();
    testEmptyFrame();
    testRejectsMismatch();
    testWireBaseline();
    testRejectsHugeCounts();
    testRejectsOversizedNames();
    testRejectsBadBands();
    testRejectsEveryTruncation();
    if (gFailures) {
        std::fprintf(stderr, "%d check(s) failed\n", gFailures);
        return 1;
    }
    std::printf("TestDeepFrame passed\n");
    return 0;
}
