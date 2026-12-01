// RingBufferEventSink (Req. 5): buffer circular de tamanho fixo.
//   - FIFO: o mais antigo sai primeiro
//   - cheio: sobrescreve o mais antigo, push() devolve false, lost() conta
//   - vazio: pop() devolve false e não altera a saída

#include <gtest/gtest.h>

#include "bms/RingBufferEventSink.hpp"

using bms::EventRecord;
using bms::RingBufferEventSink;

namespace {

EventRecord makeRecord(std::uint32_t t) {
    EventRecord r;
    r.timestamp_ms = t;
    return r;
}

}  // namespace

TEST(RingBuffer, StartsEmpty) {
    RingBufferEventSink<4> ring;
    EXPECT_TRUE(ring.empty());
    EXPECT_EQ(ring.size(), 0u);
    EXPECT_EQ(ring.capacity(), 4u);
    EXPECT_EQ(ring.lost(), 0u);
}

TEST(RingBuffer, PopOnEmptyReturnsFalseAndKeepsOutput) {
    RingBufferEventSink<4> ring;
    EventRecord out = makeRecord(77);
    EXPECT_FALSE(ring.pop(out));
    EXPECT_EQ(out.timestamp_ms, 77u);
}

TEST(RingBuffer, KeepsInsertionOrder) {
    RingBufferEventSink<4> ring;
    EXPECT_TRUE(ring.push(makeRecord(1)));
    EXPECT_TRUE(ring.push(makeRecord(2)));
    EXPECT_TRUE(ring.push(makeRecord(3)));
    EXPECT_EQ(ring.size(), 3u);

    EventRecord out;
    ASSERT_TRUE(ring.pop(out));
    EXPECT_EQ(out.timestamp_ms, 1u);
    ASSERT_TRUE(ring.pop(out));
    EXPECT_EQ(out.timestamp_ms, 2u);
    ASSERT_TRUE(ring.pop(out));
    EXPECT_EQ(out.timestamp_ms, 3u);
    EXPECT_TRUE(ring.empty());
}

TEST(RingBuffer, FullBufferOverwritesOldestAndCountsLoss) {
    RingBufferEventSink<4> ring;
    for (std::uint32_t t = 1; t <= 4; ++t) {
        EXPECT_TRUE(ring.push(makeRecord(t)));
    }
    EXPECT_FALSE(ring.push(makeRecord(5)));  // 5 pushes em N = 4

    EXPECT_EQ(ring.size(), 4u);
    EXPECT_EQ(ring.lost(), 1u);

    // O 1 saiu; ficam 2, 3, 4 e o novo 5.
    EventRecord out;
    for (std::uint32_t expected = 2; expected <= 5; ++expected) {
        ASSERT_TRUE(ring.pop(out));
        EXPECT_EQ(out.timestamp_ms, expected);
    }
    EXPECT_TRUE(ring.empty());
}

TEST(RingBuffer, WrapsAroundManyTimes) {
    RingBufferEventSink<3> ring;
    EventRecord out;
    for (std::uint32_t t = 0; t < 20; ++t) {
        EXPECT_TRUE(ring.push(makeRecord(t)));
        ASSERT_TRUE(ring.pop(out));
        EXPECT_EQ(out.timestamp_ms, t);
    }
    EXPECT_EQ(ring.lost(), 0u);
}
