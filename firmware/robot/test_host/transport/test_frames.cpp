// Host tests for RxFrameAssembler and TxFrameQueue. No hardware.
#include "FrameQueue.h"
#include <cstdio>
#include <cstring>
#include <string>

static int failures = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static void feed(RxFrameAssembler &a, const std::string &s) { a.feed((const uint8_t *)s.data(), s.size()); }
static bool pop(RxFrameAssembler &a, std::string &out)
{
    char buf[RxFrameAssembler::MAX_FRAME + 1];
    size_t n;
    if (!a.pop(buf, sizeof buf, n))
        return false;
    out.assign(buf, n);
    return true;
}
static std::string drain(TxFrameQueue &q, size_t chunk, int *chunks = nullptr)
{
    std::string all;
    uint8_t buf[512];
    int c = 0;
    size_t n;
    while ((n = q.nextChunk(buf, chunk)) > 0)
    {
        all.append((char *)buf, n);
        c++;
    }
    if (chunks)
        *chunks = c;
    return all;
}

// ---- receive
static void rx_single_frame()
{
    RxFrameAssembler a; std::string f;
    feed(a, "{\"v\":1}\n");
    CHECK(pop(a, f) && f == "{\"v\":1}");
    CHECK(!pop(a, f));
}
static void rx_fragmented()
{
    RxFrameAssembler a; std::string f;
    feed(a, "{\"v\""); CHECK(a.pending() == 0);
    feed(a, ":1,\"type\":"); CHECK(a.pending() == 0);
    feed(a, "\"cmd\"}\n");
    CHECK(pop(a, f) && f == "{\"v\":1,\"type\":\"cmd\"}");
}
static void rx_coalesced()
{
    RxFrameAssembler a; std::string f;
    feed(a, "a\nbb\nccc\n");
    CHECK(pop(a, f) && f == "a");
    CHECK(pop(a, f) && f == "bb");
    CHECK(pop(a, f) && f == "ccc");
    CHECK(!pop(a, f));
}
static void rx_coalesced_with_partial_tail()
{
    RxFrameAssembler a; std::string f;
    feed(a, "one\ntw");
    CHECK(pop(a, f) && f == "one" && !pop(a, f));
    feed(a, "o\n");
    CHECK(pop(a, f) && f == "two");
}
static void rx_crlf_and_empty_lines()
{
    RxFrameAssembler a; std::string f;
    feed(a, "\n\r\nabc\r\n\n");
    CHECK(pop(a, f) && f == "abc" && !pop(a, f));
}
static void rx_max_size_frame_accepted()
{
    RxFrameAssembler a; std::string f;
    feed(a, std::string(512, 'x') + "\n");
    CHECK(pop(a, f) && f.size() == 512);
    CHECK(a.oversized() == 0);
}
static void rx_oversized_discarded_to_next_delimiter()
{
    RxFrameAssembler a; std::string f;
    feed(a, std::string(513, 'x'));            // cut off, no delimiter yet
    feed(a, std::string(2000, 'y'));           // still the same frame
    CHECK(a.pending() == 0 && a.oversized() == 1);
    feed(a, "tail\nok\n");                      // the tail of the bad frame must not become a frame
    CHECK(pop(a, f) && f == "ok" && !pop(a, f));
    CHECK(a.oversized() == 1);
}
static void rx_oversized_across_writes()
{
    RxFrameAssembler a; std::string f;
    for (int i = 0; i < 10; i++) feed(a, std::string(100, 'z'));
    feed(a, "\nnext\n");
    CHECK(a.oversized() == 1 && pop(a, f) && f == "next" && !pop(a, f));
}
static void rx_overflow_drops_new_frames()
{
    RxFrameAssembler a; std::string f;
    for (int i = 0; i < RxFrameAssembler::QUEUE + 3; i++) feed(a, "f" + std::to_string(i) + "\n");
    CHECK(a.pending() == RxFrameAssembler::QUEUE && a.overflowed() == 3);
    CHECK(pop(a, f) && f == "f0");                 // order kept, oldest first
    feed(a, "after\n");
    int n = 1; while (pop(a, f)) n++;
    CHECK(f == "after" && n == RxFrameAssembler::QUEUE + 1); // f0 popped above, then the 5 left plus "after"
}
static void rx_reset_drops_partial_and_queue()
{
    RxFrameAssembler a; std::string f;
    feed(a, "done\npart");
    a.reset();
    feed(a, "ial\n");
    CHECK(pop(a, f) && f == "ial" && !pop(a, f));
}
static void rx_binary_bytes_and_nul()
{
    RxFrameAssembler a;
    const uint8_t d[] = {'a', 0, 'b', '\n'};
    a.feed(d, sizeof d);
    char buf[RxFrameAssembler::MAX_FRAME + 1]; size_t n = 0;
    CHECK(a.pop(buf, sizeof buf, n) && n == 3 && buf[1] == 0 && buf[3] == 0);
}
static void rx_pop_needs_room()
{
    RxFrameAssembler a; feed(a, "abc\n");
    char small[16]; size_t n;
    CHECK(!a.pop(small, sizeof small, n));
    CHECK(a.pending() == 1);
}

