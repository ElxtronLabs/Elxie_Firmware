#include "FrameQueue.h"
#include <string.h>

// ------------------------------------------------------------------ receive
void RxFrameAssembler::reset()
{
    curLen_ = 0;
    discarding_ = false;
    head_ = count_ = 0;
}

void RxFrameAssembler::feed(const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++)
    {
        const uint8_t b = data[i];
        if (b == '\n' || b == '\r')
        {
            if (discarding_)
                discarding_ = false; // the oversized frame ends here
            else if (curLen_ > 0)
            {
                if (count_ >= QUEUE)
                    overflowed_++;
                else
                {
                    const uint8_t slot = (uint8_t)((head_ + count_) % QUEUE);
                    memcpy(frames_[slot], cur_, curLen_);
                    lens_[slot] = (uint16_t)curLen_;
                    count_++;
                }
            }
            curLen_ = 0;
        }
        else if (!discarding_)
        {
            if (curLen_ >= MAX_FRAME)
            {
                discarding_ = true; // never process a cut-off frame
                curLen_ = 0;
                oversized_++;
            }
            else
                cur_[curLen_++] = (char)b;
        }
    }
}

bool RxFrameAssembler::pop(char *out, size_t cap, size_t &len)
{
    if (count_ == 0 || cap <= MAX_FRAME)
        return false;
    len = lens_[head_];
    memcpy(out, frames_[head_], len);
    out[len] = '\0';
    head_ = (uint8_t)((head_ + 1) % QUEUE);
    count_--;
    return true;
}

// ------------------------------------------------------------------ send
void TxFrameQueue::reset()
{
    for (auto &s : control_)
        s.used = false;
    for (auto &s : stream_)
        s.used = false;
    cHead_ = cCount_ = 0;
    activeKind_ = NONE;
    offset_ = 0;
}

bool TxFrameQueue::fill(Slot &s, const char *text, size_t len)
{
    while (len > 0 && (text[len - 1] == '\n' || text[len - 1] == '\r'))
        len--;
    if (len == 0 || len + 1 > MAX_FRAME)
        return false;
    memcpy(s.data, text, len);
    s.data[len] = '\n';
    s.len = (uint16_t)(len + 1);
    s.used = true;
    return true;
}

bool TxFrameQueue::streamUsed() const
{
    for (const auto &s : stream_)
        if (s.used)
            return true;
    return false;
}

bool TxFrameQueue::pushControl(const char *text, size_t len)
{
    if (cCount_ >= CONTROL_SLOTS)
    {
        droppedControl_++;
        return false;
    }
    Slot &s = control_[(cHead_ + cCount_) % CONTROL_SLOTS];
    if (!fill(s, text, len))
    {
        droppedControl_++;
        return false;
    }
    cCount_++;
    return true;
}

bool TxFrameQueue::pushStream(uint8_t key, const char *text, size_t len)
{
    if (key >= STREAM_KEYS)
        return false;
    if (activeKind_ == STREAM && activeIdx_ == key)
    {
        droppedStream_++; // that frame is half sent: the next sample will replace it
        return false;
    }
    if (stream_[key].used)
        droppedStream_++; // the unsent older sample is replaced
    if (!fill(stream_[key], text, len))
    {
        stream_[key].used = false;
        return false;
    }
    return true;
}

size_t TxFrameQueue::nextChunk(uint8_t *out, size_t maxChunk)
{
    if (maxChunk == 0)
        return 0;
    if (activeKind_ == NONE)
    {
        if (cCount_ > 0)
        {
            activeKind_ = CONTROL;
            activeIdx_ = cHead_;
        }
        else
        {
            for (uint8_t k = 0; k < STREAM_KEYS; k++)
                if (stream_[k].used)
                {
                    activeKind_ = STREAM;
                    activeIdx_ = k;
                    break;
                }
        }
        if (activeKind_ == NONE)
            return 0;
        offset_ = 0;
    }

    Slot &s = activeKind_ == CONTROL ? control_[activeIdx_] : stream_[activeIdx_];
    size_t n = s.len - offset_;
    if (n > maxChunk)
        n = maxChunk;
    memcpy(out, s.data + offset_, n);
    offset_ = (uint16_t)(offset_ + n);
    if (offset_ >= s.len)
    {
        s.used = false;
        if (activeKind_ == CONTROL)
        {
            cHead_ = (uint8_t)((cHead_ + 1) % CONTROL_SLOTS);
            cCount_--;
        }
        activeKind_ = NONE;
        offset_ = 0;
    }
    return n;
}
