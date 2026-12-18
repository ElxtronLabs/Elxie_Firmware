#ifndef FRAME_QUEUE_H
#define FRAME_QUEUE_H

#include <stddef.h>
#include <stdint.h>

// Bounded framing for the product BLE link (contracts/product/FREE_RIDE.md §1; PROTOCOLS §5).
// Pure logic (no Arduino, no BLE), so it runs in host tests. Not thread safe: the caller locks.

// Receive side: newline-delimited frames, arriving in any fragmentation or coalescing.
class RxFrameAssembler
{
public:
    static constexpr size_t MAX_FRAME = 512; // bytes of a frame, without the delimiter
    static constexpr uint8_t QUEUE = 6;      // complete frames waiting to be taken

    void reset();
    void feed(const uint8_t *data, size_t len);         // bytes of one BLE write
    bool pop(char *out, size_t cap, size_t &len);       // oldest frame; out is NUL terminated (cap > MAX_FRAME)
    uint8_t pending() const { return count_; }
    uint32_t oversized() const { return oversized_; }   // frames discarded for length
    uint32_t overflowed() const { return overflowed_; } // frames dropped because the queue was full

private:
    char cur_[MAX_FRAME];
    size_t curLen_ = 0;
    bool discarding_ = false; // an oversized frame: dropped up to the next delimiter

    char frames_[QUEUE][MAX_FRAME];
    uint16_t lens_[QUEUE] = {0};
    uint8_t head_ = 0, count_ = 0;
    uint32_t oversized_ = 0, overflowed_ = 0;
};

// Send side: whole frames are sent one after another (fragments never interleave), in chunks
// the caller paces. Control frames (responses, events) are FIFO and kept; stream frames
// (telemetry) keep only the latest per key and are dropped rather than queued up.
class TxFrameQueue
{
public:
    static constexpr size_t MAX_FRAME = 512; // including the closing '\n'
    static constexpr uint8_t CONTROL_SLOTS = 6;
    static constexpr uint8_t STREAM_KEYS = 2;

    void reset();
    bool pushControl(const char *text, size_t len); // false: queue full or frame too large
    bool pushStream(uint8_t key, const char *text, size_t len); // false: too large, or that stream's frame is mid-send
    size_t nextChunk(uint8_t *out, size_t maxChunk);            // 0 = nothing to send
    bool idle() const { return activeKind_ == NONE && cCount_ == 0 && !streamUsed(); }
    uint32_t droppedControl() const { return droppedControl_; }
    uint32_t droppedStream() const { return droppedStream_; }

private:
    struct Slot
    {
        char data[MAX_FRAME];
        uint16_t len = 0;
        bool used = false;
    };
    enum Kind : uint8_t { NONE, CONTROL, STREAM };

    static bool fill(Slot &s, const char *text, size_t len);
    bool streamUsed() const;

    Slot control_[CONTROL_SLOTS];
    uint8_t cHead_ = 0, cCount_ = 0;
    Slot stream_[STREAM_KEYS];
    Kind activeKind_ = NONE;
    uint8_t activeIdx_ = 0;
    uint16_t offset_ = 0;
    uint32_t droppedControl_ = 0, droppedStream_ = 0;
};

#endif // FRAME_QUEUE_H