// ---- send
static void tx_control_fifo_and_newline()
{
    TxFrameQueue q;
    CHECK(q.pushControl("one", 3) && q.pushControl("two\n", 4));
    CHECK(drain(q, 100) == "one\ntwo\n");
    CHECK(q.idle());
}
static void tx_chunks_do_not_interleave()
{
    TxFrameQueue q; int chunks = 0;
    std::string big(300, 'a');
    CHECK(q.pushControl(big.data(), big.size()));
    uint8_t buf[100];
    CHECK(q.nextChunk(buf, 100) == 100);          // frame A is mid-send
    CHECK(q.pushControl("B", 1));
    CHECK(q.pushStream(0, "S", 1));
    std::string rest = drain(q, 100, &chunks);
    CHECK(rest == std::string(200, 'a') + "\n" + "B\n" + "S\n");
}
static void tx_stream_keeps_latest()
{
    TxFrameQueue q;
    CHECK(q.pushStream(0, "t1", 2)); CHECK(q.pushStream(0, "t2", 2)); CHECK(q.pushStream(0, "t3", 2));
    CHECK(drain(q, 100) == "t3\n");
    CHECK(q.droppedStream() == 2);
}
static void tx_streams_are_independent_and_control_goes_first()
{
    TxFrameQueue q;
    q.pushStream(1, "sensors", 7); q.pushStream(0, "status", 6); q.pushControl("event", 5);
    CHECK(drain(q, 100) == "event\nstatus\nsensors\n");
}
static void tx_stream_midsend_is_not_overwritten()
{
    TxFrameQueue q;
    std::string big(300, 'a');
    q.pushStream(0, big.data(), big.size());
    uint8_t buf[100];
    CHECK(q.nextChunk(buf, 100) == 100);
    CHECK(!q.pushStream(0, "new", 3));            // dropped, not spliced into the old frame
    CHECK(drain(q, 100) == std::string(200, 'a') + "\n");
}
static void tx_control_full_is_refused_not_overwritten()
{
    TxFrameQueue q;
    for (int i = 0; i < TxFrameQueue::CONTROL_SLOTS; i++) CHECK(q.pushControl("x", 1));
    CHECK(!q.pushControl("late", 4) && q.droppedControl() == 1);
    CHECK(drain(q, 100) == "x\nx\nx\nx\nx\nx\n");
    CHECK(q.pushControl("again", 5));             // space again after draining
}
static void tx_too_large_and_empty_refused()
{
    TxFrameQueue q; std::string big(512, 'x');
    CHECK(!q.pushControl(big.data(), big.size()));   // 512 + newline does not fit
    CHECK(!q.pushControl("", 0) && !q.pushControl("\n", 1));
    CHECK(!q.pushStream(0, big.data(), big.size()));
    std::string ok(511, 'x');
    CHECK(q.pushControl(ok.data(), ok.size()));
    CHECK(drain(q, 512).size() == 512);
    CHECK(!q.pushStream(2, "k", 1));                  // unknown stream key
}
static void tx_small_chunks()
{
    TxFrameQueue q; int chunks = 0;
    q.pushControl("0123456789", 10);
    CHECK(drain(q, 4, &chunks) == "0123456789\n" && chunks == 3);
    uint8_t b[4];
    CHECK(q.nextChunk(b, 0) == 0);
}
static void tx_reset_clears_everything_even_mid_frame()
{
    TxFrameQueue q;
    std::string big(300, 'a');
    q.pushControl(big.data(), big.size()); q.pushStream(0, "s", 1);
    uint8_t buf[100];
    q.nextChunk(buf, 100);
    q.reset();
    CHECK(q.idle() && drain(q, 100).empty());
    q.pushControl("fresh", 5);
    CHECK(drain(q, 100) == "fresh\n");                // nothing of the old frame is left
}

int main()
{
    rx_single_frame(); rx_fragmented(); rx_coalesced(); rx_coalesced_with_partial_tail(); rx_crlf_and_empty_lines();
    rx_max_size_frame_accepted(); rx_oversized_discarded_to_next_delimiter(); rx_oversized_across_writes();
    rx_overflow_drops_new_frames(); rx_reset_drops_partial_and_queue(); rx_binary_bytes_and_nul(); rx_pop_needs_room();
    tx_control_fifo_and_newline(); tx_chunks_do_not_interleave(); tx_stream_keeps_latest();
    tx_streams_are_independent_and_control_goes_first(); tx_stream_midsend_is_not_overwritten();
    tx_control_full_is_refused_not_overwritten(); tx_too_large_and_empty_refused(); tx_small_chunks();
    tx_reset_clears_everything_even_mid_frame();
    printf(failures ? "frame queues: %d FAILED\n" : "frame queues OK\n", failures);
    return failures ? 1 : 0;
}
